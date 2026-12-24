#pragma once
#include <math.h>
#if defined(__aarch64__) && defined(__ARM_NEON)
#include <arm_neon.h>
#endif
#include "Filters/svf.h"
#include "Effects/wavefolder.h"
#include "daisy_track_drive.h"
#include "vocoder.h"
#include "talk_tract.h"
#include "fx_registry.h"
#include "pitch_shift.h"
#include "rotary.h"
#ifdef GROOVE_PLAITS
#include "plaits/dsp/oscillator/sine_oscillator.h"
#endif

namespace groove {
// [3/3] Pade approximation of exp(-x) on [0,1]; the 48 kHz phaser
// cutoff range stays within this interval. Unusual rates use libm.
inline float modulation_decay(float x){if(x>1)return expf(-x);float x2=x*x,x3=x2*x;return (120-60*x+12*x2-x3)/(120+60*x+12*x2+x3);}
// Finite inputs only: preserve signed zero and exact clamp values without
// out-of-line libm calls in every pad/track/group sample.
inline float finite_insert_clip(float value,float limit){return __builtin_fmaxf(-limit,__builtin_fminf(limit,value));}
// Track inserts run the double-sampled SVF with drive fixed at zero.
// Both channels use a single coefficient design and independent histories.
// With drive off the cubic term vanishes in both integration steps.
class StereoInsertFilter {
 using Pair=float __attribute__((vector_size(8)));
 Pair low_{},band_{};
 float freq_=0,damp_=0;
public:
 daisysp::Svf coefficients;
 void init(float rate){
  coefficients.Init(rate);
  low_=Pair{};band_=Pair{};
 }
 void update(){
  freq_=coefficients.FrequencyCoefficient();
  damp_=coefficients.DampingCoefficient();
 }
 __attribute__((always_inline)) inline void process(float& l,float& r,unsigned mode){
  const Pair input={l,r};
  auto step=[&]() __attribute__((always_inline)){
   const Pair notch=input-damp_*band_;
   low_+=freq_*band_;
   const Pair high=notch-low_;
   band_+=freq_*high;
   return mode==1?low_:mode==2?high:mode==3?band_:notch;
  };
  const Pair first=step();
  const Pair out=first*.5f+step()*.5f;
  l=out[0];r=out[1];
 }
};
// One audio-owned stereo slot. Type changes fade down before the processor
// state is reset and fade back in; bypass is exactly dry when idle.
class TrackInsertSlot {
public:
 void bind_pitch(PitchShiftStereo::Pool& pool,unsigned index){pitch_.bind(pool,index);}
 bool ready()const{return pitch_.ready();}
 static constexpr unsigned kModFrames=2048,kModFloats=kModFrames*2;
 void bind_modulation(float* storage){mod_buffer_=storage;mod_write_=mod_age_=0;}
 void init(unsigned rate){rate_=rate?rate:48000;inverse_rate_=1.0f/float(rate_);attack_=1-expf(-inverse_rate_/0.002f);vocoder_.init(rate_);pitch_.init(rate_);rotary_.init(rate_);reset();}
 void reset(){mode_=0;wet_=phase_=0;counter_=0;cached_a_=cached_b_=-1;folder_.Init();}
 float activity()const{return idle()?0:activity_;}
 void bind_talk(TrackTalkGroups& groups,unsigned index){talk_groups_=&groups;talk_index_=index;}
 void talk_pressure(float pressure){talk_pressure_=pressure;}
 void vocoder_levels(float* out)const{if(mode_==kVocoderFx && wet_>.00001f)vocoder_.levels(out);else for(unsigned i=0;i<16;++i)out[i]=0;}
 bool reserves_talk(unsigned requested)const{return is_talk(requested) || is_talk(mode_);}
 bool idle()const{return mode_==0 && wet_<0.0001f;}
 __attribute__((always_inline)) inline void process(float& left,float& right,unsigned requested,float a,float b,float mix,float input_l=0,float input_r=0){
  // Exact dry bypass: no coefficient, fade, validation or DSP work.
  if(!requested && !mode_ && wet_==0)return;
  if(mode_!=requested && !fx_descriptor(requested))requested=0;
  if(mode_!=requested){
   // The replacement's controls may have entirely different meanings.
   // Hold the old controls until its wet signal has faded to dry.
   a=last_a_;b=last_b_;
   wet_+=(0-wet_)*0.025f;
   if(wet_<0.001f){
    mode_=requested;wet_=phase_=0;counter_=0;
    reset_mode();cached_a_=cached_b_=-1;
   }
  }else{
   last_a_=a;last_b_=b;
   wet_+=((mode_?mix:0)-wet_)*0.01f;
  }
  if(!mode_ || wet_<0.00001f)return;
  process_wet<0>(left,right,a,b,input_l,input_r);
 }
 // Keep mode changes, bypass and the tail of the previous effect on
 // process(). In steady state the common pair needs no extended dispatch.
 __attribute__((always_inline)) inline bool process_common(float& left,float& right,unsigned requested,float a,float b,float mix){
  if(requested!=mode_ || (requested!=5 && requested!=1))return false;
  if(!advance_wet(a,b,mix))return true;
  if(requested==5)process_wet<5>(left,right,a,b,0,0);
  else process_wet<1>(left,right,a,b,0,0);
  return true;
 }
 // Pad modulation runs at voice rate, before the polyphonic mix. Keep
 // the sampler, wet processor and sends in the same inner loop.
 __attribute__((always_inline)) inline bool process_pad_modulation(float& l,float& r,unsigned type,float a,float b,float mix){
  if(type!=mode_ || type<16 || type>18)return false;
  if(advance_wet(a,b,mix))process_wet<16>(l,r,a,b,0,0);
  return true;
 }
private:
 bool advance_wet(float a,float b,float mix){
  last_a_=a;last_b_=b;
  wet_+=(mix-wet_)*0.01f;
  return !(wet_<0.00001f);
 }
 template<unsigned Fixed>
 __attribute__((always_inline)) inline void process_wet(float& left,float& right,float a,float b,float input_l,float input_r){
  // Keep the common stereo filter/drive path independent of the
  // large modulation, pitch and vocoder stack frames. Coefficients
  // retain their 64-sample cadence, even while fading between modes.
  if(!counter_){
   if constexpr(Fixed!=5)update_controls(a,b);
   counter_=64;
  }
  --counter_;
  const float in_l=left,in_r=right;
  float safe_l=left,safe_r=right;
  // Most samples are already inside both guard rails. An unordered
  // comparison must still enter the per-channel repair path.
  if(__builtin_expect(!(__builtin_fabsf(left)<=4 && __builtin_fabsf(right)<=4),0)){
   safe_l=isfinite(left)?finite_insert_clip(left,4):0;
   safe_r=isfinite(right)?finite_insert_clip(right,4):0;
  }
  float out_l=safe_l,out_r=safe_r;
  const unsigned mode=Fixed?Fixed:mode_;
  if(mode<=4){
   filter_.process(out_l,out_r,mode);
  }
  else if(mode==5)drive_.process_stereo(out_l,out_r,a);
  else if constexpr(Fixed==16)modulate(safe_l,safe_r,out_l,out_r);
  else if(mode>=16 && mode<=18)process_modulation(safe_l,safe_r,out_l,out_r);
  else process_extended(out_l,out_r,a,b,input_l,input_r);
  if(__builtin_expect(!(__builtin_fabsf(out_l)<=2 && __builtin_fabsf(out_r)<=2),0)){
   if(!isfinite(out_l) || !isfinite(out_r)){filter_.init(float(rate_));counter_=0;cached_a_=cached_b_=-1;out_l=out_r=0;}
   out_l=finite_insert_clip(out_l,2);out_r=finite_insert_clip(out_r,2);
  }
  left=in_l+(out_l-in_l)*wet_;right=in_r+(out_r-in_r)*wet_;if(!counter_)activity_=__builtin_fmaxf(__builtin_fabsf(left),__builtin_fabsf(right));
 }
 __attribute__((noinline)) void update_controls(float a, float b) {
  if (mode_ <= 4) {
   bool change_a = a != cached_a_, change_b = b != cached_b_, first = cached_a_ < 0;
   if (change_a || change_b || first) {
    float hz = 20 + (float(rate_) * 0.30f - 20) * a * a;
    auto& f = filter_.coefficients;
    if (change_a)
     f.SetFreq(hz);
    if (change_b)
     f.SetRes(b * 0.85f);
    if (first)
     f.SetDrive(0);
    filter_.update();
    cached_a_ = a;
    cached_b_ = b;
   }
  } else if (mode_ == 6 && a != cached_a_) {
   folder_.SetGain(1 + 8 * a);
   folder_.SetOffset(0);
   cached_a_ = a;
  } else if (mode_ == 10) {
   hold_period_ = 1 + unsigned(a * a * 96);
   quant_ = float(1u << (1 + unsigned((1 - b) * 14)));
   inverse_quant_ = 1 / quant_;
  } else if (mode_ == 12 && b != cached_b_) {
   coefficient_ = 1 - expf(-inverse_rate_ / (0.01f + b * b));
   cached_b_ = b;
  } else if (mode_ == 13 && b != cached_b_) {
   float hz = 200 + 7800 * b * b;
   coefficient_ = 1 - expf(-6.2831853f * hz * inverse_rate_);
   cached_b_ = b;
  } else if (mode_ >= 16 && mode_ <= 18) {
    if (mode_ != 18 && a == cached_a_ && b == cached_b_) return;
    cached_a_ = a;
    cached_b_ = b;
   mod_increment_ = (0.1f + 5 * a * a) * inverse_rate_;
   mod_depth_parameter_ = b;
   if (mode_ <= 17) {
    mod_base_ = float(rate_) * (mode_ == 16 ? 0.012f : 0.002f);
    mod_depth_ = float(rate_) * (mode_ == 16 ? 0.007f : 0.0015f) * b;
    mod_needs_clip_ = mod_base_ - mod_depth_ < 1 || mod_base_ + mod_depth_ > kModFrames - 2;
   } else {
    float p = phase_ + mod_increment_;
    if (p >= 1)
     p -= 1;
    float q = p + 0.25f;
    if (q >= 1)
     q -= 1;
    float t[2] = {1 - 4 * __builtin_fabsf(p - 0.5f), 1 - 4 * __builtin_fabsf(q - 0.5f)};
    for (unsigned ch = 0; ch < 2; ++ch)
     mod_target_[ch] =
         modulation_decay(6.2831853f * (300 + (200 + 4500 * b) * (0.5f + 0.5f * t[ch])) * inverse_rate_);
   }
  }
 }
 __attribute__((noinline)) void process_extended(float& out_l, float& out_r, float a, float b, float input_l,
                                                 float input_r) {
  float safe_l = out_l, safe_r = out_r;
  if (mode_ == 6) {
   out_l = folder_.Process(safe_l);
   out_r = folder_.Process(safe_r);
  } else if (mode_ <= 9) {
   phase_ += (0.1f + a * (mode_ == 9 ? 999.9f : 19.9f)) * inverse_rate_;
   if (phase_ >= 1)
    phase_ -= 1;
#ifdef GROOVE_PLAITS
   float wave = plaits::SineNoWrap(phase_);
#else
   float wave = sinf(phase_ * 6.2831853f);
#endif
   if (mode_ == 7) {
    float gain = 1 - b * (0.5f + 0.5f * wave);
    out_l *= gain;
    out_r *= gain;
   } else if (mode_ == 8) {
    out_l *= 1 - b * (0.5f + 0.5f * wave);
    out_r *= 1 - b * (0.5f - 0.5f * wave);
   } else {
    out_l *= wave;
    out_r *= wave;
   }
  } else if (mode_ == 10) {
   if (!hold_count_) {
    held_l_ = safe_l;
    held_r_ = safe_r;
    hold_count_ = hold_period_;
   }
   --hold_count_;
   out_l = roundf(held_l_ * quant_) * inverse_quant_;
   out_r = roundf(held_r_ * quant_) * inverse_quant_;
  } else if (mode_ == 11) {
   float gain = 1 + 7 * a, trim = 1 - 0.75f * b;
   float l = safe_l * gain, r = safe_r * gain;
   out_l = trim * l / (1 + __builtin_fabsf(l));
   out_r = trim * r / (1 + __builtin_fabsf(r));
  } else if (mode_ == 12) {
   float threshold = 0.001f + 0.4f * a * a,
         peak = __builtin_fmaxf(__builtin_fabsf(safe_l), __builtin_fabsf(safe_r));
   if (peak >= threshold)
    gate_open_ = true;
   else if (peak < threshold * 0.8f)
    gate_open_ = false;
   float target = gate_open_ ? 1.0f : 0.0f;
   gate_ += (target - gate_) * (gate_open_ ? attack_ : coefficient_);
   out_l *= gate_;
   out_r *= gate_;
  } else if (mode_ == 13) {
   low_l_ += (safe_l - low_l_) * coefficient_;
   low_r_ += (safe_r - low_r_) * coefficient_;
   float tilt = (a - 0.5f) * 1.5f;
   out_l = low_l_ * (1 - tilt) + (safe_l - low_l_) * (1 + tilt);
   out_r = low_r_ * (1 - tilt) + (safe_r - low_r_) * (1 + tilt);
  } else if (mode_ == 14) {
   float mid = (safe_l + safe_r) * 0.5f, side = (safe_l - safe_r) * a;
   out_l = (mid + side) * (b <= 0.5f ? 1 : 2 * (1 - b));
   out_r = (mid - side) * (b >= 0.5f ? 1 : 2 * b);
  } else if (mode_ == 15) {
   float limit = 1 - 0.9f * b, gain = 1 + 7 * a;
   out_l = __builtin_fmaxf(-limit, __builtin_fminf(limit, safe_l * gain));
   out_r = __builtin_fmaxf(-limit, __builtin_fminf(limit, safe_r * gain));
  } else if (mode_ == kVocoderFx) {
   input_l = isfinite(input_l) ? finite_insert_clip(input_l, 4) : 0;
   input_r = isfinite(input_r) ? finite_insert_clip(input_r, 4) : 0;
   unsigned mod = fx_choice_index(a, 3), carrier = fx_choice_index(b, 4);
   float input_mod = mod == 0 ? input_l : mod == 1 ? input_r : (input_l + input_r) * .5f;
   if (carrier) {
    out_l = carrier == 1 ? input_l : carrier == 2 ? input_r : input_l;
    out_r = carrier == 1 ? input_l : carrier == 2 ? input_r : input_r;
   }
   vocoder_.process(out_l, out_r, input_mod);
  } else if (is_talk(mode_)) {
   const unsigned model=talk_model(mode_);
   if(talk_external(mode_)){
    safe_l=isfinite(input_l)?finite_insert_clip(input_l,4):0;
    safe_r=isfinite(input_r)?finite_insert_clip(input_r,4):0;
   }
   const float excitation = (safe_l + safe_r) * (.5f + .35f * talk_pressure_);
   out_l = out_r = model ? resonance_.process(model,excitation,a,b,mod_buffer_) :
       talk_groups_ ? talk_groups_->collect(talk_index_, excitation, a, b) : talk_.process(excitation, a, b);
  } else if (mode_ == 21)
   rotary_.process(mod_buffer_, out_l, out_r, fx_choice_index(a, 3), b);
  else if (mode_ == 20)
   pitch_.process(out_l, out_r, int(fx_choice_index(a, 25)) - 12);
 }
 template<bool full>
 __attribute__((always_inline)) inline float mod_read(unsigned channel,float distance)const{
  if(mod_needs_clip_){
   if(distance<1)distance=1;
   if(distance>kModFrames-2)distance=kModFrames-2;
  }
  const unsigned n=unsigned(distance);
  const float frac=distance-float(n);
  const unsigned index=mod_write_-n;
  const float a=(full || mod_age_>=n)?mod_buffer_[(index&(kModFrames-1))*2+channel]:0;
  const float b=(full || mod_age_>n)?mod_buffer_[((index-1)&(kModFrames-1))*2+channel]:0;
  return a+(b-a)*frac;
 }
 __attribute__((noinline)) void process_modulation(float l,float r,float& out_l,float& out_r){
  modulate(l,r,out_l,out_r);
 }
 __attribute__((always_inline)) inline void modulate(float l,float r,float& out_l,float& out_r){
  phase_+=mod_increment_;if(phase_>=1)phase_-=1;
  if(mode_<=17){
   if(!mod_buffer_)return;
   float q=phase_+0.25f;if(q>=1)q-=1;
   const float tl=1-4*__builtin_fabsf(phase_-0.5f),tr=1-4*__builtin_fabsf(q-0.5f);
   const float left=mod_base_+mod_depth_*tl,right=mod_base_+mod_depth_*tr;
   // Once both interpolation taps are in this mode's own history,
   // the stereo reads no longer need four independent age checks.
   float dl,dr;
   if(mod_age_==kModFrames){
    dl=mod_read<true>(0,left);dr=mod_read<true>(1,right);
   }else{
    dl=mod_read<false>(0,left);dr=mod_read<false>(1,right);
    ++mod_age_;
   }
   const float feedback=mode_==16?0.12f:0.55f*mod_depth_parameter_;
   mod_buffer_[mod_write_*2]=l+dl*feedback;mod_buffer_[mod_write_*2+1]=r+dr*feedback;
   mod_write_=(mod_write_+1)&(kModFrames-1);
   out_l=(l+dl)*0.5f;out_r=(r+dr)*0.5f;
  }
  else{
   // Store both channels of an all-pass stage together. Parallelize
   // across channels only, preserving the four serial feedback stages.
#if defined(__aarch64__) && defined(__ARM_NEON)
   const float32x2_t input={l,r};
   float32x2_t coeff=vld1_f32(mod_coefficient_);
   // Use the same FP contraction policy as the scalar voice path.
   coeff+=(vld1_f32(mod_target_)-coeff)*0.02f;
   vst1_f32(mod_coefficient_,coeff);
   auto x=input+vld1_f32(mod_feedback_)*0.35f*mod_depth_parameter_;
   for(auto& stage:mod_state_){
    const auto y=vld1_f32(stage)-coeff*x;
    vst1_f32(stage,x+coeff*y);
    x=y;
   }
   vst1_f32(mod_feedback_,x);
   const auto out=vmul_n_f32(vadd_f32(input,x),0.5f);
   out_l=vget_lane_f32(out,0);out_r=vget_lane_f32(out,1);
#else
   const float input[2]={l,r};
   for(unsigned ch=0;ch<2;++ch){
    auto& coeff=mod_coefficient_[ch];
    coeff+=(mod_target_[ch]-coeff)*0.02f;
    float x=input[ch]+mod_feedback_[ch]*0.35f*mod_depth_parameter_;
    for(auto& stage:mod_state_){
     const float y=stage[ch]-coeff*x;
     stage[ch]=x+coeff*y;
     x=y;
    }
    mod_feedback_[ch]=x;
   }
   out_l=(l+mod_feedback_[0])*0.5f;out_r=(r+mod_feedback_[1])*0.5f;
#endif
  }
 }
 // State is private to each algorithm. Clear it on entry, after the old
 // processor has faded out; never walk a dormant vocoder or talk tract.
 void reset_mode(){
  switch(mode_){
  case 1:case 2:case 3:case 4:
   filter_.init(float(rate_));
   break;
  case 10:hold_count_=0;break;
  case 12:gate_=0;gate_open_=false;break;
  case 13:low_l_=low_r_=0;break;
  case 16:case 17:mod_write_=mod_age_=0;break;
  case 18:
   for(unsigned ch=0;ch<2;++ch){
    mod_target_[ch]=mod_coefficient_[ch]=mod_feedback_[ch]=0;
    for(auto& stage:mod_state_)stage[ch]=0;
   }
   break;
  case kVocoderFx:vocoder_.reset();break;
  case 20:pitch_.reset();break;
  case 21:rotary_.reset();break;
  default:
   if(is_talk(mode_)){
    if(talk_model(mode_))resonance_.reset(talk_model(mode_),rate_,mod_buffer_);
    else if(talk_groups_)talk_groups_->reset(talk_index_);
    else talk_.reset();
   }
   break;
  }
 }
 float activity_=0,last_a_=0,last_b_=0;
 unsigned rate_=48000,mode_=0,counter_=0,hold_count_=0,hold_period_=1;float inverse_rate_=1.0f/48000,wet_=0,phase_=0,cached_a_=-1,cached_b_=-1;
 float held_l_=0,held_r_=0,low_l_=0,low_r_=0,gate_=0,coefficient_=0,quant_=1,inverse_quant_=1,attack_=0;bool gate_open_=false;
 float* mod_buffer_=nullptr;unsigned mod_write_=0,mod_age_=0;bool mod_needs_clip_=false;float mod_increment_=0,mod_base_=0,mod_depth_=0,mod_depth_parameter_=0;float mod_target_[2]{},mod_coefficient_[2]{},mod_feedback_[2]{},mod_state_[4][2]{};
 StereoInsertFilter filter_;DaisyTrackDrive drive_;
 static_assert(kModFrames>=TalkResonance::capacity);
 TalkResonance resonance_;
 TrackTalkGroups* talk_groups_=nullptr;unsigned talk_index_=0;
 float talk_pressure_=0;TalkTract talk_;Rotary rotary_;PitchShiftStereo pitch_;Vocoder vocoder_;daisysp::Wavefolder folder_;
};
inline const char* track_insert_name(unsigned type){
 const auto* d=fx_descriptor(type);
 return d?d->name:fx_descriptor(0)->name;
}
inline const char* track_insert_control_name(unsigned type,unsigned field){
 const auto* d=fx_descriptor(type);
 return d && field>=1 && field<=2?d->controls[field-1].name:"";
}
}
