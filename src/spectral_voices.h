#pragma once
#include "Synthesis/harmonic_osc.h"
#include "Control/adsr.h"
#include <math.h>
namespace groove {
inline void additive_weights(const float* p,float* weights){
 for(unsigned i=0;i<16;++i)weights[i]=p[9+i]*powf(float(i+1),-2*(1-p[0]));
}
inline void additive_shape(const float* p,const float* weights,float* out,float motion){
 const float even=fminf(1,2*p[1]),odd=fminf(1,2*(1-p[1]));
 float sum=0;
 for(unsigned i=0;i<16;++i){
  const float distance=(float(i+1)-p[2]-motion*4)/p[3];
  out[i]=weights[i]*expf(-.5f*distance*distance)*(i&1?even:odd);
  sum+=out[i];
 }
 if(sum>0)for(unsigned i=0;i<16;++i)out[i]*=.95f/sum;
}
inline void additive_spectrum(const float* p,float* out,float motion=0){
 float weights[16];additive_weights(p,weights);additive_shape(p,weights,out,motion);
}
class SpectralEnvelope {
protected:
 float visual_envelope_[4]{};daisysp::Adsr envelope_;float rate_=48000,velocity_=0,level_=0;bool active_=false;
 void envelope_parameters(const float* p){for(unsigned i=0;i<4;++i)visual_envelope_[i]=p[5+i];envelope_.SetTime(daisysp::ADSR_SEG_ATTACK,p[5]);envelope_.SetTime(daisysp::ADSR_SEG_DECAY,p[6]);envelope_.SetSustainLevel(p[7]);envelope_.SetTime(daisysp::ADSR_SEG_RELEASE,p[8]);}
 bool envelope_next(bool gate){level_=envelope_.Process(gate);if(!gate && !envelope_.IsRunning())active_=false;return active_;}
public:
 void visual_envelope(float* out)const{for(unsigned i=0;i<4;++i)out[i]=visual_envelope_[i];}
 bool active()const{return active_;}
 float level()const{return level_;}
};
class AdditiveVoice:public SpectralEnvelope {
 daisysp::HarmonicOscillator<16> oscillator_{};
 float values_[25]{},weights_[16]{},amplitudes_[16]{},targets_[16]{},motion_=0,increment_=0,frequency_=440;
 unsigned frame_=0;
 bool weights_dirty_=true,shape_dirty_=true,smoothing_=false;
 void update_spectrum(float motion){
  if(weights_dirty_){additive_weights(values_,weights_);weights_dirty_=false;}
  additive_shape(values_,weights_,targets_,motion);
  shape_dirty_=false;
 }
public:
 void spectrum(float* out)const{for(unsigned i=0;i<16;++i)out[i]=active_?amplitudes_[i]:0;}
 // The pinned numeric-only vendor object has an empty user constructor;
 // Init reads its prior frequency/index/recalc fields before setting them.
 AdditiveVoice(){__builtin_memset(static_cast<void*>(&oscillator_),0,sizeof oscillator_);}
 void init(unsigned rate){
  rate_=float(rate);increment_=.3f/rate_;oscillator_.Init(rate_);frequency_=440;envelope_.Init(rate_);active_=false;
 }
 void parameters(const float* p){
  weights_dirty_|=values_[0]!=p[0] || __builtin_memcmp(values_+9,p+9,16*sizeof(float))!=0;
  shape_dirty_|=weights_dirty_ || __builtin_memcmp(values_+1,p+1,4*sizeof(float))!=0;
  __builtin_memcpy(values_,p,sizeof values_);envelope_parameters(p);
 }
 void trigger(float velocity,const float* p){
  init(unsigned(rate_));parameters(p);velocity_=velocity;motion_=0;frame_=0;
  update_spectrum(0);__builtin_memcpy(amplitudes_,targets_,sizeof amplitudes_);
  oscillator_.SetAmplitudes(amplitudes_);smoothing_=false;active_=true;
 }
 float next(float hz,bool gate){
  if(!active_ || !envelope_next(gate))return 0;
  if((frame_++&63)==0 && (shape_dirty_ || values_[4]!=0)){
   update_spectrum(sinf(motion_*6.2831853f)*values_[4]);smoothing_=true;
  }
  if(smoothing_){
   for(unsigned i=0;i<16;++i)amplitudes_[i]+=(targets_[i]-amplitudes_[i])*.01f;
   oscillator_.SetAmplitudes(amplitudes_);
   // Keep the inner loop vectorizable. Only a static target can stay at
   // the floating-point fixed point after this control interval.
   if(!(frame_&2047) && values_[4]==0){
    smoothing_=false;
    for(unsigned i=0;i<16;++i)
     smoothing_|=amplitudes_[i]+(targets_[i]-amplitudes_[i])*.01f!=amplitudes_[i];
   }
  }
  const float pitch=fminf(hz,rate_*.45f);
  if(pitch!=frequency_){oscillator_.SetFreq(pitch);frequency_=pitch;}
  motion_+=increment_;if(motion_>=1)motion_-=1;
  return oscillator_.Process()*level_*velocity_*.4f;
 }
};
inline float phase_distortion_map(float phase,unsigned wave,float distortion){float corner=.5f-.48f*distortion;float x=phase<corner?phase*.5f/corner:.5f+(phase-corner)*.5f/(1-corner);if(wave==1)x=phase<.5f?x:phase;else if(wave==2)x=phase<corner?phase/corner:1;else if(wave==3)x=phase<.5f?powf(phase*2,1+3*distortion)*.5f:1-powf((1-phase)*2,1+3*distortion)*.5f;return x;}
class PhaseDistVoice:public SpectralEnvelope {
 float values_[9]{},phase_=0,motion_=0,distortion_=0,dc_in_=0,dc_out_=0,dc_coefficient_=0;
public:
 void init(unsigned rate){rate_=float(rate);envelope_.Init(rate_);dc_in_=dc_out_=0;dc_coefficient_=expf(-6.2831853f*5/rate_);active_=false;}
 void parameters(const float* p){for(unsigned i=0;i<9;++i)values_[i]=p[i];envelope_parameters(p);}
 void trigger(float velocity,const float* p){init(unsigned(rate_));parameters(p);velocity_=velocity;phase_=motion_=0;distortion_=p[1];active_=true;}
 float next(float hz,bool gate){if(!active_ || !envelope_next(gate))return 0;float target=fmaxf(0,fminf(1,values_[1]+values_[2]*level_+values_[3]*sinf(motion_*6.2831853f)*.25f));distortion_+=(target-distortion_)*.002f;float sum=0,step=fminf(hz/rate_,.45f)*.25f;for(unsigned i=0;i<4;++i){sum+=sinf(phase_distortion_map(phase_,unsigned(values_[0]),distortion_)*6.2831853f);phase_+=step;if(phase_>=1)phase_-=1;}motion_+=values_[4]/rate_;if(motion_>=1)motion_-=1;float raw=sum*.25f,ac=raw-dc_in_+dc_coefficient_*dc_out_;dc_in_=raw;dc_out_=ac;return ac*.4f*level_*velocity_;}
};
}
