#pragma once
#include "stmlib/dsp/cosine_oscillator.h"
#include "stmlib/dsp/filter.h"

namespace groove {
// Four independent poles per vector. Keep an entire group's state in
// registers for the block. A moving pickup uses the original per-frame
// path so that interpolation and audio-rate position remain continuous.
inline void render_fixed_modes(stmlib::Svf* filters, int modes, float position,
                               const float* in, float* out, float* aux, unsigned frames) {
 using Four = float __attribute__((vector_size(16)));
 stmlib::CosineOscillator weights;
 weights.Init<stmlib::COSINE_OSCILLATOR_APPROXIMATE>(position);
 weights.Start();
 float excitation[24], odd[24]{}, even[24]{};
 for(unsigned i=0;i<frames;++i)excitation[i]=in[i]*.125f;
 int j=0;
 for(;j+4<=modes;j+=4){
  Four g,r,h,a,b,amp;
  for(int k=0;k<4;++k){
   auto& f=filters[j+k];
   g[k]=f.g();r[k]=f.r();h[k]=f.h();
   a[k]=f.band_state();b[k]=f.low_state();amp[k]=weights.Next();
  }
  for(unsigned i=0;i<frames;++i){
   const Four hp=(excitation[i]-r*a-g*a-b)*h;
   const Four bp=g*hp+a;
   a=g*hp+bp;
   const Four lp=g*bp+b;
   b=g*bp+lp;
   // Preserve the alternating pickup outputs and mode order.
   odd[i]+=amp[0]*bp[0];even[i]+=amp[1]*bp[1];
   odd[i]+=amp[2]*bp[2];even[i]+=amp[3]*bp[3];
  }
  for(int k=0;k<4;++k)filters[j+k].restore_state(a[k],b[k]);
 }
 // The original loop processes a pair even for an odd cutoff count.
 for(;j<modes;j+=2){
  const float x=weights.Next(),y=weights.Next();
  for(unsigned i=0;i<frames;++i){
   odd[i]+=x*filters[j].Process<stmlib::FILTER_MODE_BAND_PASS>(excitation[i]);
   even[i]+=y*filters[j+1].Process<stmlib::FILTER_MODE_BAND_PASS>(excitation[i]);
  }
 }
 for(unsigned i=0;i<frames;++i){out[i]=odd[i];aux[i]=even[i];}
}
}
