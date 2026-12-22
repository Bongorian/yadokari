#pragma once
#include "parameter_resolver.h"

namespace groove {
inline void kit_hit_locks(const KitStepState* step,uint8_t (&locks)[9]){
 for(unsigned i=0;i<4;++i)locks[i]=step?step->fx_lock[i]:255;
 locks[4]=step?step->level_lock:255;
 locks[5]=255; // Pan has no per-hit lock.
 locks[6]=step?step->filter_lock:255;
 locks[7]=step?step->delay_lock:255;
 locks[8]=step?step->reverb_lock:255;
}
struct KitControlSources {
 const ParameterLock* track_locks;
 unsigned cell;
 bool automation;
 const GestureOverlay& gesture;
 unsigned pattern;
 bool control_all;
 ParameterTarget control_id;
 float control_delta;
 const ModRuntime& mod;
};

// Project the active control layers onto just this pad. Only matching lanes
// need the ordered resolver. Hit locks win before the final CONTROL ALL offset.
inline void resolve_kit_targets(const ProjectState& project,const ConstTrackView& source,unsigned t,
 unsigned pad_index,const KitControlSources& controls,const uint8_t (&hit)[9],float (&insert)[4],float (&mix)[5]){
 const unsigned fx_id=320+4*pad_index,mix_id=kit_mix_parameter_id(pad_index,0);
 unsigned mask=0;
 auto mark=[&](unsigned id){
  if(id>=fx_id && id<fx_id+4)mask|=1u<<(id-fx_id);
  else if(id>=mix_id && id<mix_id+5)mask|=1u<<(4+id-mix_id);
 };
 if(controls.automation)for(const auto& lane:source.automation)if(lane.enabled)mark(lane.parameter);
 const auto& gesture=controls.gesture;
 for(unsigned i=0;i<gesture.count;++i){
  const auto& point=gesture.points[i];
  if(point.track==t && point.pattern==controls.pattern)mark(point.parameter);
 }
 for(unsigned i=0;i<8;++i)if(project.macros[i].active || gesture.macro_active[i])
  for(const auto& route:project.macros[i].routes)if(route.enabled && (route.tracks&(1u<<t)))mark(route.parameter);
 for(unsigned i=0;i<kLocks;++i)if(controls.track_locks[i].enabled)mark(controls.track_locks[i].id);

 // Pad FX and mix rows have one discrete selector and eight linear
 // controls. Resolve a plain snapshot in one pass, preserving per-hit
 // locks and the same clamping as the ordered resolver below.
 if(!mask && !controls.control_all && (project.morph_enabled || gesture.morph_active) &&
    !(gesture.scene && gesture.scene->includes(t))){
  const float position=__builtin_fmaxf(0,__builtin_fminf(1,gesture.morph_active?gesture.morph:project.morph_position));
  const auto* a=project.morph_a[t].values;
  const auto* b=project.morph_b[t].values;
  const unsigned type=morph_index(fx_id);
  const float selector=hit[0]!=255?float(hit[0]):position<.5f?a[type]:b[type];
  insert[0]=clamp_target(fx_id,selector);
  for(unsigned i=1;i<9;++i){
   const unsigned row=morph_index(i<4?fx_id+i:mix_id+i-4);
   const float x=hit[i]!=255?float(hit[i])/127:a[row]+(b[row]-a[row])*position;
   const float value=__builtin_fmaxf(i==5?-1.f:0.f,__builtin_fminf(1.f,x));
   if(i<4)insert[i]=value;
   else mix[i-4]=value;
  }
  return;
 }
 const auto& pad=source.kit.pads[pad_index];
 const float bases[]={pad.insert_fx[0],pad.insert_fx[1],pad.insert_fx[2],pad.insert_fx[3],
                      pad.level,pad.pan,pad.filter,pad.delay_send,pad.reverb_send};
 for(unsigned i=0;i<9;++i){
  const auto id=ParameterTarget(i<4?fx_id+i:mix_id+i-4);
  ParameterValue value{bases[i],0};
  if(hit[i]!=255){
   value.value=i?float(hit[i])/127:float(hit[i]);
   value=finish_target(value,id,controls.control_all,controls.control_id,controls.control_delta);
  }else if(mask&(1u<<i)){
   value=resolve_target_value(project,source,t,id,value.value,controls.track_locks,controls.cell,
     controls.control_all,controls.control_id,controls.control_delta,controls.automation,&gesture,controls.pattern,nullptr,&controls.mod);
  }else if(project.morph_enabled || gesture.morph_active || (controls.control_all && controls.control_id==id)){
   apply_target_morph(value,project,source,t,id,&gesture);
   value=finish_target(value,id,controls.control_all,controls.control_id,controls.control_delta);
  }
  if(i<4)insert[i]=value.value;
  else mix[i-4]=value.value;
 }
}
}
