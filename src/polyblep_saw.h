#pragma once
// PolyBLEP saw adapted from DaisySP Source/Synthesis/oscillator.cpp,
// Copyright (c) 2020 Electrosmith, Corp.; MIT license in third_party/daisysp/LICENSE.
namespace groove {
class PolyBlepSaw {
public:
 void init(float sample_rate) { rate_=sample_rate>0?sample_rate:48000; phase_=0; set_frequency(440); }
 void set_frequency(float frequency) { if(frequency<0) frequency=0; if(frequency>rate_*0.49f) frequency=rate_*0.49f; increment_=frequency/rate_; }
 void reset() { phase_=0; }
 float process(){return process(0);}
 float process(float pulse_mix){
  const float edge=correction(phase_,increment_);
  const float saw=-((2.f*phase_-1.f)-edge);
  float out=saw;
  if(pulse_mix>0){
   const float half=phase_<.5f?phase_+.5f:phase_-.5f;
   const float pulse=(phase_<.5f?1.f:-1.f)+edge-correction(half,increment_);
   out+=(pulse-saw)*pulse_mix;
  }
  phase_+=increment_;if(phase_>=1.f)phase_-=1.f;
  return out;
 }
private:
 static float correction(float phase,float dt){
  if(dt>0 && phase<dt){float t=phase/dt;return t+t-t*t-1.f;}
  if(dt>0 && phase>1.f-dt){float t=(phase-1.f)/dt;return t*t+t+t+1.f;}
  return 0;
 }
private: float rate_=48000,phase_=0,increment_=0;
};
}
