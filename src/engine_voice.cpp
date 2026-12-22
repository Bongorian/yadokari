#include "drum_gm.h"
#include "engine.h"
#include "live_arp.h"
#include "alloc_policy.h"
#include "hardware_profile.h"
#include "pcm_output.h"
#include "note_transform.h"
#include "voice_seed.h"
#include "instrument_math.h"
#include "kit_parameter_resolver.h"
#include <math.h>
namespace groove {
static float plaits_target(const ProjectState& project,const ConstTrackView& state,unsigned t,
                           const GestureOverlay& gesture,unsigned i,float base){
 const auto id=engine_target(Instrument::PlaitsMacro,i);
 ParameterValue result{base,0};
 apply_target_morph(result,project,state,t,id,&gesture);
 return clamp_target(id,result.value);
}

void Engine::prepare_attack(size_t frames){
 // One track per quantum, starting one full sweep before the grid.
 // A command can discard the whole sweep at constant cost. Missed work
 // (including the first beat) always falls through to live resolution.
 const unsigned t=attack_cursor_;
 attack_cursor_=(t+1)%kTracks;
 const unsigned bit=1u<<t;
 const auto& r=runtime_[t];
 if(!r.playing || r.follow_due || r.due<=sample_count_ ||
    r.due-sample_count_<frames || r.due-sample_count_>frames*(kTracks+1) ||
    (audio_lane_mask_&bit) || control_all_ || gesture_playing_ || gesture_overlay_.count ||
    gesture_overlay_.morph_active || scene_blend_.includes(t))return;
 prepared_attacks_&=~bit;
 const auto& base=track(t);
 const auto engine=base.instrument;
 const bool kit=engine==Instrument::DrumKit;
 const auto& step=base.steps[r.position];
 if(!kit && engine!=Instrument::PlaitsMacro && engine!=Instrument::Texture &&
    engine!=Instrument::Resonator)return;
 if(base.mutation.amount || base.mod_routes.count || base.frozen_asset<kSampleAssets ||
    (!kit && (!step.enabled || step.sound<kPresetSlots || step.slide())))return;
 for(const auto& lock:step.locks)if(lock.enabled)return;
 for(const auto& lane:base.automation)if(lane.enabled)return;
 for(unsigned i=0;i<8;++i){
  if(gesture_overlay_.macro_active[i])return;
  if(!project_->macros[i].active)continue;
  for(const auto& route:project_->macros[i].routes)
   if(route.enabled && (route.tracks&bit) &&
      (route.source!=ModSource::Macro || engine_target(route.parameter)))return;
 }
 auto& plan=attacks_[t];
 plan.due=r.due;
 plan.serial=r.step_serial+1;
 plan.pattern=r.pattern;
 plan.position=r.position;
 plan.instrument=engine;
 plan.chord.count=0;
 if(!kit && !base.arp_mode && !base.lanes_enabled && live_poly_capable(engine)){
  for(uint8_t n:step.chord)if(n<128){
   const int root=bounded(int(base.root_note)+int(step.note)+int(song_transpose_)-60,0,127);
   build_chord(plan.chord,t,root,step,accumulated_pitch(base.accumulator,r.cycle),
               base.accumulator.scale_degrees,engine);
   break;
  }
 }
 if(kit){
  auto& lanes=kit_plan_[t];
  if(lanes.pattern!=r.pattern || lanes.position!=r.position)return;
  // Macro and morph edits invalidate the revision too. Refresh only the
  // enabled mask here. Negative-offset notes may have already sounded.
  if(lanes.revision!=cc_generation_){
   uint16_t enabled=0;
   for(unsigned pad=0;pad<16;++pad)
    if(base.kit.steps[pad][r.position].enabled)enabled|=uint16_t(1u<<pad);
   lanes.enabled=enabled;
   lanes.revision=cc_generation_;
  }
  // Fetch the following column here too, while the adjacent step in
  // each pad lane is hot. The real advance validates the prediction.
  plan.next_position=base.direction==PlaybackDirection::Forward
    ? (r.position+1>=base.length?0:r.position+1)
    : (base.direction==PlaybackDirection::Reverse
       ? (r.position?r.position-1:base.length-1) : 255);
  plan.next_enabled=plan.next_early=0;
  if(plan.next_position<base.length){
   for(unsigned pad=0;pad<16;++pad){
    const auto& next=base.kit.steps[pad][plan.next_position];
    if(!next.enabled)continue;
    plan.next_enabled|=uint16_t(1u<<pad);
    if(next.microtiming<0)plan.next_early|=uint16_t(1u<<pad);
   }
  }
  plan.pad=255;
  plan.repeats=0;
  if(!lanes.enabled){prepared_attacks_|=bit;return;}
  // Prepare relative ratchet spacing and the absolute first deadline.
  // Selection, probability and negative offsets stay with the live grid.
  plan.period=step_period(t)>>32;
  if(!plan.period)plan.period=1;
  for(unsigned mask=lanes.enabled;mask;mask&=mask-1){
   const unsigned pad=unsigned(__builtin_ctz(mask));
   const auto& hit=base.kit.steps[pad][r.position];
   if(hit.microtiming<0 || !hit.ratchet)continue;
   auto& next=plan.hits[pad];
   next.step=uint8_t(r.position);
   next.velocity=hit.velocity;
   next.remaining=hit.ratchet;
   next.period=plan.period/hit.ratchet;
   if(!next.period)next.period=1;
   next.due=plan.due+uint64_t(hit.microtiming)*plan.period/96;
   plan.repeats|=uint16_t(1u<<pad);
  }
  if(!plan.repeats){prepared_attacks_|=bit;return;}
  plan.pad=uint8_t(__builtin_ctz(plan.repeats));
  const auto& hit=base.kit.steps[plan.pad][r.position];

  uint8_t locks[9];
  kit_hit_locks(&hit,locks);
  const ModRuntime mod{};
  const KitControlSources controls{step.locks,unsigned(r.automation_tick),true,gesture_overlay_,
                                   r.pattern,false,0,0,mod};
  resolve_kit_targets(*project_,base,t,plan.pad,controls,locks,plan.insert,plan.mix);
 }else if(engine==Instrument::PlaitsMacro){
  const ConstTrackView state(base);
  for(unsigned i=0;i<6;++i)
   plan.patch[i]=plaits_target(*project_,state,t,gesture_overlay_,i,
                               i==5?float(base.plaits_model):base.engine_parameters[i]);
 }else{
  const float* values=engine==Instrument::Texture?base.texture.values:base.resonator.values;
  plan.patch[12]=0; // Shared TEXTURE input is resolved at the DSP boundary.
  if(!resolve_unlayered_engine(*project_,base,t,engine,step.locks,true,&gesture_overlay_,
                              r.pattern,false,0,values,plan.patch))return;
 }
 prepared_attacks_|=bit;
}

Engine::Voice* Engine::trigger(unsigned t,unsigned velocity,int note,const StepState* step,const TrackView* source,int accumulator,bool degrees,bool live_poly,int slice_override,int kit_pad,const KitStepState* kit_step,int kit_layer,Voice* protected_voice,const LayerPart* layer_part,const float* layer_mix,bool chromatic,bool anticipatory) {
 va_candidates_dirty_=true;
 RenderEventScope audit(render_audit_,event_work_,RenderAudit::TriggerWork);
 if(t>=16 || (audio_lane_mask_&(1u<<t)))return nullptr;
 if((t==twin_prepare_track_ || (twin_isolated_ && t==freeze_track_)) && !twin_capture_triggering_)return nullptr;
 runtime_[t].last_velocity=velocity>127?1.0f:float(velocity)/127.0f;ModRuntime mod=mod_runtime(t);
 const int original_note=note;const unsigned original_velocity=velocity;
 // Borrow the bound track. Ordinary hits only need one read-only view.
 const auto& base=source?*source:track(t);
 const bool step_sound=step && step->sound<kPresetSlots;
 const ConstTrackView state=layer_part?ConstTrackView(base,layer_part->sound):
   step_sound?ConstTrackView(base,project_->sounds[step->sound]):ConstTrackView(base);
 int kit_input_note=note;if(state.instrument==Instrument::DrumKit && kit_pad<0){if(note>=int(state.root_note) && note<int(state.root_note)+16)kit_pad=note-state.root_note;else if(note>=36 && note<52)kit_pad=note-36;else kit_pad=0;}
 const auto* routes=layer_part?&kDormantSoundRoutes:&state.mod_routes;
 const KitPadState* kit=kit_pad>=0 && kit_pad<16 && state.instrument==Instrument::DrumKit?&state.kit.pads[kit_pad]:nullptr;
 unsigned watch_lane=255;if(kit && kit_step && kit_layer<0 && __atomic_load_n(&kit_watch_active_,__ATOMIC_ACQUIRE)){for(unsigned i=0;i<2;++i){uint32_t spec=__atomic_load_n(&kit_watch_spec_[i],__ATOMIC_RELAXED);if((spec&15)==t && ((spec>>4)&15)==runtime_[t].pattern && ((spec>>8)&15)==unsigned(kit_pad) && kit_step==&state.kit.steps[kit_pad][(spec>>12)&255]){__atomic_add_fetch(&kit_watch_notes_[i],1,__ATOMIC_RELEASE);if(((spec>>20)&127)==original_velocity){watch_lane=i;__atomic_add_fetch(&kit_watch_velocity_[i],1,__ATOMIC_RELEASE);}}}}
 unsigned kit_slot=255;if(kit){if(kit->muted || (state.kit.solo_mask && !(state.kit.solo_mask & (1u<<kit_pad))))return nullptr;if(kit_layer<0)kit_midi_on(t,unsigned(kit_pad),velocity,kit_step,state);unsigned layer=kit_layer>=0?unsigned(kit_layer):kit->layer_mode==1 && velocity>=kit->velocity_split?1:kit->layer_mode==2?kit_round_robin_[t][kit_pad]++%2:0;kit_slot=kit->sample[layer];if(kit_slot==255 && kit_layer<0)kit_slot=kit->sample[0];if(kit_slot==255 && kit_layer<0 && kit->layer_mode==3)kit_slot=kit->sample[1];if(kit_layer<0 && kit_step && kit_step->sample_lock<kSampleAssets)kit_slot=kit_step->sample_lock;if(kit_slot>=kSampleAssets)return nullptr;}
 Instrument actual=kit?Instrument::Sampler:step && step->sound<kPresetSlots?project_->sounds[step->sound].instrument:state.instrument;bool suppressed_external=actual==Instrument::ExternalMidi && (audio_muted(t) || (audio_has_solo() && !audio_solo_track(t)));bool poly=actual!=Instrument::Texture && actual!=Instrument::Resonator && (live_poly || kit) && !suppressed_external && (live_poly_capable(actual) || layer_part || actual==Instrument::ExternalMidi);Voice* chosen=&voices_[t];
 if(actual==Instrument::Layer){
  uint8_t selected=0;LayerGate gate=LayerGate::None;const unsigned layer_key=unsigned(note<0?state.root_note:note),layer_velocity=velocity>127?127:velocity;uint32_t victims=0;
  unsigned groups=0;
  LayerReason reason;
  for(;;){
   reason=layer_admission(t,state.layer,layer_key,layer_velocity,selected,gate,victims);
   if(gate==LayerGate::None || gate==LayerGate::Shared || audition_triggering_)break;
   const uint32_t group=oldest_layer_tail(t,gate==LayerGate::TrackCost,victims);
   if(!group)break;
   victims|=group;++groups;
  }
  layer_failure_[t]=uint8_t(reason);
  if(reason!=LayerReason::Ready)return nullptr;
  if(victims)steal_layer_tails(victims,groups);
  Voice* first=nullptr;Voice* last=nullptr;StepState child_step;if(step){child_step=*step;child_step.sound=kNoPreset;}
  layer_launching_=true;
  for(unsigned i=0;i<state.layer.count;++i){if(!(selected&(1u<<i)))continue;float mix[3];const auto& part=state.layer.parts[i];const float bases[]={part.level,part.pan,part.detune};auto& rt=runtime_[t];for(unsigned j=0;j<3;++j)mix[j]=resolve_target_value(*project_,state,t,engine_target(Instrument::Layer,i*3+j),bases[j],step?step->locks:rt.active_locks,unsigned(rt.automation_cell),control_all_,control_all_id_,control_all_delta_,rt.automation_live,&gesture_overlay_,rt.pattern,nullptr,&mod,routes).value;auto* child=trigger(t,velocity,note,step?&child_step:nullptr,source,accumulator,degrees,true,-1,-1,nullptr,-1,nullptr,&state.layer.parts[i],mix,chromatic);if(!child){while(first){auto* next=first->layer_peer;for(auto& p:poly_voices_)if(&p.voice==first){release_poly(p,true);break;}first=next;}layer_launching_=false;layer_failure_[t]=uint8_t(LayerReason::Voices);return nullptr;}child->sound_locked=true;if(last)last->layer_peer=child;else first=child;last=child;}
  layer_launching_=false;return first;
 }
 if(step && !live_poly && !kit && !layer_part && step->slide() && slide_voice(t,velocity,note,*step,state,accumulator,degrees))return &voices_[t];
 if(actual==Instrument::Granular || actual==Instrument::Chimera)poly=true;
 if(actual==Instrument::Empty || actual==Instrument::Unknown)return nullptr;
 if(actual==Instrument::Chimera && !chimera_slots_)return nullptr;
 if(actual==Instrument::SoundFont && !soundfont_resident(samples_[state.sample_slot].soundfont)){layer_failure_[t]=uint8_t(LayerReason::Assets);return nullptr;}
 if(actual==Instrument::Granular && (!granular_ || !samples_[state.sample_slot].frames)){layer_failure_[t]=uint8_t(LayerReason::Assets);return nullptr;}
 if(actual==Instrument::Texture && !textures_)return nullptr;
 if(actual==Instrument::Resonator && (!resonators_ || (audition_triggering_ && !resonators_[t].can_trigger())))return nullptr;
 const auto& rt=runtime_[t];
 const auto& plan=attacks_[t];
 const bool prepared=(prepared_attacks_&(1u<<t)) && (kit ? plan.due<=sample_count_ : plan.due==sample_count_) &&
    !gesture_playing_ && !gesture_overlay_.count && !gesture_overlay_.morph_active &&
    plan.serial==rt.step_serial && plan.pattern==rt.pattern && plan.position==rt.last_step &&
    !layer_part && !step_sound && !anticipatory && !scene_blend_.includes(t) &&
    (kit ? plan.instrument==Instrument::DrumKit && plan.pad<16 && kit_pad==plan.pad &&
           kit_step==&state.kit.steps[plan.pad][plan.position] && source==&track(t)
         : plan.instrument==actual && step==&rt.effective_step && !source);
 if(actual==Instrument::Texture || actual==Instrument::Resonator){
  float values[15]{};
  if(!prepared)resolve_voice_bank(t,actual,actual==Instrument::Texture?state.texture.values:
                                 state.resonator.values,values,routes);
  if(!admit_native(t,actual,prepared?plan.patch:values))return nullptr;
 }
 if(actual==Instrument::ExternalMidi){
  if(panic_channels_)return nullptr;
  if(audition_triggering_){
   // The consumer can only free space. Reserve the largest controller
   // refresh (128 CC, program, four six-message NRPNs), all retiring
   // gates and the normal Note Off reserve before changing the receiver.
   const unsigned capacity=64+128+1+4*6+1+unsigned(__builtin_popcount(poly_track_mask_[t]));
   if(suppressed_external || midi_events_.free_space()<capacity)return nullptr;
  }
 }
 unsigned resolved_model=step && step->sound<kPresetSlots?project_->sounds[step->sound].model:state.plaits_model;
 // A strip macro (e.g. cutoff on all tracks) need not walk the whole
 // modulation matrix again for every engine-local field. Resolve the
 // six Plaits controls together when only the scene endpoints drive them.
 const auto simple_patch=[&](){
  if(actual!=Instrument::PlaitsMacro || layer_part || step_sound || state.mod_routes.count ||
     scene_blend_.includes(t) || gesture_overlay_.count || control_all_)return false;
  if(rt.automation_live)for(const auto& lane:state.automation)if(lane.enabled)return false;
  for(const auto& lock:rt.active_locks)if(lock.enabled)return false;
  if(step)for(const auto& lock:step->locks)if(lock.enabled)return false;
  for(unsigned m=0;m<8;++m)if(project_->macros[m].active || gesture_overlay_.macro_active[m]){
   for(const auto& route:project_->macros[m].routes)
    if(route.enabled && (route.tracks&(1u<<t)) && engine_target(route.parameter))return false;
  }
  return true;
 };
 const bool simple_plaits=(prepared && actual==Instrument::PlaitsMacro) || simple_patch();
 auto patch_value=[&](unsigned i,float base_value){
  return prepared?plan.patch[i]:plaits_target(*project_,state,t,gesture_overlay_,i,base_value);
 };
 if(simple_plaits)resolved_model=unsigned(patch_value(5,float(resolved_model)));
 else if(!layer_part && actual==state.instrument){
  const int local=engine_model_parameter(state.instrument);
  if(local>=0)resolved_model=unsigned(resolve_target_value(*project_,state,t,engine_target(actual,unsigned(local)),
    float(resolved_model),step?step->locks:rt.active_locks,unsigned(rt.automation_cell),control_all_,control_all_id_,
    control_all_delta_,rt.automation_live,&gesture_overlay_,rt.pattern,nullptr,&mod,routes).value);
 }
 float wt_values[kWavetableParameterCount];WavetableLoad wt{};
 if(actual==Instrument::Wavetable){
  if(state.wavetable.values[WavetableTable]!=0 && !wavetable_bank(unsigned(state.wavetable.values[WavetableTable]))){layer_failure_[t]=uint8_t(LayerReason::Assets);return nullptr;}
  resolve_voice_bank(t,actual,state.wavetable.values,wt_values,routes);wt=wavetable_load(wt_values);
  if(!layer_launching_ && wavetable_gate(t,wt,0,poly?nullptr:&voices_[t])!=LayerGate::None){
   ++poly_steals_.refused;__atomic_add_fetch(&probe_steals_refused_,1,__ATOMIC_RELAXED);return nullptr;
  }
 }
 PolyVoice* reused=nullptr;
 const ChimeraPhrase* score=nullptr;
 bool keep_score=false;
 unsigned units=1,tract_limit=0;
 if(actual==Instrument::Chimera){
  units=chimera_unison(state.chimera);
  tract_limit=chimera_tract_limit();
  // A reused mono/legato or anticipated singing note must also pass the
  // current insert budget before updating its score or held-key stack.
  resolved_model=announcing_?unsigned(state.chimera.values[ChimeraBody-kChimeraMacroCount]):chimera_model(state.chimera);
  if(units>tract_limit || !chimera_models_supported(1u<<resolved_model)){
   ++poly_steals_.refused;__atomic_add_fetch(&probe_steals_refused_,1,__ATOMIC_RELAXED);return nullptr;
  }
  const unsigned program=announcing_?unsigned(ChimeraSpeak):unsigned(state.chimera.values[ChimeraProgram-kChimeraMacroCount]);
  const unsigned mode=chimera_voice_mode(state.chimera);
  const auto& runtime=runtime_[t];
  const int raw=note>=0?note:state.root_note;
  int pitch=chromatic || (step && step->chromatic)?bounded(raw+int(state.transpose),0,127):transform_note(raw,state);
  pitch=degrees?scale_move(pitch,accumulator,state):bounded(pitch+accumulator,0,127);
  if(step && program==ChimeraSing)score=chimera_speech_.phrase(t,128+runtime.pattern*kSteps+
                  (anticipatory?runtime.position:runtime.last_step),state.chimera_phrase);
  if(!score && (program==ChimeraSing || program==ChimeraSpeak))score=chimera_speech_.phrase(t,unsigned(pitch),state.chimera_phrase);
  if(announcing_)score=announcing_;
  if(!layer_part && !announcing_ && !audition_triggering_)for(auto& slot:poly_voices_){
   auto& old=slot.voice;
   if(slot.owner!=t || slot.sequenced!=bool(step) || old.scene_speech || old.composite || (!step && old.released))continue;
   auto* dsp=chimera_dsp(old);if(!dsp || !dsp->active() || old.model!=resolved_model || old.tract_count!=units)continue;
   if(program==ChimeraSing && dsp->continuing(score,unsigned(pitch))){
    if(anticipatory)return &old;
    reused=&slot;keep_score=true;break;
   }
   if(step && old.score_before_step && old.score_step==runtime.step_serial && old.note==pitch && old.voice_score==score){
    reused=&slot;keep_score=true;break;
   }
   if(mode!=ChimeraPoly){
    reused=&slot;
    if(!step)dsp->remember(old.received_channel,old.input_note,old.note,old.frequency,old.a);
    keep_score=mode==ChimeraLegato && old.chimera_base.values[ChimeraProgram-kChimeraMacroCount]==program;
    break;
   }
  }
 }
 SharedVoicePlan shared_victims;
 uint8_t shared_slot=255;
 if(reused)shared_slot=reused->voice.shared_slot;
 else if(engine_voice_resource(unsigned(actual))!=VoiceResource::None){
  if(actual==Instrument::PlaitsMacro && (!plaits_ || !poly_plaits_))return nullptr;
  if(poly || poly_track_mask_[t])
   shared_slot=plan_shared(t,actual,resolved_model,poly,protected_voice,shared_victims,units,tract_limit);
  if(poly && shared_slot==255){
   if(actual==Instrument::Chimera){++poly_steals_.refused;__atomic_add_fetch(&probe_steals_refused_,1,__ATOMIC_RELAXED);}
   return nullptr;
  }
 }
 // A planned victim is an internal voice and supplies a free pool slot.
 if(audition_triggering_ && actual==Instrument::Granular && shared_victims.count)return nullptr;
 if(poly)release_shared(shared_victims);
 if(reused){chosen=&reused->voice;reused->age=sample_count_;capture_voice_off(*chosen);}
 else if(poly){
  const uint32_t available=kAllPolySlots&~poly_active_;
  PolyVoice* slot=available?&poly_voices_[__builtin_ctz(available)]:nullptr;
  if(!slot && !audition_triggering_ && !layer_launching_){
   // Keep protected parts together. Prefer released tails, then age.
   for(auto& p:poly_voices_){
    if(p.pending || p.voice.composite || &p.voice==protected_voice ||
       (twin_capture_triggering_ && p.owner!=t))continue;
    if(!slot || (p.voice.released && !slot->voice.released) ||
       (p.voice.released==slot->voice.released && p.age<slot->age))slot=&p;
   }
  }
  const bool occupied=slot && slot->owner<kTracks;
  const bool released=occupied && slot->voice.released;
  if(occupied)fade_stolen_voice(*slot);
  if(!slot || (occupied && !release_poly(*slot,true))){
   ++poly_steals_.refused;__atomic_add_fetch(&probe_steals_refused_,1,__ATOMIC_RELAXED);
   return nullptr;
  }
  ++poly_steals_.triggered;__atomic_add_fetch(&probe_steals_triggered_,1,__ATOMIC_RELAXED);
  if(occupied){
   if(released){++poly_steals_.released;__atomic_add_fetch(&probe_steals_released_,1,__ATOMIC_RELAXED);}
   else{++poly_steals_.held;__atomic_add_fetch(&probe_steals_held_,1,__ATOMIC_RELAXED);}
  }
  slot->voice.sampler.stop();slot->voice.oscillator.release_daisy();
  set_poly_owner(*slot,t);slot->age=sample_count_;
  slot->sequenced=step!=nullptr || kit_step!=nullptr;slot->pending=false;
  chosen=&slot->voice;chosen->pitch_bend=voices_[t].pitch_bend;
 }else if(!note_off_main(t))return nullptr;
 if(!poly)release_shared(shared_victims);

 // Initialize before the new voice receives its parameters, even for a chord
 // queued in the same render call as a project switch.
 if(actual==Instrument::PlaitsMacro && poly && shared_slot<kSharedVoiceCapacity)
  prepare_poly_plaits(shared_slot);
 auto& v=*chosen;v.last_l=v.last_r=0;++v.voice_epoch;++v.voice_instance;v.kit_watch_lane=uint8_t(watch_lane);v.layer_peer=nullptr;v.composite=layer_part!=nullptr;v.layer_cost=layer_part?uint8_t(layer_part_cost(*layer_part)):0;v.layer_gain=layer_mix?layer_mix[0]:1;v.layer_pan=layer_mix?layer_mix[1]:0;v.layer_detune=layer_mix?layer_mix[2]/100:0;v.pitch_bend+=v.layer_detune;v.shared_slot=shared_slot;v.tract_count=uint8_t(units);v.scene_speech=announcing_!=nullptr;if(!reused)for(unsigned n=0;n<units;++n)v.tract_slots[n]=shared_victims.slots[n];if(layer_part){v.leaf->fx=layer_part->fx;for(auto& insert:v.leaf->inserts)insert.reset();}
 if(velocity>127) velocity=127;
 v.oscillator.select(actual,rate_,va_triggers_);
 v.instrument=uint8_t(actual);v.kit_pad=kit?uint8_t(kit_pad):255;
 if(kit){
  v.kit_insert.reset();
  kit_hit_locks(kit_step,v.kit_hit_locks);
  if(prepared){
   __builtin_memcpy(v.kit_insert_target,plan.insert,sizeof plan.insert);
   __builtin_memcpy(v.kit_mix_target,plan.mix,sizeof plan.mix);
   v.kit_fx_smoothing.wake();
  }else refresh_kit_targets(t,v,state,mod);
  for(unsigned i=0;i<3;++i)v.kit_insert_current[i]=v.kit_insert_target[i+1];
  v.kit_mix.reset(v.kit_mix_target[2],v.kit_mix_target[0],v.kit_mix_target[1],v.kit_mix_target[3],v.kit_mix_target[4]);
 }
 unsigned model=state.plaits_model; float params[5]; for(unsigned i=0;i<5;++i) params[i]=state.engine_parameters[i];
 if(!kit && step && step->sound<kPresetSlots) { const auto& sound=project_->sounds[step->sound]; v.instrument=uint8_t(sound.instrument); model=sound.model; for(unsigned i=0;i<5;++i) params[i]=sound.parameters[i]; }
 v.sampler_source_epoch=sampler_source_epoch_[t];
 model=resolved_model;v.model=uint8_t(model);
 if(&base==&track(t))v.source_pattern=runtime_[t].pattern;
 else for(unsigned p=0;p<kPatterns;++p)if(&track_views_.at(p,t).steps==&state.steps){v.source_pattern=uint8_t(p);break;}
 // ConstTrackView already resolves step presets and Layer leaves. Construct
 // only this instrument's captured state. Bundle checkpoints own DSP, not
 // these parameter references, and are invalidated by voice_instance above.
 v.soundfont.stop();
 switch(actual){
 case Instrument::WaveSequence:
 case Instrument::TapeMicrosound:
 case Instrument::WestCoast:
 case Instrument::SpectralFreeze:
  new (&v.creative_state) CreativeState(state.creative);
  if(layer_part)v.leaf->creative.trigger_leaf(v.creative_state,v.instrument);
  else creative_[t].trigger(v.creative_state,v.instrument);
  break;
 case Instrument::Texture:
  v.texture_state=state.texture;v.texture_state.values[12]=base.texture.values[12];break;
 case Instrument::Resonator: new (&v.resonator_state) ResonatorState(state.resonator);break;
 case Instrument::SoundFont: new (&v.soundfont_base) SoundFontState(state.soundfont);break;
 case Instrument::Additive: new (&v.additive_base) AdditiveState(state.additive);break;
 case Instrument::PhaseDist: new (&v.phase_dist_base) PhaseDistState(state.phase_dist);break;
 case Instrument::Formant: new (&v.formant_base) FormantState(state.formant);break;
 case Instrument::Granular: new (&v.granular_base) GranularState(state.granular);break;
 case Instrument::Chimera: new (&v.chimera_base) ChimeraState(state.chimera);break;
 case Instrument::Fm6: new (&v.fm6_base) Fm6State(state.fm6);break;
 case Instrument::VirtualAnalog: new (&v.va_base) VirtualAnalogState(state.virtual_analog);break;
 case Instrument::Wavetable: new (&v.wavetable_base) WavetableState(state.wavetable);break;
 default:break;
 }
 v.sound_locked=layer_part || step_sound;if(v.sound_locked)v.locked_routes=*routes;if(!kit)for(unsigned i=0;i<5;++i)v.base_parameters[i]=params[i];
 if(note<0) note=kit?project_->assets[kit_slot].metadata.root:state.root_note;
 if(kit_step)note+=kit_step->pitch_lock;
 if(note<0) note=0;
 // Resolve the complete sampler source once. A step sound supplies playback
 // flags and slice selection as well as SampleEdit; track flags must not leak
 // into a different sound selected by the phrase.
 const SoundState* sampler_sound=!kit && step && step->sound<kPresetSlots?&project_->sounds[step->sound]:nullptr;
 const bool source_loop=sampler_sound?sampler_sound->sample_loop:state.sample_loop;
 const bool source_reverse=sampler_sound?sampler_sound->sample_reverse:state.sample_reverse;
 const unsigned source_slice=sampler_sound?sampler_sound->sample_slice:state.sample_slice;
 const unsigned source_slices=sampler_sound?sampler_sound->sample_slices:state.sample_slices;
 v.looping=source_loop;v.received_channel=65535;v.input_note=uint8_t(kit && kit_input_note>=0?kit_input_note:note);note=twin_isolated_ && t==freeze_track_?bounded(note,0,127):(chromatic || (step && step->chromatic))?bounded(note+int(state.transpose),0,127):state.instrument==Instrument::SoundFont && state.soundfont.values[0]==128?bounded(note,0,127):transform_note(note,state);
 note=degrees?scale_move(note,accumulator,state):bounded(note+accumulator,0,127);
 const bool twin_capture=twin_isolated_ && t==freeze_track_;
 if(!twin_capture){velocity=unsigned(float(velocity)*state.velocity_scale);}
 if(velocity>127)velocity=127;
 if(twin_capture){v.pitch_bend=v.layer_detune;}
 const float tuning=twin_capture?0:project_->tuning[note%12]/100;
 v.note=uint8_t(note);v.channel=state.midi_channel;
 if(!kit){v.frequency=440.0f*powf(2.0f,(float(note)+tuning+v.pitch_bend-69.0f)/12.0f);
  float hz=v.frequency<float(rate_)*0.45f?v.frequency:float(rate_)*0.45f;v.oscillator.pitch(hz,float(v.note)+tuning+v.pitch_bend);
  const auto* descriptor=engine_descriptor(v.instrument);
  const unsigned declared=descriptor?descriptor->instrument.macro_controls:0;
  const auto& rt=runtime_[t];
  for(unsigned i=0;i<5;++i){
   v.parameters[i]=v.base_parameters[i];
   if(simple_plaits)v.parameters[i]=patch_value(i,v.base_parameters[i]);
   else if(i<declared)
    v.parameters[i]=resolve_target_value(*project_,state,t,engine_target(Instrument(v.instrument),i),
      v.base_parameters[i],rt.active_locks,unsigned(rt.automation_cell),control_all_,control_all_id_,
      control_all_delta_,rt.automation_live,&gesture_overlay_,rt.pattern,nullptr,&mod,routes).value;
  }
  if(declared)descriptor->bind(descriptor->parameters,v.parameters,declared,{v.targets});
  for(unsigned i=declared;i<5;++i)v.targets[i]=v.parameters[i];
  v.oscillator.reset_saw();
 }
 // Seeded instruments draw exactly one event seed per note-on, computed
 // lazily so unseeded instruments never consume an ordinal.
 uint32_t event_seed=0;bool event_seed_ready=false;
 auto event_seed_for=[&](){if(!event_seed_ready){event_seed=next_event_seed(t,unsigned(v.note));event_seed_ready=true;}return event_seed;};
 if(actual==Instrument::SoundFont){auto sf=v.soundfont_base;resolve_voice_bank(t,actual,v.soundfont_base.values,sf.values,routes);if(!v.soundfont.trigger(samples_[state.sample_slot].soundfont,v.frequency,velocity,sf,!(incoming_midi_ || (step && step->native_drum)),v.note)){v.env=0;layer_failure_[t]=uint8_t(LayerReason::Assets);if(poly)for(auto& p:poly_voices_)if(&p.voice==&v)set_poly_owner(p,255);return nullptr;}layer_failure_[t]=0;}
 if(actual==Instrument::Additive){float values[25];resolve_voice_bank(t,actual,v.additive_base.values,values,routes);v.additive.trigger(float(velocity)/127,values);}
 if(actual==Instrument::PhaseDist){float values[9];resolve_voice_bank(t,actual,v.phase_dist_base.values,values,routes);v.phase_dist.trigger(float(velocity)/127,values);}
 if(actual==Instrument::Granular){float values[kGranularParameterCount];resolve_voice_bank(t,actual,v.granular_base.values,values,routes);if(v.shared_slot>=kSharedVoiceCapacity || !granular_[v.shared_slot].trigger(samples_[state.sample_slot],project_->assets[state.sample_slot].metadata.root,float(velocity)/127,values,event_seed_for())){v.env=0;for(auto& p:poly_voices_)if(&p.voice==&v)set_poly_owner(p,255);return nullptr;}}
 if(actual==Instrument::Formant){float values[9];resolve_voice_bank(t,actual,v.formant_base.values,values,routes);v.formant.trigger(float(velocity)/127,values);}
 if(actual==Instrument::Fm6){auto state=v.fm6_base;resolve_voice_bank(t,actual,v.fm6_base.values,state.values,routes);v.oscillator.fm6.trigger(v.frequency,velocity,state);}
 if(actual==Instrument::VirtualAnalog){auto clock=dsp_profile_.control_clock();unsigned start=clock?clock():0;float values[kVirtualAnalogParameterCount];resolve_voice_bank(t,actual,v.va_base.values,values,routes);v.oscillator.dual.trigger(float(velocity)/127,values,event_seed_for());if(clock)dsp_profile_.va_trigger(clock()-start);}
 if(actual==Instrument::Wavetable){
  v.wt_reserved=wt;
  if(layer_part)v.layer_cost=uint8_t(v.layer_cost-wavetable_load(state.wavetable.values).cost()+wt.cost());
  v.wavetable.trigger(v.frequency,float(velocity)/127,wt_values,wavetable_bank(unsigned(state.wavetable.values[WavetableTable])));
  v.wt_unison.reset();v.wt_unison.parameters(v.wavetable,wt_values,wt.oscillators);
 }
 if(actual==Instrument::Texture){suspended_textures_&=uint16_t(~(1u<<t));textures_[t].reseed(event_seed_for());textures_[t].trigger();}
 if(actual==Instrument::Resonator){resonators_[t].reseed(event_seed_for());if(!resonators_[t].trigger(float(v.note)+tuning)){for(auto& p:poly_voices_)if(&p.voice==&v)set_poly_owner(p,255);return nullptr;}}
 v.step_pitch.reset();v.tie_pending=false;v.step_accent=step && step->accent();v.step_sound=step?step->sound:kNoPreset;v.step_mono=step && !poly && !kit && !layer_part && !state.arp_mode && step_monophonic(*step);
 v.a=float(velocity)/127.0f;v.released=false;v.env=velocity?1:0;
 if(v.instrument==unsigned(Instrument::Acid))v.acid_filter_env=v.env;
 if(actual==Instrument::Chimera){

  v.voice_score=score;v.score_before_step=anticipatory;
  v.score_step=runtime_[t].step_serial+unsigned(anticipatory);
  for(unsigned n=0;n<units;++n){auto& dsp=chimeras_[v.tract_slots[n]];if(!reused)dsp.stop();dsp.trigger(v.note,keep_score);}
 }
 if(auto* dsp=plaits_dsp(t,v)){if(&v!=&voices_[t])dsp->seed(event_seed_for());dsp->set_model(model);dsp->set_note_float(float(v.note)+tuning+v.pitch_bend);for(unsigned i=0;i<5;++i)dsp->set_parameter(i,v.parameters[i]);dsp->trigger(uint8_t(velocity),live_poly || step!=nullptr);}
 if(actual==Instrument::DaisySynth){float adsr[4];for(unsigned i=0;i<4;++i)adsr[i]=resolve_target_value(*project_,state,t,engine_target(Instrument::DaisySynth,i),engine_parameter_value(state,i),runtime_[t].active_locks,unsigned(runtime_[t].automation_cell),control_all_,control_all_id_,control_all_delta_,runtime_[t].automation_live,&gesture_overlay_,runtime_[t].pattern,nullptr,&mod,routes).value;v.oscillator.daisy_adsr(adsr[0],adsr[1],adsr[2],adsr[3]);v.oscillator.daisy.trigger(uint8_t(velocity));}
 if(v.instrument==unsigned(Instrument::FM))v.oscillator.fm2.Reset();
 if(v.instrument==unsigned(Instrument::DaisyAnalogDrums) || v.instrument==unsigned(Instrument::DaisySyntheticDrums))public_drums_[t].trigger(v.instrument-unsigned(Instrument::DaisyAnalogDrums),v.parameters,float(velocity)/127.0f,v.frequency,event_seed_for());
 unsigned base_sample_slot=kit?kit_slot:(step && step->sound<kPresetSlots)?project_->sounds[step->sound].sample_slot:state.sample_slot;v.sample_slot=uint8_t(base_sample_slot);if(v.instrument==unsigned(Instrument::Sampler) && step && !kit)for(const auto& lock:step->locks)if(lock.enabled && lock.id==300 && valid_step_sample_lock(lock.id,lock.value))v.sample_slot=uint8_t(lock.value);v.sample=samples_[v.sample_slot];v.sample_root=project_->assets[v.sample_slot].metadata.root;
 if(v.instrument==unsigned(Instrument::Sampler)){
  const auto& base_edit=kit?kit->edit:sampler_sound?sampler_sound->sample_edit:state.sample_edit;
  unsigned slice=slice_override>=0?unsigned(slice_override):source_slice;
  bool reverse=kit?kit->reverse:source_reverse;
  if(kit_step && kit_step->reverse_lock<2)reverse=kit_step->reverse_lock!=0;
  // Most pad strikes need no editable slice/zone table. The direct
  // reference is consumed synchronously by start_edit, never retained.
  const bool direct=kit && !step && !base_edit.zone_count && !base_edit.slice_count &&
     (!kit_step || kit_step->start_lock==255) && base_edit.end>base_edit.start && base_edit.end<=1;
  union LocalEdit { SampleEdit value; LocalEdit(){} } local;
  if(!direct){
   auto& edit=*new (&local.value) SampleEdit(base_edit);
   if(!kit){const auto& descriptor=*engine_descriptor(unsigned(Instrument::Sampler));float values[7];for(unsigned i=0;i<descriptor.parameters.count;++i)values[i]=resolve_target_value(*project_,state,t,engine_target(Instrument::Sampler,i),edit.*sample_parameter_member(descriptor.parameters.declarations[i].offset),runtime_[t].active_locks,unsigned(runtime_[t].automation_cell),control_all_,control_all_id_,control_all_delta_,runtime_[t].automation_live,&gesture_overlay_,runtime_[t].pattern,nullptr,&mod,routes).value;descriptor.bind(descriptor.parameters,values,7,{nullptr,nullptr,&edit});}
  if(edit.end<=edit.start)edit.end=edit.start+0.00001f;
  if(edit.end>1){edit.end=1;edit.start=0.9999f;}
  bool locked_slice=false;if(step)for(const auto& lock:step->locks)if(lock.enabled && valid_step_sample_lock(lock.id,lock.value)){if(lock.id==301){slice=unsigned(lock.value);locked_slice=true;}else if(lock.id==302)reverse=lock.value>0;}if(edit.zone_count){if(v.sample_slot!=base_sample_slot){edit.zone_count=0;edit.slice_count=0;}else{if(slice_override<0 && !locked_slice)slice=select_sample_zone(edit,unsigned(note),velocity,sample_zone_round_robin_[t]++);slice%=edit.zone_count;v.sample_root=edit.zones[slice].root;}}if(edit.slice_count){slice%=edit.slice_count;float length=edit.end-edit.start,origin=edit.start;edit.start=origin+length*edit.markers[slice];edit.end=origin+length*edit.markers[slice+1];}else if(!kit && source_slices>1){slice%=source_slices;float length=edit.end-edit.start;float origin=edit.start;edit.start=origin+length*slice/source_slices;edit.end=origin+length*(slice+1)/source_slices;}
  if(kit_step && kit_step->start_lock<255){float length=edit.end-edit.start;edit.start+=length*float(kit_step->start_lock)/255.0f;}
  }
  const auto& edit=direct?base_edit:local.value;
  for(unsigned i=0;i<7;++i)v.locked_sample_parameters[i]=base_edit.*sample_parameter_member(i);
  v.sample_speed=edit.speed;v.sample_mode=!kit && source_loop?SampleMode::Loop:edit.mode;v.looping=v.sample_mode==SampleMode::Loop || v.sample_mode==SampleMode::PingPong || v.sample_mode==SampleMode::Stretch;v.sample_origin=0;v.sample_extent=1;v.choke_group=edit.choke;if(edit.choke && kit_layer<0 && !layer_part){for(auto& other:voices_)if(&other!=&v && other.instrument==unsigned(Instrument::Sampler) && other.choke_group==edit.choke)other.sampler.release();for(auto& p:poly_voices_)if(p.owner<16 && &p.voice!=&v && p.voice.instrument==unsigned(Instrument::Sampler) && p.voice.choke_group==edit.choke){p.voice.sampler.release();p.voice.released=true;}}
  float warp_factor=1;if((edit.slice_count || (!kit && source_slices>1)) && slice<64 && edit.slice_warp[slice] && base_sample_slot<kSampleAssets){unsigned asset_bpm=project_->assets[base_sample_slot].metadata.bpm;if(asset_bpm>=40 && asset_bpm<=300){warp_factor=float(bpm_)/float(asset_bpm);if(warp_factor<0.5f)warp_factor=0.5f;if(warp_factor>2.0f)warp_factor=2.0f;}}
  float stretch_ratio=1;if(edit.mode==SampleMode::Stretch && base_sample_slot<kSampleAssets){unsigned asset_bpm=project_->assets[base_sample_slot].metadata.bpm;if(asset_bpm>=40 && asset_bpm<=300){stretch_ratio=float(asset_bpm)/float(bpm_);if(stretch_ratio<0.5f)stretch_ratio=0.5f;if(stretch_ratio>2.0f)stretch_ratio=2.0f;}}const float semitones=float(note)+tuning+v.pitch_bend-v.sample_root;
  float pitch=edit.mode==SampleMode::Stretch?1.0f:semitones==0?warp_factor:warp_factor*powf(2,semitones/12);if(pitch<0.015625f)pitch=0.015625f;if(pitch>64)pitch=64;v.sampler.start_edit(v.sample,rate_,pitch,!kit && source_loop,reverse,edit,stretch_ratio);if(kit){v.kit_speed_bend=v.pitch_bend;v.kit_speed_tuning=project_->tuning[v.note%12];v.kit_speed_value=edit.speed;}
  if(watch_lane<2 && v.sampler.active())__atomic_add_fetch(&kit_watch_hits_[watch_lane],1,__ATOMIC_RELEASE);
 }

 // Step presets initialize the external instrument before Note On. The
 // borrowed view keeps program/CC resolution out of persistent track bases.
 if(actual==Instrument::ExternalMidi && velocity && !suppressed_external){
  if(audition_triggering_){
   // Send the old gate off before the new note on, including when both
   // instruments use the same key and channel on the external receiver.
   auto close_gate=[&](Voice& old){
    if(&old!=&v && old.midi_note){
     midi(uint8_t(0x80|old.channel),old.note,0);old.midi_note=false;
    }
   };
   close_gate(voices_[t]);
   for(uint32_t mask=poly_track_mask_[t];mask;mask&=mask-1)close_gate(poly_voices_[unsigned(__builtin_ctz(mask))].voice);
  }
  auto& r=runtime_[t];if(step_sound){
   unsigned count=state.midi_program<128?1:0;for(unsigned cc=0;cc<128;++cc)if(state.midi_cc_used[cc/8]&(1u<<(cc%8)))++count;
   if(midi_events_.free_space()<count+65 || (midi_capture_active_ && !midi_capture_internal_ && midi_capture_events_->free_space()<count+2)){if(poly)for(auto& p:poly_voices_)if(&p.voice==&v)set_poly_owner(p,255);v.env=0;return nullptr;}
   if(r.cc_channel!=state.midi_channel){for(auto& sent:r.cc_sent)sent=255;r.cc_channel=state.midi_channel;}
   if(r.program_channel!=state.midi_channel){r.program_sent=255;r.program_channel=state.midi_channel;}
   auto send=[&](unsigned cc){if(!(state.midi_cc_used[cc/8]&(1u<<(cc%8))))return;auto resolved=resolve_parameter(*project_,state,t,uint16_t(128+cc),r.active_locks,unsigned(r.automation_cell),control_all_,control_all_id_,control_all_delta_,nullptr,r.automation_live,&gesture_overlay_,r.pattern);uint8_t value=uint8_t(resolved.value);if(r.cc_sent[cc]!=value && midi(uint8_t(0xb0|state.midi_channel),uint8_t(cc),value)){r.cc_sent[cc]=value;if(cc==0 || cc==32)r.program_sent=255;}};
   send(0);send(32);
   if(state.midi_program<128 && r.program_sent!=state.midi_program &&
      midi(uint8_t(0xc0|state.midi_channel),state.midi_program,0,2))
    r.program_delivered(state.midi_program);
   for(unsigned cc=0;cc<128;++cc)if(cc!=0 && cc!=32)send(cc);
  }else{r.cc_dirty=true;refresh_cc(t);}
 }
 if(v.instrument==unsigned(Instrument::ExternalMidi) && velocity) { bool audible=!suppressed_external;v.midi_note=audible && midi(uint8_t(0x90|v.channel),v.note,uint8_t(velocity));if(poly && audible && !v.midi_note){for(auto& p:poly_voices_)if(&p.voice==&v)set_poly_owner(p,255);return nullptr;} }
 if(anticipatory){v.off_at=0;return &v;}
 capture_voice_on(v,t,velocity);
 if(step){uint64_t length=((runtime_[t].retrigger_period*step->gate)/(96*runtime_[t].retrigger_count))>>32;v.off_at=sample_count_+(length?length:1);}
 else if(kit_step && kit && (v.sample_mode==SampleMode::Gate || v.looping)){uint64_t length=(step_period(t)>>32)/kit_step->ratchet;v.off_at=sample_count_+(length?length:1);}
 else v.off_at=0;
 if(kit || layer_part || actual==Instrument::Chimera)chimera_load_dirty_=true;
 event(EngineEventType::Note,uint8_t(t),v.note);if(kit && kit_layer<0 && kit->layer_mode==3 && kit->sample[1]<kSampleAssets && (kit->sample[0]<kSampleAssets || (kit_step && kit_step->sample_lock<kSampleAssets)))v.layer_peer=trigger(t,original_velocity,original_note,step,source,accumulator,degrees,live_poly,slice_override,kit_pad,kit_step,1,&v);return &v;
}
bool Engine::slide_voice(unsigned t,unsigned velocity,int note,const StepState& step,ConstTrackView state,int accumulator,bool degrees){
 auto& v=voices_[t];const auto& r=runtime_[t];++v.voice_epoch;
 if(!velocity || !v.step_mono || v.released || v.a<=0 || state.arp_mode || !step_monophonic(step) || v.step_sound!=step.sound || v.instrument!=unsigned(state.instrument) || !step_legato_engine(state.instrument) || v.source_pattern!=r.pattern)return false;
 if(note<0)note=state.root_note;
 note=step.chromatic?bounded(note+int(state.transpose),0,127):transform_note(note,state);
 note=degrees?scale_move(note,accumulator,state):bounded(note+accumulator,0,127);
 float target=440.0f*powf(2.0f,(float(note)+project_->tuning[note%12]/100+v.pitch_bend-69)/12);
 capture_voice_off(v);v.step_pitch.start(v.frequency,target,rate_);v.note=uint8_t(note);v.input_note=uint8_t(note);v.step_accent=step.accent();v.tie_pending=false;
 unsigned scaled=unsigned(float(velocity)*state.velocity_scale);v.a=float(scaled>127?127:scaled)/127;
 uint64_t length=((r.retrigger_period*step.gate)/(96*r.retrigger_count))>>32;v.off_at=sample_count_+(length?length:1);
 capture_voice_on(v,t,scaled>127?127:scaled);event(EngineEventType::Note,uint8_t(t),v.note);return true;
}
bool Engine::hold_for_slide(unsigned t,Voice& v){
 auto& r=runtime_[t];const auto state=track(t);
 if(!playing_ || !r.playing || r.follow_due || v.tie_pending || !v.step_mono || v.released || !step_legato_engine(Instrument(v.instrument)) || state.arp_mode || audio_muted(t) || (audio_has_solo() && !audio_solo_track(t)) || v.source_pattern!=r.pattern || sample_count_>=r.due)return false;
 const auto next=mutation_step(state,r.position);Instrument actual=next.sound<kPresetSlots?project_->sounds[next.sound].instrument:state.instrument;
 if(!next.slide() || !next.enabled || !next.probability || next.sound!=v.step_sound || unsigned(actual)!=v.instrument || !step_monophonic(next) || !step_condition_passes(next,r.cycle,fill_) || step_probability_draw(project_->random_seed,t,r.pattern,r.automation_tick)>=next.probability)return false;
 const auto& a=state.accumulator;uint32_t cycle=a.reset?r.cycle%a.reset:r.cycle;
 int velocity=state.lanes_enabled?state.lanes[1].values[lane_cell(state.lanes[1],r.lane_triggers)]:next.velocity;
 if(int64_t(velocity)+int64_t(cycle)*a.velocity+groove_velocity(state.groove,r.position)*state.groove.amount/100<=0)return false;
 v.tie_pending=true;v.off_at=r.due+1;return true;
}
void Engine::build_chord(ChordPlan& plan,unsigned t,int note,const StepState& step,int accumulator,bool degrees,Instrument actual){
 plan.note=note;plan.accumulator=accumulator;plan.degrees=degrees;plan.count=0;
 const auto& state=track(t);
 auto effective=[&](int input){
  int value=step.chromatic?bounded(input+state.transpose,0,127):transform_note(input,state);
  return degrees?scale_move(value,accumulator,state):bounded(value+accumulator,0,127);
 };
 int heard[kStepNotes]={effective(note)};
 unsigned count=1;
 const auto limit=chord_voice_limit(actual,step.sound<kPresetSlots?project_->sounds[step.sound].model:state.plaits_model);
 for(uint8_t chord_note:step.chord){
  if(chord_note>=128 || count>=limit)continue;
  int next=bounded(int(state.root_note)+int(chord_note)-60,0,127),pitch=effective(next);
  bool duplicate=false;
  for(unsigned i=0;i<count;++i)duplicate|=heard[i]==pitch;
  if(duplicate)continue;
  heard[count++]=pitch;
  plan.inputs[plan.count]=uint8_t(next);
  plan.pitches[plan.count++]=uint8_t(pitch);
 }
}
void Engine::trigger_step_chord(unsigned t,unsigned velocity,int note,const StepState& step,int accumulator,bool degrees){
 if(!release_sequence(t))return;
 Instrument actual=step.sound<kPresetSlots?project_->sounds[step.sound].instrument:track(t).instrument;
 if(actual==Instrument::Chimera && chimera_voice_mode(step.sound<kPresetSlots?
    project_->sounds[step.sound].chimera:track(t).chimera)!=ChimeraPoly){
  int last=note;
  for(uint8_t chord_note:step.chord)if(chord_note<128)last=bounded(int(track(t).root_note)+int(chord_note)+int(song_transpose_)-60,0,127);
  trigger(t,velocity,last,&step,nullptr,accumulator,degrees);
  return;
 }
 if(!trigger(t,velocity,note,&step,nullptr,accumulator,degrees))return;
 if(!live_poly_capable(actual) && actual!=Instrument::ExternalMidi)return;
 bool chord=false;
 for(uint8_t n:step.chord)chord|=n<128;
 if(!chord)return;
 const auto& rt=runtime_[t];
 const auto& attack=attacks_[t];
 const auto& prepared=attack.chord;
 const bool valid=(prepared_attacks_&(1u<<t)) && prepared.count &&
    attack.serial==rt.step_serial && attack.pattern==rt.pattern && attack.position==rt.last_step &&
    attack.instrument==actual && &step==&rt.effective_step && prepared.note==note &&
    prepared.accumulator==accumulator && prepared.degrees==degrees;
 ChordPlan live;
 if(!valid)build_chord(live,t,note,step,accumulator,degrees,actual);
 const auto& notes=valid?prepared:live;
 const auto& state=track(t);
 // Rings plays a chord through one Part. The first trigger has already
 // resolved and reserved the static patch. Queue subsequent strums on that
 // same Part, retaining the seed, gate, capture and UI event of each note.
 const bool strums=actual==Instrument::Resonator && step.sound>=kPresetSlots &&
     !twin_isolated_ && !audition_triggering_ && unmodulated_track(t);
 for(unsigned i=0;i<notes.count;++i){
  const int next=notes.inputs[i],pitch=notes.pitches[i];
  if(!strums){
   trigger(t,velocity,next,&step,nullptr,accumulator,degrees,true);
   continue;
  }
  auto& v=voices_[t];
  const auto gate=v.off_at;
  note_off_main(t);
  ++v.voice_epoch;
  ++v.voice_instance;
  v.input_note=uint8_t(next);
  v.note=uint8_t(pitch);
  const float tuning=project_->tuning[pitch%12]/100;
  v.frequency=440.0f*powf(2.0f,(float(pitch)+tuning+v.pitch_bend-69.0f)/12.0f);
  auto& part=resonators_[t];
  part.reseed(next_event_seed(t,unsigned(pitch)));
  if(!part.trigger(float(pitch)+tuning))continue;
  v.released=false;
  v.off_at=gate;
  const unsigned scaled=unsigned(float(velocity>127?127:velocity)*state.velocity_scale);
  capture_voice_on(v,t,scaled>127?127:scaled);
  event(EngineEventType::Note,uint8_t(t),v.note);
 }
}
// Transform and deduplicate before ordering, so scale quantization cannot generate duplicate pitches.
void Engine::trigger_step_arp(unsigned t,unsigned velocity,int note,const StepState& step,int accumulator,bool degrees,unsigned index){
 const auto& state=track(t);struct Choice{uint8_t input,pitch;};Choice choices[kStepNotes*4];unsigned count=0;
 for(unsigned oct=0;oct<state.arp_octaves;++oct)for(unsigned n=0;n<kStepNotes;++n){int source=n?step.chord[n-1]:step.note;if(source>=128)continue;int input=bounded(int(state.root_note)+source-60,0,127)+int(oct)*12;if(input>127)continue;int pitch=(step.chromatic?bounded(input+state.transpose,0,127):transform_note(input,state));pitch=degrees?scale_move(pitch,accumulator,state):bounded(pitch+accumulator,0,127);bool duplicate=false;for(unsigned i=0;i<count;++i)duplicate|=choices[i].pitch==pitch;if(!duplicate)choices[count++]={uint8_t(input),uint8_t(pitch)};}
 if(!count){return;}for(unsigned i=1;i<count;++i){Choice key=choices[i];unsigned j=i;while(j && choices[j-1].pitch>key.pitch){choices[j]=choices[j-1];--j;}choices[j]=key;}
 unsigned selected=0;switch(state.arp_mode){case 2:selected=count-1-index%count;break;case 3:if(count>1){unsigned phase=index%(2*count-2);selected=phase<count?phase:2*count-2-phase;}break;case 4:selected=next_random(runtime_[t].arp_random)%count;break;default:selected=index%count;break;}
 if(!release_sequence(t)){return;}trigger(t,velocity,choices[selected].input,&step,nullptr,accumulator,degrees);
}
}
