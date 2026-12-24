#pragma once
#include <math.h>
#if defined(__aarch64__)
#include <arm_neon.h>
#endif

namespace groove {
// Four groups of four independent analysis and synthesis bands. Sharing the
// coefficients between the three filters also keeps the whole bank local.
class Vocoder {
 using Quad = float __attribute__((vector_size(16)));
 struct Filter {
  Quad z1{},z2{};
  Quad process(Quad drive,Quad a1,Quad a2){
   const Quad y=drive+z1;
   z1=z2-a1*y;
   z2=-drive-a2*y;
   return y;
  }
 };
 struct Group {
  Quad b{},a1{},a2{},envelope{};
  Filter analysis,carrier[2];
 };
 Group groups_[4]{};
 float attack_=0,release_=0;
public:
 void levels(float* out)const{
  for(unsigned i=0;i<4;++i)__builtin_memcpy(out+i*4,&groups_[i].envelope,sizeof(Quad));
 }
 void init(unsigned rate){
  const float sr=float(rate?rate:48000);
  attack_=1-expf(-1/(sr*.005f));release_=1-expf(-1/(sr*.080f));
  for(unsigned i=0;i<16;++i){
   auto& g=groups_[i/4];
   float hz=80*powf(100.f,float(i)/15);
   if(hz>sr*.4f)hz=sr*.4f;
   const float w=6.2831853f*hz/sr,alpha=sinf(w)/(2*3.2f),inv=1/(1+alpha);
   g.b[i%4]=alpha*inv;
   g.a1[i%4]=-2*cosf(w)*inv;
   g.a2[i%4]=(1-alpha)*inv;
  }
  reset();
 }
 void reset(){
  for(auto& g:groups_){
   g.envelope=Quad{};
   g.analysis=g.carrier[0]=g.carrier[1]=Filter{};
  }
 }
 void process(float& l,float& r,float mod){
  Quad left{},right{};
  for(auto& g:groups_){
   const Quad signal=g.analysis.process(g.b*mod,g.a1,g.a2);
   Quad gain;
#if defined(__aarch64__)
   const Quad m=vabsq_f32(signal);
   const Quad alpha=vbslq_f32(vcgtq_f32(m,g.envelope),vdupq_n_f32(attack_),vdupq_n_f32(release_));
   g.envelope+=(m-g.envelope)*alpha;
   gain=vminq_f32(vdupq_n_f32(4),g.envelope*12.f);
#else
   for(unsigned i=0;i<4;++i){
    const float m=fabsf(signal[i]);
    g.envelope[i]+=(m-g.envelope[i])*(m>g.envelope[i]?attack_:release_);
    gain[i]=fminf(4,g.envelope[i]*12);
   }
#endif
   left+=g.carrier[0].process(g.b*l,g.a1,g.a2)*gain;
   right+=g.carrier[1].process(g.b*r,g.a1,g.a2)*gain;
  }
  l=((left[0]+left[1])+(left[2]+left[3]))*.8f;
  r=((right[0]+right[1])+(right[2]+right[3]))*.8f;
 }
};
}
