#include "acid_ladder.h"
#include "polyblep_saw.h"
#include <cassert>
#include <cmath>
#include <cstdio>
#include <initializer_list>

static double sine_energy(float cutoff,float resonance,float hz){
 groove::AcidLadder filter;
 filter.init(48000);
 double power=0;
 for(unsigned i=0;i<48000;++i){
  const float in=.02f*std::sin(6.283185307179586*hz*i/48000);
  const float out=filter.process(in,cutoff,resonance,1.f/48000);
  if(i>=24000)power+=double(out)*out;
 }
 return power;
}
int main(){
 const double pass=sine_energy(1800,0,80);
 const double stop=sine_energy(1800,0,9000);
 const double open=sine_energy(6800,0,9000);
 assert(pass>1 && stop<pass*.01 && open>stop*8);
 const double dry=sine_energy(1800,0,1800),resonant=sine_energy(1800,.9f,1800);
 assert(resonant>dry*2);
 groove::AcidLadder dc;dc.init(48000);
 float settled=0;for(unsigned n=0;n<48000;++n)settled=dc.process(.3f,1200,.6f,1.f/48000);
 assert(std::fabs(settled)<.0001f);
 for(unsigned rate:{8000u,32000u,44100u,48000u,96000u}){
  groove::AcidLadder filter;filter.init(rate);
  groove::PolyBlepSaw oscillator;oscillator.init(float(rate));oscillator.set_frequency(.19f*rate);
  float peak=0;
  for(unsigned n=0;n<24000;++n){
   float mix=float((n/137)%11)*.1f;
   float cutoff=80+9300*float(n%1009)/1008;
   float sample=filter.process(oscillator.process(mix),cutoff,mix,1.f/rate);
   assert(std::isfinite(sample));
   peak=std::fmax(peak,std::fabs(sample));
  }
  assert(peak>0 && peak<12);
 }
 std::printf("ACID ladder pass %.6f stop %.6f open %.6f resonant/dry %.3f\n",pass,stop,open,resonant/dry);
}
