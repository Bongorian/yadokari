#pragma once
#include "mixer_smoothing.h"
#if defined(__aarch64__) && defined(__ARM_NEON)
#include <arm_neon.h>
#endif

namespace groove {
// Per-voice mixer state. All parameters are initialized at note-on, so a
// step lock affects this hit without ramping from the previous voice owner.
struct KitVoiceMix {
 float cutoff=1,level=1,pan=0,delay=0,reverb=0,filter_l=0,filter_r=0;
 bool moving=true;
 float left_gain=1,right_gain=1,coefficient=0;
 void wake(){moving=true;}
 void reset(float c,float l,float p,float d,float r){cutoff=c;level=l;pan=p;delay=d;reverb=r;filter_l=filter_r=0;wake();}
 void process(float& l,float& r,float target_cutoff,float target_level,float target_pan,float target_delay,float target_reverb,float alpha,float& delay_l,float& delay_r,float& reverb_l,float& reverb_r){
  wake();
  render(l,r,target_cutoff,target_level,target_pan,target_delay,target_reverb,alpha,true,delay_l,delay_r,reverb_l,reverb_r);
 }
 // The engine wakes the ramps on every target edit. Only control values
 // can settle. Filter history and both sends still run for every sample.
 // Keep the large control ramp off the settled per-voice path.
 void advance_mix(float target_cutoff,float target_level,float target_pan,
                  float target_delay,float target_reverb,float alpha,bool checkpoint){
   bool changed=false;
   auto ramp=[&](float& v,float target){
    const float old=v;
    v+=(target-v)*alpha;
    if(checkpoint)changed|=MixerSmoothing::changed(old,v);
   };
#if defined(__aarch64__) && defined(__ARM_NEON)
   const float32x4_t before={cutoff,level,pan,delay};
   const float32x4_t target={target_cutoff,target_level,target_pan,target_delay};
   const auto after=before+(target-before)*alpha;
   if(checkpoint)
    changed=vmaxvq_u32(veorq_u32(vreinterpretq_u32_f32(before),vreinterpretq_u32_f32(after)))!=0;
   cutoff=after[0];level=after[1];pan=after[2];delay=after[3];
#else
   ramp(cutoff,target_cutoff);ramp(level,target_level);ramp(pan,target_pan);ramp(delay,target_delay);
#endif
   ramp(reverb,target_reverb);
   moving=!checkpoint || changed;
   coefficient=0.001f+cutoff*cutoff*0.95f;
   left_gain=level*(pan>0?1-pan:1);
   right_gain=level*(pan<0?1+pan:1);
 }
 __attribute__((always_inline)) inline void render(float& l,float& r,float target_cutoff,float target_level,float target_pan,float target_delay,float target_reverb,float alpha,bool checkpoint,float& delay_l,float& delay_r,float& reverb_l,float& reverb_r){
  if(moving)advance_mix(target_cutoff,target_level,target_pan,target_delay,target_reverb,alpha,checkpoint);
  if(cutoff<0.999f){
   filter_l+=(l-filter_l)*coefficient;filter_r+=(r-filter_r)*coefficient;
   l=filter_l;r=filter_r;
  }else{filter_l=l;filter_r=r;}
  const float left=l*left_gain,right=r*right_gain;
  l=left;r=right;
  delay_l+=left*delay;delay_r+=right*delay;
  reverb_l+=left*reverb;reverb_r+=right*reverb;
 }
};
}
