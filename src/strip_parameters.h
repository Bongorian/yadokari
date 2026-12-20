#pragma once
#include "parameter_resolver.h"

namespace groove {
// Track mixer IDs 1..12 and compressor/insert IDs 87..101. All have
// track-owned scene endpoints. SOUND-local routes cannot address this bank.
struct StripParameters {
 static constexpr unsigned count=27;
 static constexpr unsigned index(ParameterTarget id){
  return id>=1 && id<=12?id-1:id>=87 && id<=101?12+id-87:count;
 }
 static constexpr ParameterTarget target(unsigned i){return ParameterTarget(i<12?1+i:87+i-12);}
 float values[count];

 explicit StripParameters(const ConstTrackView& track):
  values{track.level,track.pan,track.cutoff,track.drive,track.delay_send,track.crusher,
         track.lfo_depth,track.lfo_rate,track.aftertouch_depth,track.reverb_send,track.lfo_sync,track.lfo_division}{
  for(unsigned i=0;i<7;++i)values[12+i]=track.compressor[i];
  for(unsigned i=0;i<8;++i)values[19+i]=track.insert_fx[i];
 }
};

// Scene interpolation and final clamping are independent. Check their exact
// inputs so edits at a fixed scene position and signed zero are preserved.
class StripMorphCache {
 struct Entry {float a=0,b=0,value=0;};
 Entry entries_[StripParameters::count]{};
 struct Clamp {uint32_t input;float output;};
 Clamp clamps_[StripParameters::count]{};
 bool clamps_valid_=false;
 float position_=0;
 bool valid_=false;
 static uint32_t bits(float value){uint32_t result;__builtin_memcpy(&result,&value,sizeof(result));return result;}
public:
 void finish(StripParameters& strip,bool control_all,ParameterTarget control_id,float delta){
  for(unsigned i=0;i<strip.count;++i){
   const auto id=strip.target(i);
   const float raw=strip.values[i];
   auto& cached=clamps_[i];
   if(!clamps_valid_ || cached.input!=bits(raw))
    cached={bits(raw),clamp_target(id,raw)};
   // CONTROL ALL applies its offset before rounding and clipping. Never
   // feed it the cached result or store the temporary offset in the cache.
   strip.values[i]=control_all && id==control_id
    ?finish_target({raw,0},id,true,control_id,delta).value:cached.output;
  }
  clamps_valid_=true;
 }
 void apply(StripParameters& strip,const ParameterSnapshot& a,const ParameterSnapshot& b,float position){
  const bool moved=bits(position)!=bits(position_);
  for(unsigned i=0;i<StripParameters::count;++i){
   const auto id=StripParameters::target(i);
   const unsigned row=morph_index(id);
   const float left=a.values[row],right=b.values[row];
   auto& entry=entries_[i];
   // Preserve the resolver's signed zero even at coincident endpoints.
   if(!valid_ || bits(entry.a)!=bits(left) || bits(entry.b)!=bits(right) || (moved && (left!=right || left==0))){
    entry={left,right,interpolate_target(id,left,right,position)};
   }
   strip.values[i]=entry.value;
  }
  position_=position;
  valid_=true;
 }
};

// Scatter the active layers in resolver order. Each route list is traversed
// once per strip refresh, regardless of how many controls the strip exposes.
inline void resolve_strip_parameters(StripParameters& strip,StripMorphCache& morph,
 const ProjectState& project,const ConstTrackView& track,unsigned t,const ParameterLock* locks,
 unsigned cell,bool automation,const GestureOverlay& gesture,unsigned pattern,
 const ModRuntime& mod,bool control_all,ParameterTarget control_id,float delta){
 if(gesture.scene && gesture.scene->includes(t)){
  for(unsigned i=0;i<strip.count;++i)gesture.scene->resolve(t,strip.target(i),strip.values[i]);
 }else if(project.morph_enabled || gesture.morph_active)
  morph.apply(strip,project.morph_a[t],project.morph_b[t],gesture.morph_active?gesture.morph:project.morph_position);
 if(automation)for(const auto& lane:track.automation){
  const unsigned i=StripParameters::index(lane.parameter);
  if(lane.enabled && i<strip.count)strip.values[i]=apply_layer(strip.values[i],lane.values[cell%lane.length],lane.mode);
 }
 for(unsigned n=0;n<gesture.count;++n){
  const auto& point=gesture.points[n];
  const unsigned i=StripParameters::index(point.parameter);
  if(i<strip.count && point.track==t && point.pattern==pattern)strip.values[i]=point.value;
 }
 for(unsigned n=0;n<8;++n){
  const auto& macro=project.macros[n];
  if(!macro.active && !gesture.macro_active[n])continue;
  const float drive=gesture.macro_active[n]?gesture.macros[n]:macro.value;
  for(const auto& route:macro.routes){
   const unsigned i=StripParameters::index(route.parameter);
   if(i>=strip.count || !route.enabled || !(route.tracks&(1u<<t)))continue;
   ParameterValue value{strip.values[i],0};
   apply_mod_route(value,route.parameter,route,drive,&mod,FromMacro);
   strip.values[i]=value.value;
  }
 }
 for(unsigned n=0;n<kLocks;++n){
  const unsigned i=StripParameters::index(locks[n].id);
  if(locks[n].enabled && i<strip.count)strip.values[i]=locks[n].value;
 }
 morph.finish(strip,control_all,control_id,delta);
}
}
