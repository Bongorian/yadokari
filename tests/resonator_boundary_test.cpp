#include "rings/dsp/resonator.h"
#undef RINGS_DSP_RESONATOR_H_
#define Resonator ReferenceResonator
#define kMaxModes kReferenceMaxModes
#include "../third_party/mutable/rings/dsp/resonator.h"
#undef kMaxModes
#undef Resonator
#include "resonator_boundary.h"
#include "update/sha256.h"
#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <memory>
#include <initializer_list>
int main(){
 unsigned cases=0;groove::update::Sha256 hash;
 for(float damping:{0.f,.2f,.5f,.9f,std::nextafter(1.f,0.f)})
 for(float structure:{0.f,.5f,.9995f})for(float brightness:{0.f,.5f,1.f})
 for(float position:{0.f,.5f,1.f})for(float hz:{55.f,440.f,8000.f}){
  auto actual=std::make_unique<rings::Resonator>();auto reference=std::make_unique<rings::ReferenceResonator>();
  std::memset(static_cast<void*>(actual.get()),0,sizeof *actual);std::memset(static_cast<void*>(reference.get()),0,sizeof *reference);actual->Init();reference->Init();
  actual->set_frequency(hz/48000);reference->set_frequency(hz/48000);actual->set_structure(structure);reference->set_structure(structure);actual->set_brightness(brightness);reference->set_brightness(brightness);actual->set_position(position);reference->set_position(position);actual->set_damping(damping);reference->set_damping(damping);
  for(unsigned b=0;b<32;++b){float input[24]{},out[24]{},aux[24]{},old[24]{},old_aux[24]{};if(!b)input[0]=.3f;actual->Process(input,out,aux,24);reference->Process(input,old,old_aux,24);assert(!std::memcmp(out,old,sizeof out) && !std::memcmp(aux,old_aux,sizeof aux));hash.add(reinterpret_cast<uint8_t*>(out),sizeof out);hash.add(reinterpret_cast<uint8_t*>(aux),sizeof aux);}
  ++cases;
 }
 assert(groove::resonator_table_lookup(rings::lut_4_decades,1.f)==rings::lut_4_decades[256]);
 assert(groove::resonator_table_lookup(rings::lut_stiffness,1.f)==rings::lut_stiffness[256]);
 for(float hz:{55.f,440.f,8000.f})for(float structure:{0.f,.5f,.9995f,1.f}){
  auto actual=std::make_unique<rings::Resonator>();std::memset(static_cast<void*>(actual.get()),0,sizeof *actual);actual->Init();actual->set_frequency(hz/48000);actual->set_structure(structure);actual->set_brightness(1);actual->set_position(1);actual->set_damping(1);
  for(unsigned b=0;b<128;++b){float in[24]{},out[24]{},aux[24]{};if(!b)in[0]=.5f;actual->Process(in,out,aux,24);for(unsigned i=0;i<24;++i)assert(std::isfinite(out[i]) && std::isfinite(aux[i]));}
 }
 // Independently change each cache input and re-initialize a sounding bank.
 rings::Resonator cached{};
 rings::ReferenceResonator original{};
 std::memset(static_cast<void*>(&cached),0,sizeof cached);
 std::memset(static_cast<void*>(&original),0,sizeof original);
 float input[24]{};
 for(unsigned block=0;block<512;++block) {
  auto update=[&](auto& r) {
   if(block%131==0)r.Init();
   if(block%37==0)r.set_structure((block%83)*.01f);
   if(block%29==0)r.set_frequency((71.f+block)/48000);
   if(block%23==0)r.set_brightness((block%91)*.01f);
   if(block%17==0)r.set_damping((block%81)*.01f);
   if(block%13==0)r.set_resolution((block%32)*2);
   if(block%7==0)r.set_position((block%101)*.01f);
  };
  update(cached);update(original);
  input[0]=block%11==0?.31f:0.f;
  float l[24],r[24],lo[24],ro[24];
  cached.Process(input,l,r,24);original.Process(input,lo,ro,24);
  assert(!std::memcmp(l,lo,sizeof l) && !std::memcmp(r,ro,sizeof r));
 }
 uint8_t digest[32];hash.finish(digest);std::printf("RESONATOR %u non-endpoint cases byte-identical to pristine upstream; endpoint defined as lut[256]=%.9g; PCM SHA256 ",cases,double(rings::lut_4_decades[256]));for(auto byte:digest)std::printf("%02x",byte);std::puts("");
}
