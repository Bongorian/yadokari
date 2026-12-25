#pragma once
#include "../live_effects.h"

namespace groove { namespace ui {
// The model is the set of damped feedback paths before the all-pass
// diffusers. The average line length gives one readable slope per band.
struct CombTail {
 float low_seconds,high_seconds;
 static CombTail estimate(float decay,float damping,unsigned rate){
  float mean_us=350; // right channel has an additional 700 us
  for(auto us:StereoReverb::comb_us)mean_us+=us*.25f;
  const float d=StereoReverb::comb_damping(damping);
  const float feedback=StereoReverb::comb_feedback(decay);
  const float omega=6.283185307f*8000/float(rate);
  const float gain=(1-d)/sqrtf(1+d*d-2*d*cosf(omega));
  const float time=mean_us*.000001f*logf(.001f);
  return {time/logf(feedback),time/logf(feedback*gain)};
 }
};
inline float compressor_out_db(float db,float threshold_db,float ratio){
 return db<=threshold_db?db:threshold_db+(db-threshold_db)/fmaxf(1,ratio);
}
inline float reduction_db(float reduction){return -20*log10f(fmaxf(.0001f,1-reduction));}
}}
