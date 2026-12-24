#include "drum_gm.h"
#include "engine.h"
#include "kit_parameter_resolver.h"
#include "alloc_policy.h"
#include "pcm_output.h"
#include "note_transform.h"
#include "instrument_math.h"
#include <math.h>
namespace groove {
void Engine::refresh_cc(unsigned t){
 auto& r=runtime_[t];const auto& state=track(t);
 if(state.instrument!=Instrument::ExternalMidi){
  // Returning to the same external channel still needs the full bank,
  // program and controller state, even if no controller value changed.
  r.nrpn_channel=r.cc_channel=r.program_channel=255;
  r.cc_primed=false;
  return;
 }
 {uint64_t h=1469598103934665603ULL;auto mix=[&](uint64_t v){h^=v;h*=1099511628211ULL;};auto mixf=[&](float f){uint32_t u;__builtin_memcpy(&u,&f,4);mix(u);};
  mix(cc_generation_);mix(r.pattern);mix(r.automation_cell);mix(r.automation_live?1:0);mix(control_all_?1:0);mix(control_all_id_);mixf(control_all_delta_);mix(state.midi_channel);mix(state.midi_program);mix(project_->morph_enabled?1:0);mixf(project_->morph_position);
  for(unsigned i=0;i<16;i+=8){uint64_t w;__builtin_memcpy(&w,&state.midi_cc_used[i],8);mix(w);}
  for(unsigned i=0;i<kLocks;++i){const auto& l=r.active_locks[i];mix(l.id);mix(l.enabled?1:0);mixf(l.value);}
  bool gesture_live=gesture_overlay_.count || gesture_overlay_.morph_active;for(bool b:gesture_overlay_.macro_active)gesture_live=gesture_live||b;
  if(!gesture_live && r.cc_primed && !r.cc_dirty && h==r.cc_hash)return;
  r.cc_hash=h;r.cc_primed=true;r.cc_dirty=false;
 }
 if(r.program_channel!=state.midi_channel){r.program_channel=state.midi_channel;r.program_sent=255;}
 if(r.cc_channel!=state.midi_channel){
  for(auto& value:r.cc_sent)value=255;
  r.cc_channel=state.midi_channel;
 }
 bool wanted[128]{};
 for(unsigned cc=0;cc<128;++cc)
  wanted[cc]=r.cc_held[cc] || (state.midi_cc_used[cc/8]&(1u<<(cc%8)));
 for(const auto& lock:r.active_locks)if(lock.enabled && lock.id>=128 && lock.id<256)wanted[lock.id-128]=true;
 for(const auto& lane:state.automation)if(r.automation_live && lane.enabled && lane.parameter>=128 && lane.parameter<256)wanted[lane.parameter-128]=true;
 for(unsigned mi=0;mi<8;++mi)if(project_->macros[mi].active || gesture_overlay_.macro_active[mi])for(const auto& route:project_->macros[mi].routes)if(route.enabled && route.parameter>=128 && route.parameter<256 && (route.tracks&(1u<<t)))wanted[route.parameter-128]=true;
 for(unsigned i=0;i<gesture_overlay_.count;++i){const auto& p=gesture_overlay_.points[i];if(p.track==t && p.pattern==r.pattern && p.parameter>=128 && p.parameter<256)wanted[p.parameter-128]=true;}
 wanted[1]=wanted[1] || r.strip_mod_active;
 // These controller values have a retry path. Leave the Note Off reserve
 // intact without reporting a dropped event or aborting a MIDI recording.
 auto send_cc=[&](unsigned cc){
  if(!wanted[cc] && !(control_all_ && control_all_id_==128+cc))return true;
  auto value=resolve_parameter(*project_,state,t,uint16_t(128+cc),r.active_locks,
      unsigned(r.automation_cell),control_all_,control_all_id_,control_all_delta_,
      nullptr,r.automation_live,&gesture_overlay_,r.pattern);
  const bool strip=cc==1 && r.strip_mod_active;
  const uint8_t v=strip?uint8_t(r.strip_mod*127+0.5f):uint8_t(value.value);
  if(r.cc_sent[cc]!=v){
   if(!midi_room() || !midi(uint8_t(0xb0|state.midi_channel),uint8_t(cc),v)){
    r.cc_held[cc]=true;r.cc_dirty=true;return false;
   }
   r.cc_sent[cc]=v;
   if(cc==0 || cc==32)r.program_sent=255;
  }
  r.cc_held[cc]=value.sources!=0 || strip;
  return true;
 };
 // Never send an incomplete bank selection ahead of Program Change.
 if(!send_cc(0) || !send_cc(32))return;
 if(state.midi_program<128 && r.program_sent!=state.midi_program){
  if(!midi_room() || !midi(uint8_t(0xc0|state.midi_channel),state.midi_program,0,2)){
   r.cc_dirty=true;return;
  }
  r.program_delivered(state.midi_program);
  expression_resend_mask_|=uint16_t(1u<<t);
 }else if(state.midi_program==128)r.program_sent=255;
 for(unsigned cc=1;cc<128;++cc)if(cc!=32 && !send_cc(cc))return;
 if(r.nrpn_channel!=state.midi_channel){for(auto& value:r.nrpn_sent)value=65535;r.nrpn_channel=state.midi_channel;}
 for(unsigned slot=0;slot<4;++slot){const auto& cfg=state.nrpn[slot];if(!cfg.enabled){r.nrpn_sent[slot]=65535;continue;}uint16_t id=uint16_t(256+slot);auto v=resolve_parameter(*project_,state,t,id,r.active_locks,unsigned(r.automation_cell),control_all_,control_all_id_,control_all_delta_,nullptr,r.automation_live,&gesture_overlay_,r.pattern);uint16_t value=uint16_t(v.value);if(r.nrpn_sent[slot]==value && r.nrpn_number[slot]==cfg.number && r.nrpn_type[slot]==unsigned(cfg.registered))continue;
  // Reserve a whole six-message transaction and the normal Note Off reserve.
  if(!midi_room(6) || (midi_capture_active_ && !midi_capture_internal_ && midi_capture_events_->free_space()<7)){r.cc_dirty=true;continue;}
  uint8_t status=uint8_t(0xb0|state.midi_channel);midi(status,cfg.registered?101:99,uint8_t(cfg.number>>7));midi(status,cfg.registered?100:98,uint8_t(cfg.number&127));midi(status,6,uint8_t(value>>7));midi(status,38,uint8_t(value&127));midi(status,101,127);midi(status,100,127);r.nrpn_sent[slot]=value;r.nrpn_number[slot]=cfg.number;r.nrpn_type[slot]=uint8_t(cfg.registered);
 }
}
static unsigned shared_effect_priority(unsigned sources){
 if(sources&FromControlAll)return 6;
 if(sources&FromLock)return 5;
 if(sources&FromMacro)return 4;
 if(sources&FromGesture)return 3;
 if(sources&FromAutomation)return 2;
 return sources&FromMorph?1:0;
}
void Engine::refresh_group_effects(uint16_t (&master_tracks)[13]){
 // Choose the winning track before resolving values. A lower layer
 // on that track may still affect an additive/multiplicative route, so
 // the winner goes through the full resolver with all its source flags.
 uint16_t candidates[90]{};
 uint32_t touched[3]{};
 uint8_t ranks[90+13]{};
 auto mark=[&](ParameterTarget id,unsigned tracks,unsigned source){
  const bool master=id>=64 && id<=76;
  if(!master && (id<384 || id>=474))return;
  const unsigned index=master?90+id-64:id-384;
  if(index<GroupMorphCache::count)touched[index/32]|=1u<<(index%32);
  auto& winner=master?master_tracks[id-64]:candidates[index];
  // Even a dormant group row supplies track zero's scene origin.
  if(!tracks || !source){
   if(!master && !winner)winner=1;
   return;
  }
  const unsigned rank=shared_effect_priority(source);
  const unsigned first=tracks&-tracks;
  if(rank>ranks[index] || (rank==ranks[index] && first<winner)){
   ranks[index]=uint8_t(rank);
   winner=uint16_t(first);
  }
 };
 if(control_all_)mark(control_all_id_,1,FromControlAll);
 for(unsigned i=0;i<gesture_overlay_.count;++i){
  const auto& point=gesture_overlay_.points[i];
  if(point.track<kTracks)mark(point.parameter,1u<<point.track,
    point.pattern==runtime_[point.track].pattern?unsigned(FromGesture):0u);
 }
 // Shared buses have no per-voice modulation context. Dynamic routes
 // are ignored by apply_mod_route even when the macro itself is active.
 for(unsigned m=0;m<8;++m)if(project_->macros[m].active || gesture_overlay_.macro_active[m])
  for(const auto& route:project_->macros[m].routes)if(route.enabled)
   mark(route.parameter,route.tracks,route.source==ModSource::Macro?unsigned(FromMacro):0u);
 for(unsigned t=0;t<kTracks;++t){
  const auto& r=runtime_[t];
  for(const auto& lock:r.active_locks)if(lock.enabled)mark(lock.id,1u<<t,FromLock);
  if(r.automation_live)for(const auto& lane:track(t).automation)
   if(lane.enabled)mark(lane.parameter,1u<<t,FromAutomation);
 }
 bool morph=project_->morph_enabled || gesture_overlay_.morph_active;float position=gesture_overlay_.morph_active?gesture_overlay_.morph:project_->morph_position;
 // Re-evaluate changed layers and the rows they just released. Plain
 // morph rows need no resolver work until either endpoint or the slider
 // changes. Comparing actual inputs also covers replacing a project at
 // the same position and editing an endpoint during playback.
 constexpr unsigned first=morph_index(384);
 static_assert([]{for(unsigned i=0;i<GroupMorphCache::count;++i)
   if(morph_index(384+i)!=morph_index(384)+i)return false;
  return true;
 }());
 auto& cache=group_morph_;
 const auto* a=project_->morph_a[0].values+first;
 const auto* b=project_->morph_b[0].values+first;
 const bool reuse=morph && cache.valid &&
                  !__builtin_memcmp(a,cache.a,sizeof(cache.a)) && !__builtin_memcmp(b,cache.b,sizeof(cache.b));
 if(morph && !reuse){
  __builtin_memcpy(cache.a,a,sizeof(cache.a));
  __builtin_memcpy(cache.b,b,sizeof(cache.b));
  for(auto& word:cache.moving)word=0;
  for(unsigned i=0;i<GroupMorphCache::count;++i)
   if(MixerSmoothing::changed(a[i],b[i]) || (a[i]==0 && __builtin_signbit(a[i])))cache.moving[i/32]|=1u<<(i%32);
 }
 const bool moved=MixerSmoothing::changed(position,cache.position);
 cache.position=position;
 // Without a morph, compare the ten contiguous controls and the parallel
 // amount per bus. Always revisit current and released overrides below.
 const bool plain=!morph && cache.plain;
 uint32_t edited[3]{};
 if(plain)for(unsigned g=0;g<8;++g){
  const auto& bus=project_->routing.groups[g];
  const auto* target=group_fx_target_[g];
  if(__builtin_memcmp(target,bus.insert_fx,8*sizeof(float))){
   edited[0]|=15u<<(4*g);
   edited[1]|=15u<<(4*g);
  }
  if(__builtin_memcmp(target+8,bus.send,2*sizeof(float)))edited[2]|=3u<<(2*g);
  if(MixerSmoothing::changed(target[10],bus.parallel))edited[2]|=1u<<(16+g);
 }
 cache.plain=!morph;
 cache.valid=morph;
 // A strip sweep only changes rows with different endpoints. Include
 // newly overridden rows and rows returning to their snapshot value.
 auto update_row=[&](unsigned i){
  const uint16_t id=uint16_t(384+i);
  const unsigned group=i<64?group_fx_group(id):i<80?(i-64)/2:i-80;
  const unsigned field=i<64?group_fx_field(id):i<80?8+(i-64)%2:10;
  const auto& bus=project_->routing.groups[group];
  float value=morph?interpolate_parameter(id,a[i],b[i],position):
              i<64?bus.insert_fx[field]:i<80?bus.send[field-8]:bus.parallel;
  ControlOrigin origin{morph?uint8_t(FromMorph):uint8_t(0),0,0};
  if(candidates[i]){
   const unsigned t=unsigned(__builtin_ctz(candidates[i]));
   const auto& r=runtime_[t];
   const auto v=resolve_parameter(*project_,track(t),t,id,r.active_locks,unsigned(r.automation_cell),
     control_all_,control_all_id_,control_all_delta_,nullptr,r.automation_live,&gesture_overlay_,r.pattern);
   if(v.sources){value=v.value;origin={uint8_t(v.sources),r.last_step,uint8_t(t)};}
  }
  group_origin_[i]=origin;
  auto& target=group_fx_target_[group][field];
  if(field<8 && MixerSmoothing::changed(target,value))group_insert_smoothing_[group][field/4].wake();
  target=value;
 };
 for(unsigned word=0;word<3;++word){
  unsigned pending=cache.dynamic[word]|touched[word];
  if(plain)pending|=edited[word];
  else if(!reuse)pending=word==2?0x00ffffffu:0xffffffffu;
  else if(moved)pending|=cache.moving[word];
  cache.dynamic[word]=touched[word];
  for(;pending;pending&=pending-1)update_row(word*32+unsigned(__builtin_ctz(pending)));
 }
 chimera_load_dirty_=true;
 refresh_group_work_mask();
 refresh_performance_fx(candidates+88);
}
// An unrouted group can still generate audio, finish an insert tail, or
// advance gain/send/parallel smoothing before tracks join it. Recheck at
// every render entry and immediately after sample-timed locks or scene edits.
void Engine::refresh_group_work_mask(){
 uint8_t mask=0;
 for(unsigned g=0;g<8;++g){
  const auto& target=group_fx_target_[g];
  const auto& current=group_fx_current_[g];
  auto moving=[](float value,float destination){return MixerSmoothing::changed(value,MixerSmoothing::next(value,destination));};
  float parallel=MixerSmoothing::next(current[10],target[10]);
  if(target[10]==0 && parallel<.000001f)parallel=0;
  if(target[0]!=0 || target[4]!=0 || !group_inserts_[g][0].idle() || !group_inserts_[g][1].idle() ||
     moving(group_gain_[g],project_->routing.groups[g].gain) || moving(current[8],target[8]) ||
     moving(current[9],target[9]) || MixerSmoothing::changed(current[10],parallel))mask|=uint8_t(1u<<g);
 }
 group_work_mask_=mask;
}
// The shared performance bus uses the same layer priority as group effects.
// Resolve only IDs that have an active non-scene layer; the ordinary path is
// a pair of base/scene reads, not a full 16-track scan.
void Engine::refresh_performance_fx(const uint16_t* candidates){
 if(!playing_){performance_fx_auto_mode_=PerformanceFx::Off;return;}
 float values[2];bool morph=project_->morph_enabled || gesture_overlay_.morph_active;float position=gesture_overlay_.morph_active?gesture_overlay_.morph:project_->morph_position;
 for(unsigned i=0;i<2;++i){uint16_t id=uint16_t(472+i);
  // Descriptor lookup can return the sentinel; never use it as an array index.
  const unsigned index=morph?morph_index(id):kCommonMorphParameters;
  performance_fx_origin_[i]={uint8_t(morph && index<kCommonMorphParameters?unsigned(FromMorph):0u),0,0};
  float value=index<kCommonMorphParameters?interpolate_parameter(id,project_->morph_a[0].values[index],project_->morph_b[0].values[index],position):parameter_base(*project_,track(0),id);
  if(candidates[i]){
   const unsigned t=unsigned(__builtin_ctz(candidates[i]));
   const auto& r=runtime_[t];
   const auto v=resolve_parameter(*project_,track(t),t,id,r.active_locks,unsigned(r.automation_cell),
     control_all_,control_all_id_,control_all_delta_,nullptr,r.automation_live,&gesture_overlay_,r.pattern);
   if(v.sources){value=v.value;performance_fx_origin_[i]={uint8_t(v.sources),r.last_step,uint8_t(t)};}
  }
  values[i]=value;
 }
 performance_fx_auto_mode_=PerformanceFx(unsigned(values[0]));performance_fx_auto_amount_=values[1];
 if(performance_fx_manual_mode_==PerformanceFx::Off){performance_fx_applied_=performance_fx_auto_mode_;performance_fx_.set(performance_fx_auto_mode_,performance_fx_auto_amount_);}
}
void Engine::refresh_effects(){
 // Master morph snapshots are project-owned. Evaluate that common base
 // once, then visit only tracks with an additional source for this ID.
 uint16_t candidates[13]{};
 refresh_group_effects(candidates);
 // Materialize the read-only view once for all master rows. Passing a
 // mutable TrackView to each resolver would convert every field again.
 const ConstTrackView first(track(0));
 for(unsigned i=0;i<13;++i){
  const ParameterTarget id=uint16_t(64+i);
  const float base=parameter_base(*project_,first,id);
  ParameterValue best{base,0};
  apply_target_morph(best,*project_,first,0,id,&gesture_overlay_);
  unsigned priority=shared_effect_priority(best.sources);
  ControlOrigin origin{};
  if(priority){
   best.value=clamp_target(id,best.value);
   origin={uint8_t(best.sources),runtime_[0].last_step,0};
  }
  if(candidates[i]){
   const unsigned t=unsigned(__builtin_ctz(candidates[i]));
   const auto& r=runtime_[t];
   const auto v=resolve_target_value(*project_,track(t),t,id,base,r.active_locks,unsigned(r.automation_cell),
    control_all_,control_all_id_,control_all_delta_,r.automation_live,&gesture_overlay_,r.pattern);
   const unsigned rank=shared_effect_priority(v.sources);
   if(rank>priority){
    best=v;origin={uint8_t(v.sources),r.last_step,uint8_t(t)};
   }
  }
  if(i<12 && MixerSmoothing::changed(effects_target_[i],best.value))master_smoothing_.wake();
  effects_target_[i]=best.value;effects_origin_[i]=origin;
 }
}
ModRuntime Engine::mod_runtime(unsigned t) const {const auto& r=runtime_[t];ModRuntime m;m.lfo=0.5f+0.5f*sinf(r.lfo_phase*6.2831853f);m.pressure=r.pressure<0?0:r.pressure>1?1:r.pressure;m.envelope=voices_[t].env;for(uint32_t mask=poly_track_mask_[t];mask;mask&=mask-1){const auto& voice=poly_voices_[unsigned(__builtin_ctz(mask))].voice;if(voice.env>m.envelope)m.envelope=voice.env;}m.envelope=m.envelope<0?0:m.envelope>1?1:m.envelope;m.velocity=r.last_velocity;return m;}
bool Engine::refresh_expression(unsigned t){
 const auto mod=mod_runtime(t);
 return refresh_expression(t,track(t),&mod);
}
bool Engine::refresh_expression(unsigned t,const ConstTrackView& state,const ModRuntime* mod){
 auto& r=runtime_[t];
 ParameterValue bend{float(state.pitch_bend),0},pressure{float(state.pressure),0};
 if(mod){
  bend=resolve_target_value(*project_,state,t,260,bend.value,r.active_locks,unsigned(r.automation_cell),control_all_,control_all_id_,control_all_delta_,r.automation_live,&gesture_overlay_,r.pattern,nullptr,mod);
  pressure=resolve_target_value(*project_,state,t,261,pressure.value,r.active_locks,unsigned(r.automation_cell),control_all_,control_all_id_,control_all_delta_,r.automation_live,&gesture_overlay_,r.pattern,nullptr,mod);
 }
 int bend_raw=int(bend.value)+r.strip_pitch;unsigned raw=unsigned(bend_raw<0?0:bend_raw>16383?16383:bend_raw);r.pressure_target=pressure.value/127.0f;if(r.expression_bend!=raw){r.expression_bend=uint16_t(raw);float shift=(float(raw)-8192)/4096;auto tune=[&](Voice& v){v.pitch_bend=shift+v.layer_detune;v.frequency=440*powf(2,(float(v.note)+project_->tuning[v.note%12]/100+v.pitch_bend-69)/12);float hz=v.frequency<float(rate_)*0.45f?v.frequency:float(rate_)*0.45f;v.oscillator.pitch(hz,float(v.note)+project_->tuning[v.note%12]/100+v.pitch_bend);if(auto* dsp=plaits_dsp(t,v))dsp->set_note_float(float(v.note)+project_->tuning[v.note%12]/100+v.pitch_bend);};tune(voices_[t]);for(auto& p:poly_voices_)if(p.owner==t)tune(p.voice);}
 if(midi_capture_active_ && midi_capture_internal_ && capture_internal_track(t)){if(capture_bend_[t]!=raw){if(capture_bend_[t]==65535 && raw==8192)capture_bend_[t]=8192;else if(capture_internal(uint8_t(0xe0|t),uint8_t(raw&127),uint8_t(raw>>7)))capture_bend_[t]=uint16_t(raw);}capture_pressure(t,uint8_t(pressure.value));}
 if(state.instrument!=Instrument::ExternalMidi){r.expression_channel=255;return true;}
 if(r.expression_channel!=state.midi_channel){
  r.expression_channel=state.midi_channel;r.expression_sent_bend=65535;r.expression_sent_pressure=255;
 }
 const bool want_bend=r.strip_pitch_active || (state.expression_used&1) || bend.sources;
 const bool want_pressure=(state.expression_used&2) || pressure.sources;
 if((want_bend || r.expression_held_bend) && r.expression_sent_bend!=raw){
  if(!midi_room() || !midi(uint8_t(0xe0|state.midi_channel),uint8_t(raw&127),uint8_t(raw>>7)))return false;
  r.expression_sent_bend=uint16_t(raw);
 }
 if(r.expression_sent_bend==raw)r.expression_held_bend=want_bend;
 if((want_pressure || r.expression_held_pressure) && r.expression_sent_pressure!=unsigned(pressure.value)){
  if(!midi_room() || !midi(uint8_t(0xd0|state.midi_channel),uint8_t(pressure.value),0,2))return false;
  r.expression_sent_pressure=uint8_t(pressure.value);
 }
 if(r.expression_sent_pressure==unsigned(pressure.value))r.expression_held_pressure=want_pressure;
 return true;
}
float Engine::sampler_speed(unsigned t,Voice& voice,const ModRuntime& modulation){
 const auto& state=track(t);const auto& r=runtime_[t];
 // Epoch zero is the existing frozen-audio path, whose playback contract is
 // separate from an attached instrument. A retired instance keeps its last
 // resolved speed, including any lock/automation active before replacement.
 if(voice.sampler_source_epoch && (voice.sampler_source_epoch!=sampler_source_epoch_[t]))return voice.sample_speed;
 voice.sample_speed=resolve_target_value(*project_,state,t,engine_target(Instrument::Sampler,0),voice.sound_locked?voice.locked_sample_parameters[0]:state.sample_edit.speed,r.active_locks,unsigned(r.automation_cell),control_all_,control_all_id_,control_all_delta_,r.automation_live,&gesture_overlay_,r.pattern,nullptr,&modulation,voice.route_override()).value;
 return voice.sample_speed;
}
void Engine::refresh_kit_targets(unsigned t,Voice& v,const ConstTrackView& source,const ModRuntime& mod){
 const auto& r=runtime_[t];
 const KitControlSources controls{r.active_locks,unsigned(r.automation_cell),r.automation_live,
  gesture_overlay_,r.pattern,control_all_,control_all_id_,control_all_delta_,mod};
 v.kit_mix.wake();v.kit_fx_smoothing.wake();
 resolve_kit_targets(*project_,source,t,v.kit_pad,controls,v.kit_hit_locks,v.kit_insert_target,v.kit_mix_target);
}
void Engine::refresh_parameters(unsigned t,const StepState* step) {
 // Any direct edit invalidates the last grid resolution. Only a completed
 // refresh_parameters_step may mark the cached targets valid again.
 runtime_[t].step_fp_valid=false;
 const ConstTrackView state=track(t);auto& r=runtime_[t];ModRuntime mod=mod_runtime(t);if(step)for(unsigned i=0;i<kLocks;++i)r.active_locks[i]=step->locks[i];
 // A bounded dry overdub assumes an unchanged, full-length source at unity
 // pitch/speed. Check resolved layers on the audio owner, so a change that
 // occurs and is restored between task-side polls cannot be missed.
 if(!(audio_lane_mask_&(1u<<t)) && t==live_record_restart_track_ && __atomic_load_n(&live_record_state_,__ATOMIC_RELAXED)==2){
  const ParameterTarget ids[]={engine_target(Instrument::Sampler,0),engine_target(Instrument::Sampler,1),engine_target(Instrument::Sampler,2),260};const float expected[]={1,0,1,8192};
  for(unsigned i=0;i<4;++i)if(resolve_target_value(*project_,state,t,ids[i],parameter_base(*project_,state,ids[i]),r.active_locks,unsigned(r.automation_cell),control_all_,control_all_id_,control_all_delta_,r.automation_live,&gesture_overlay_,r.pattern,nullptr,&mod).value!=expected[i]){__atomic_store_n(&live_record_conflict_,1,__ATOMIC_RELEASE);break;}
 }
 // Scene launches refresh every strip on the same sample. With no dynamic
 // source the common controls already hold their validated effective values.
 // Sound-local routes address engine parameters and are resolved below.
 bool layered=scene_blend_.includes(t) || project_->morph_enabled || gesture_overlay_.morph_active || gesture_overlay_.count || control_all_;
 for(unsigned m=0;m<8 && !layered;++m)layered=project_->macros[m].active || gesture_overlay_.macro_active[m];
 for(const auto& lock:r.active_locks)layered|=lock.enabled;
 if(r.automation_live)for(const auto& lane:state.automation)layered|=lane.enabled;
 refresh_cc(t);
 if(!refresh_expression(t,state,layered?&mod:nullptr))expression_resend_mask_|=uint16_t(1u<<t);
 else expression_resend_mask_&=uint16_t(~(1u<<t));
 StripParameters strip(state);
 if(layered)resolve_strip_parameters(strip,strip_morph_[t],*project_,state,t,r.active_locks,
   unsigned(r.automation_cell),r.automation_live,gesture_overlay_,r.pattern,mod,control_all_,control_all_id_,control_all_delta_);
 if(audio_lane_mask_&(1u<<t)){strip.values[0]=project_->audio[t].gain;strip.values[1]=project_->audio[t].pan;}
 r.tempo_lfo.request(strip.values[StripParameters::index(11)],strip.values[StripParameters::index(12)]);
 const float reverb=strip.values[StripParameters::index(10)];
 if(__builtin_memcmp(r.target,strip.values,kTrackParameters*sizeof(float)) ||
    MixerSmoothing::changed(r.target[kReverbSmoother],reverb)){
  __builtin_memcpy(r.target,strip.values,kTrackParameters*sizeof(float));
  r.target[kReverbSmoother]=reverb;
  r.strip_smoothing.wake();
 }
 r.pressure_depth_target=strip.values[StripParameters::index(9)];
 auto& voice=voices_[t];if(state.instrument!=Instrument::DrumKit || voice.instrument!=unsigned(Instrument::Empty) || voice.env>0){if(!voice.sound_locked)for(unsigned i=0;i<5;++i)voice.base_parameters[i]=state.engine_parameters[i];
 for(unsigned i=0;i<5;++i){voice.targets[i]=(i<macro_controls(voice.instrument)?resolve_target_value(*project_,state,t,engine_target(Instrument(voice.instrument),i),voice.base_parameters[i],r.active_locks,unsigned(r.automation_cell),control_all_,control_all_id_,control_all_delta_,r.automation_live,&gesture_overlay_,r.pattern,nullptr,&mod,voice.route_override()).value:voice.base_parameters[i]);if(plaits_ && voice.instrument==unsigned(Instrument::PlaitsMacro))plaits_[t].set_parameter(i,voice.targets[i]);}}
 if(voice.instrument==unsigned(Instrument::Sampler) && voice.sampler.active()){float speed=sampler_speed(t,voice,mod);float pitch=powf(2,(float(voice.note)+project_->tuning[voice.note%12]/100+voice.pitch_bend-voice.sample_root)/12);voice.sampler.speed(float(voice.sample.rate)/rate_*pitch*speed);}
 for(uint32_t mask=poly_track_mask_[t];mask;mask&=mask-1){
  auto& v=poly_voices_[unsigned(__builtin_ctz(mask))].voice;
  if(v.kit_pad<16 && !v.sound_locked && v.sampler_source_epoch==sampler_source_epoch_[t])
   refresh_kit_targets(t,v,track_views_.at(v.source_pattern,t),mod);
  // Held CHIMERA notes live in the shared pool, including MONO/LEGATO.
  const bool follow_chimera=v.instrument==unsigned(Instrument::Chimera) && state.instrument==Instrument::Chimera;
  if(!v.sound_locked && (v.instrument==unsigned(Instrument::PlaitsMacro) || follow_chimera)){
   for(unsigned i=0;i<5;++i)v.base_parameters[i]=state.engine_parameters[i];
  }
  if(v.kit_pad>=16){for(unsigned i=0;i<5;++i)v.targets[i]=(i<macro_controls(v.instrument)?resolve_target_value(*project_,state,t,engine_target(Instrument(v.instrument),i),v.base_parameters[i],r.active_locks,unsigned(r.automation_cell),control_all_,control_all_id_,control_all_delta_,r.automation_live,&gesture_overlay_,r.pattern,nullptr,&mod,v.route_override()).value:v.base_parameters[i]);}
  if(auto* dsp=plaits_dsp(t,v)){for(unsigned i=0;i<5;++i)dsp->set_parameter(i,v.targets[i]);}
  if(v.kit_pad<16 && v.instrument==unsigned(Instrument::Sampler) && v.sampler.active()){float speed=!v.sound_locked && v.sampler_source_epoch==sampler_source_epoch_[t]?track(t).kit.pads[v.kit_pad].edit.speed:v.kit_speed_value,tuning=project_->tuning[v.note%12];if(v.pitch_bend!=v.kit_speed_bend || tuning!=v.kit_speed_tuning || speed!=v.kit_speed_value){float pitch=powf(2,(float(v.note)+tuning/100+v.pitch_bend-v.sample_root)/12);v.sampler.speed(float(v.sample.rate)/rate_*pitch*speed);v.kit_speed_bend=v.pitch_bend;v.kit_speed_tuning=tuning;v.kit_speed_value=speed;}}else if(v.kit_pad>=16 && v.instrument==unsigned(Instrument::Sampler) && v.sampler.active()){float speed=sampler_speed(t,v,mod);float pitch=powf(2,(float(v.note)+project_->tuning[v.note%12]/100+v.pitch_bend-v.sample_root)/12);v.sampler.speed(float(v.sample.rate)/rate_*pitch*speed);}}
 r.compressor_pending=true;
 for(unsigned i=0;i<7;++i)r.compressor_target[i]=strip.values[StripParameters::index(87)+i];
 // Compile the two-slot chain when a lock or a control changes. A dry
 // replacement still runs until the outgoing wet path reaches idle.
 r.insert_mask=0;
 // External TALK and vocoder carriers can produce audio without a note.
 // Resolve both slots at control rate, including locks and live bypass.
 r.external_carrier=false;
 for(unsigned slot=0;slot<2;++slot){
  auto* fx=r.insert_target+4*slot;
  const auto* controls=strip.values+StripParameters::index(94)+4*slot;
  if(__builtin_memcmp(fx,controls,4*sizeof(float))){
   __builtin_memcpy(fx,controls,4*sizeof(float));
   r.insert_smoothing[slot].wake();
  }
  const unsigned type=state.insert_disabled&(1u<<slot)?0:unsigned(fx[0]);
  r.insert_type[slot]=uint8_t(type);
  if(type || !track_inserts_[t][slot].idle())r.insert_mask|=uint8_t(1u<<slot);
  else __builtin_memcpy(r.insert_current+4*slot,fx,4*sizeof(float));
  if(fx[3]>0 &&
     (talk_external(type) || (type==kVocoderFx && fx_choice_index(fx[2],4))))r.external_carrier=true;
 }
 if(state.instrument==Instrument::DaisySynth){const auto& descriptor=*engine_descriptor(unsigned(Instrument::DaisySynth));float values[4],adsr[4];for(unsigned i=0;i<4;++i)values[i]=resolve_target_value(*project_,state,t,engine_target(Instrument::DaisySynth,i),engine_parameter_value(state,i),r.active_locks,unsigned(r.automation_cell),control_all_,control_all_id_,control_all_delta_,r.automation_live,&gesture_overlay_,r.pattern,nullptr,&mod).value;descriptor.bind(descriptor.parameters,values,4,{nullptr,nullptr,nullptr,adsr});if(!voices_[t].sound_locked)voices_[t].oscillator.daisy_adsr(adsr[0],adsr[1],adsr[2],adsr[3]);for(auto& p:poly_voices_)if(p.owner==t && !p.voice.sound_locked)p.voice.oscillator.daisy_adsr(adsr[0],adsr[1],adsr[2],adsr[3]);}
 chimera_load_dirty_=true;
}
}
