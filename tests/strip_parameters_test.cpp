#include "strip_parameters.h"
#include "mixer_smoothing.h"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <memory>
#include <initializer_list>

using namespace groove;

static void check_mix_smoothing(){
 MixerSmoothing smoothing;
 float current[9]={-0.0f,1,.625f,1,0,0,.1f,.1f,1};
 float target[9]={0,0,.625f,.7f,1,-0.0f,.1f,.3f,1};
 float expected[9];std::memcpy(expected,current,sizeof expected);
 bool rounded_fixed_point=false;
 for(unsigned sample=0;sample<40000;++sample){
  if(sample==12007 || sample==27513){
   target[2]=sample==12007?.037f:.625f;target[6]=sample==12007?.73f:.1f;
   smoothing.wake();
  }
  const float previous=expected[3];
  for(unsigned i=0;i<9;++i)expected[i]+=(target[i]-expected[i])*.005f;
  smoothing.advance<9>(current,target,sample%24==0);
  assert(std::memcmp(expected,current,sizeof expected)==0);
  rounded_fixed_point|=previous==expected[3] && previous!=target[3];
 }
 assert(rounded_fixed_point);
}

int main(){
 check_mix_smoothing();
 auto project=std::make_unique<ProjectState>();
 make_empty_project(*project);
 // Every serialized row has one inverse, all other addresses have the sentinel.
 uint16_t rows[65536];
 for(auto& row:rows)row=kCommonMorphParameters;
 for(unsigned i=0;i<kCommonMorphParameters;++i){
  const auto id=morph_parameter_at(i);
  assert(rows[id]==kCommonMorphParameters && parameter_descriptor(id));
  rows[id]=uint16_t(i);
 }
 for(unsigned i=0;i<65536;++i)assert(morph_index(uint16_t(i))==rows[i]);

 for(unsigned t:{0u,7u,15u}){
  auto track=track_at(*project,0,t);
  StripMorphCache cache;
  for(unsigned i=0;i<StripParameters::count;++i){
   const auto id=StripParameters::target(i);
   assert(StripParameters::index(id)==i && macro_target_allowed(id));
   const auto& d=*parameter_descriptor(id);
   const auto value=[&](float x){return clamp_target(id,d.minimum+(d.maximum-d.minimum)*x);};
   assert(set_parameter_base(*project,track,id,value(.31f)));
   project->morph_a[t].values[morph_index(id)]=value(.18f);
   project->morph_b[t].values[morph_index(id)]=value(.83f);
  }
  for(unsigned n=0;n<120;++n){
   const auto id=StripParameters::target(n%StripParameters::count);
   auto& lane=track.automation[0];
   lane.enabled=true;lane.parameter=id;lane.mode=LayerMode(n%3);lane.length=3;
   lane.values[0]=.21f;lane.values[1]=.48f;lane.values[2]=.64f;
   track.automation[1]=lane;track.automation[1].length=2;track.automation[1].mode=LayerMode::Add;
   const auto next=StripParameters::target((n+1)%StripParameters::count);
   const auto other=StripParameters::target((n+2)%StripParameters::count);
   auto& macro=project->macros[0];macro.active=n%2;macro.value=.38f;
   macro.routes[0]={true,next,uint16_t(1u<<t),.21f,.95f,LayerMode(n%3),MacroCurve(n%4),ModSource(n%5)};
   macro.routes[1]={true,next,0xffff,.14f,.29f,LayerMode::Add};
   macro.routes[2]={true,next,uint16_t(~(1u<<t)),.95f,1,LayerMode::Replace};
   GestureOverlay gesture;
   gesture.apply({0,id,.67f,uint8_t(t),3});gesture.apply({0,id,.11f,uint8_t(t),4});
   gesture.macro_active[0]=n%3==0;gesture.macros[0]=.72f;
   ParameterLock locks[kLocks]{};
   locks[0]={other,.28f,true};locks[1]={other,.65f,true};
   const ModRuntime mod{.19f,.38f,.57f,.76f};
   project->morph_enabled=n%4!=0;
   project->morph_position=float((n/3)%5)*.25f;
   gesture.morph_active=n%7==0;gesture.morph=.39f;
   // Also replace endpoints under an unchanged mix and alternate signed zeros.
   project->morph_a[t].values[morph_index(2)]=n%2?0.0f:-0.0f;
   project->morph_b[t].values[morph_index(2)]=n%2?-0.0f:0.0f;
   project->morph_a[t].values[morph_index(8)]=n%5?1.37f:3.14f;
   // Keep the raw inputs fixed while CONTROL ALL moves, changes target,
   // and releases. Cached limits must not alter pre-clamp modulation.
   for(unsigned repeat=0;repeat<5;++repeat){
    StripParameters strip(track);
    const bool automation=n%5!=0,control=repeat<4;
    const auto controlled=repeat==3?id:other;
    const float delta=repeat==2?-.37f:.12f;
    const unsigned pattern=n%4?3:5;
    resolve_strip_parameters(strip,cache,*project,track,t,locks,n,automation,gesture,pattern,mod,control,controlled,delta);
    for(unsigned i=0;i<strip.count;++i){
     const auto target=strip.target(i);
     const float reference=resolve_target_value(*project,track,t,target,parameter_base(*project,track,target),
      locks,n,control,controlled,delta,automation,&gesture,pattern,nullptr,&mod).value;
     assert(std::memcmp(&strip.values[i],&reference,sizeof(float))==0);
    }
   }
  }
 }
 puts("27 mixer targets bit-identical across layer combinations, edits and hot/cold scene caches");
}
