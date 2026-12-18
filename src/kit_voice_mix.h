#pragma once
#include "mixer_smoothing.h"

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
 void render(float& l,float& r,float target_cutoff,float target_level,float target_pan,float target_delay,float target_reverb,float alpha,bool checkpoint,float& delay_l,float& delay_r,float& reverb_l,float& reverb_r){
  if(moving){
   bool changed=false;
   auto ramp=[&](float& v,float target){
    const float old=v;
    v+=(target-v)*alpha;
    if(checkpoint)changed|=MixerSmoothing::changed(old,v);
   };
   ramp(cutoff,target_cutoff);ramp(level,target_level);ramp(pan,target_pan);
   ramp(delay,target_delay);ramp(reverb,target_reverb);
   moving=!checkpoint || changed;
   coefficient=0.001f+cutoff*cutoff*0.95f;
   left_gain=level*(pan>0?1-pan:1);
   right_gain=level*(pan<0?1+pan:1);
  }
  if(cutoff<0.999f){
   filter_l+=(l-filter_l)*coefficient;filter_r+=(r-filter_r)*coefficient;
   l=filter_l;r=filter_r;
  }else{filter_l=l;filter_r=r;}
  l*=left_gain;r*=right_gain;
  delay_l+=l*delay;delay_r+=r*delay;reverb_l+=l*reverb;reverb_r+=r*reverb;
 }
};
}
