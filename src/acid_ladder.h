#pragma once
#include <math.h>

namespace groove {
// TB-303 four-stage feedback network adapted from Open303 TeeBeeFilter,
// Copyright 2009 Robin Schmidt. See third_party/open303/LICENSE.
class AcidLadder {
 float stage_[4]{};
 float feedback_previous_=0,highpass_previous_=0;
 float highpass_pole_=0;
 float output_dc_=0,output_coupling_=0;
 float last_resonance_=-1,skew_=0;
public:
 void init(unsigned rate){
  highpass_pole_=expf(-6.283185307f*150.f/(2.f*rate));
  output_coupling_=-expm1f(-6.283185307f*15.f/rate);
 }
 float process(float input,float cutoff,float resonance,float inverse_rate){
  if(resonance!=last_resonance_){
   last_resonance_=resonance;
   skew_=-expm1f(-3.f*resonance)*1.052395696f;
  }
  // The oscillator and amplitude envelope run at the host rate. The
  // coupled ladder and its 150 Hz feedback high-pass run at twice that rate.
  const float fx=fminf(.2f,cutoff*inverse_rate*.5f)*.7071067812f;
  const float b=(.00045522346f+6.1922189f*fx)/(1.f+12.358354f*fx+4.4156345f*fx*fx);
  const float scale=fx*(fx*(fx*(fx*(fx*(fx+7198.6997f)-5837.7917f)-476.47308f)+614.95611f)+213.87126f)+16.998792f;
  const float feedback=scale*skew_;
  const float gain=2.f*(1.f+(scale/17.f-1.f)*skew_)*(1.f+skew_);
  for(unsigned i=0;i<2;++i){
   const float y=fmaxf(-1.41421356f,fminf(1.41421356f,stage_[3]));
   const float shaped=feedback*(y-y*y*y/6.f);
   const float hp=.5f*(1.f+highpass_pole_)*(shaped-feedback_previous_)+highpass_pole_*highpass_previous_;
   feedback_previous_=shaped;highpass_previous_=hp;
   stage_[0]+=2.f*b*(input-hp-stage_[0]+stage_[1]);
   stage_[1]+=b*(stage_[0]-2.f*stage_[1]+stage_[2]);
   stage_[2]+=b*(stage_[1]-2.f*stage_[2]+stage_[3]);
   stage_[3]+=b*(stage_[2]-2.f*stage_[3]);
  }
  const float output=gain*stage_[3];
  output_dc_+=output_coupling_*(output-output_dc_);
  return output-output_dc_;
 }
};
}
