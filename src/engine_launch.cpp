#include "drum_gm.h"
#include "engine.h"
#include "alloc_policy.h"
#include "pcm_output.h"
#include "note_transform.h"
#include "instrument_math.h"
#include <math.h>
namespace groove {
void Engine::schedule_step_anticipation(unsigned t){
 auto& r=runtime_[t];
 auto& cue=step_anticipation_[t];
 if(cue.started && cue.serial==r.step_serial+1 && cue.pattern==r.pattern)return;
 cue.started=false;
 step_anticipation_mask_&=~(1u<<t);
 if(t==twin_prepare_track_ || (twin_isolated_ && t==freeze_track_) || !playing_ || !r.playing || r.follow_due || (audio_lane_mask_&(1u<<t)) || !chimera_slots_)return;
 const auto& base=track(t);
 if(base.instrument!=Instrument::Chimera && base.steps[r.position].sound>=kPresetSlots)return;
 cue.step=mutation_step(base,r.position);
 auto& step=cue.step;
 if(project_->twins[t].active)step.sound=kNoPreset;
 const ConstTrackView state=step.sound<kPresetSlots?ConstTrackView(base,project_->sounds[step.sound]):ConstTrackView(base);
 if(state.instrument!=Instrument::Chimera || state.chimera.values[ChimeraProgram-kChimeraMacroCount]!=ChimeraSing ||
    state.arp_mode || !step.enabled || !step.probability ||
    step_probability_draw(project_->random_seed,t,r.pattern,r.automation_tick)>=step.probability)return;
 if(base.lanes_enabled){
  step.note=base.lanes[0].values[lane_cell(base.lanes[0],r.lane_triggers)];
  step.velocity=base.lanes[1].values[lane_cell(base.lanes[1],r.lane_triggers)];
 }
 const auto& a=base.accumulator;
 uint32_t cycle=a.reset?r.cycle%a.reset:r.cycle;
 step.velocity=uint8_t(bounded(int64_t(step.velocity)+int64_t(cycle)*a.velocity+
                         groove_velocity(base.groove,r.position)*base.groove.amount/100,int64_t(0),int64_t(127)));
 if(!step.velocity)return;
 cue.note=bounded(int(base.root_note)+int(step.note)+int(song_transpose_)-60,0,127);
 if(chimera_voice_mode(state.chimera)!=ChimeraPoly)for(uint8_t chord:step.chord)if(chord<128)cue.note=bounded(int(base.root_note)+int(chord)+int(song_transpose_)-60,0,127);
 cue.accumulator=accumulated_pitch(a,r.cycle);cue.degrees=a.scale_degrees;
 int pitch=step.chromatic?bounded(cue.note+state.transpose,0,127):transform_note(cue.note,state);
 pitch=cue.degrees?scale_move(pitch,cue.accumulator,state):bounded(pitch+cue.accumulator,0,127);
 const auto* phrase=chimera_speech_.phrase(t,128+r.pattern*kSteps+r.position,state.chimera_phrase);
 if(!phrase)phrase=chimera_speech_.phrase(t,unsigned(pitch),state.chimera_phrase);
 if(!phrase || phrase->lead<=0)return;
 cue.serial=r.step_serial+1;cue.pattern=r.pattern;cue.lead=phrase->lead;
 step_anticipation_mask_|=1u<<t;
}
void Engine::service_step_anticipation(unsigned t){
 auto& cue=step_anticipation_[t];
 const auto& r=runtime_[t];
 if(sample_count_>=r.due || !chimera_slots_)return;
 if(float(r.due-sample_count_)*chimera_score_increment()>cue.lead)return;
 if(audio_muted(t) || (audio_has_solo() && !audio_solo_track(t)) ||
    !step_condition_passes(cue.step,r.cycle,fill_) ||
    (note_record_armed_ && project_->ui.note_replace && t==note_record_track_))return;
 if(trigger(t,cue.step.velocity,cue.note,&cue.step,nullptr,cue.accumulator,cue.degrees,false,-1,-1,
            nullptr,-1,nullptr,nullptr,nullptr,false,true)){
  cue.started=true;
  step_anticipation_mask_&=~(1u<<t);
 }
}
void Engine::cancel_step_anticipation(unsigned t){
 for(uint32_t mask=poly_track_mask_[t];mask;mask&=mask-1){
  auto& poly=poly_voices_[unsigned(__builtin_ctz(mask))];
  if(!poly.voice.score_before_step)continue;
  release_poly(poly,true);
  poly.voice.score_before_step=false;
 }
 // Inactive cues are overwritten by the planner. Avoid clearing a
 // complete StepState on every rest of an unrelated instrument.
 step_anticipation_[t].started=false;
 step_anticipation_mask_&=~(1u<<t);
}
bool Engine::service_step_events(unsigned t){
 auto& r=runtime_[t];
 bool boundary=false;
 if(step_anticipation_mask_&(1u<<t))service_step_anticipation(t);
 if(r.playing)for(unsigned budget=0;budget<4 && sample_count_>=r.due &&
                  (!r.follow_due || int64_t(sample_count_)>=r.grid);++budget){
  if(t==twin_prepare_track_ || (twin_isolated_ && t==freeze_track_)){
   ++r.step_serial;++r.automation_tick;advance(t);continue;
  }
  if(!twin_capture_request_ && t==freeze_track_ && (freeze_state_==1 || freeze_state_==2) && r.position==0){
   if(r.pattern!=freeze_pattern_)freeze_state_=4;
   else if(freeze_state_==1){freeze_state_=2;freeze_frames_=0;}
   else freeze_state_=3;
  }
  play_step(t);advance(t);boundary=true;
 }
 if(r.retriggers && sample_count_>=r.retrigger_at){
  if(track(t).arp_mode)trigger_step_arp(t,r.retrigger_velocity,r.retrigger_note,r.effective_step,r.accumulator_offset,r.accumulator_degrees,r.retrigger_index);
  else trigger_step_chord(t,r.retrigger_velocity,r.retrigger_note,r.effective_step,r.accumulator_offset,r.accumulator_degrees);
  --r.retriggers;++r.retrigger_index;schedule_retrigger(t);
 }
 return boundary;
}
void Engine::play_step(unsigned t) {
 RenderEventScope audit(render_audit_,event_work_,RenderAudit::StepWork);
 if(t>=16)return;
 auto& r=runtime_[t];const auto& state=track(t);if(state.frozen_asset<kSampleAssets){if(r.position==0)trigger_frozen(t);refresh_parameters_step(t,nullptr);return;}auto& step=r.effective_step;step=state.mutation.amount?mutation_step(state,r.position):state.steps[r.position];if(project_->twins[t].active)step.sound=kNoPreset;r.retriggers=0;r.automation_live=playing_ && r.playing;r.automation_cell=r.automation_tick++;r.last_step=r.position;r.last_grid=r.grid;r.last_period_q32=step_period(t);
 ++r.step_serial;bool replacing=state.instrument!=Instrument::DrumKit && note_record_armed_ && project_->ui.note_replace && t==note_record_track_ && erase_record_step(t,r.position,r.step_serial);event(EngineEventType::Step,uint8_t(t),r.position);bool fire=r.playing && !audio_muted(t) && (step.enabled || step.lock_only) && !replacing;bool solo=audio_has_solo();if(solo && !audio_solo_track(t))fire=false;
 if(state.instrument==Instrument::DrumKit){
  bool audible=r.playing && !audio_muted(t) && (!solo || audio_solo_track(t));
  uint64_t period=step_period(t)>>32;if(!period)period=1;kit_repeat_pads_[t]=0;kit_repeat_tracks_&=uint16_t(~(1u<<t));
  // Only slots published in kit_repeat_pads_ are read by the audio loop.
  // A new grid starts with an empty mask, so leave inactive slots untouched.
  const auto& plan=kit_plan_[t];
  const bool planned=plan.pattern==r.pattern && plan.position==r.position && plan.revision==cc_generation_;
  const auto& attack=attacks_[t];
  const bool ready=planned && (prepared_attacks_&(1u<<t)) && attack.due==sample_count_ &&
     attack.serial==r.step_serial && attack.pattern==r.pattern && attack.position==r.position &&
     attack.instrument==Instrument::DrumKit && attack.period==period;
  unsigned pads=planned?plan.enabled:0xffffu;
  if(state.kit.solo_mask)pads&=state.kit.solo_mask;
  for(;audible && pads;pads&=pads-1){
   const unsigned pad=unsigned(__builtin_ctz(pads));
   const auto& ks=state.kit.steps[pad][r.position];
   if(!ks.enabled || state.kit.pads[pad].muted)continue;
   auto& repeat=kit_repeat_[t][pad];
   if(kit_early_planned_[t]&(1u<<pad)){auto& early=kit_early_[t][pad];if((kit_early_pads_[t]&(1u<<pad)) && early.remaining && early.step==r.position){repeat=early;kit_repeat_pads_[t]|=uint16_t(1u<<pad);}continue;}
   if(!ks.velocity || !ks.probability)continue;
   if(ks.probability<100 && step_probability_draw(project_->random_seed,t*16+pad,r.pattern,r.automation_cell)>=ks.probability)continue;
   if(ready && (attack.repeats&(1u<<pad))){
    repeat=attack.hits[pad];
    kit_repeat_pads_[t]|=uint16_t(1u<<pad);
    continue;
   }
   repeat.step=r.position;repeat.velocity=ks.velocity;repeat.remaining=ks.ratchet;repeat.period=period/ks.ratchet;if(!repeat.period)repeat.period=1;
   repeat.due=sample_count_+(ks.microtiming>0?uint64_t(ks.microtiming)*period/96:0);kit_repeat_pads_[t]|=uint16_t(1u<<pad);
  }
  if(kit_repeat_pads_[t]){kit_repeat_tracks_|=uint16_t(1u<<t);next_kit_repeat_=sample_count_;}
  clear_kit_early(t);
  // The kit's pad lanes have their own sample locks. Track and FX locks
  // remain on the shared step grid and apply even on a silent pad step.
  if(audible)refresh_parameters_step(t,&step);
  else refresh_parameters_step(t,nullptr);
  return;
 }
 fire=fire && step_condition_passes(step,r.cycle,fill_);
 if(fire && step.probability<100)fire=step_probability_draw(project_->random_seed,t,r.pattern,r.automation_cell)<step.probability;
 if(!fire){cancel_step_anticipation(t);if(voices_[t].tie_pending)note_off_main(t);refresh_parameters_step(t,nullptr);return;}
 // Parameter-only triggers share the ordinary grid and conditions, but never
 // start, release, or retrigger a note and do not advance melodic lanes.
 if(!step.enabled){cancel_step_anticipation(t);if(voices_[t].tie_pending)note_off_main(t);refresh_parameters_step(t,&step);return;}
 if(state.lanes_enabled){step.note=state.lanes[0].values[lane_cell(state.lanes[0],r.lane_triggers)];step.velocity=state.lanes[1].values[lane_cell(state.lanes[1],r.lane_triggers)];step.gate=state.lanes[2].values[lane_cell(state.lanes[2],r.lane_triggers)];++r.lane_triggers;}
 const auto& a=state.accumulator;uint32_t cycle=a.reset?r.cycle%a.reset:r.cycle;
 // Use wide intermediates for indefinitely running performances.
 int64_t velocity=int64_t(step.velocity)+int64_t(cycle)*a.velocity+groove_velocity(state.groove,r.position)*state.groove.amount/100;
 step.velocity=uint8_t(velocity<0?0:velocity>127?127:velocity);
 int64_t gate=int64_t(step.gate)+int64_t(cycle)*a.gate;step.gate=uint16_t(gate<1?1:gate>384?384:gate);
 r.accumulator_offset=int16_t(accumulated_pitch(a,r.cycle));r.accumulator_degrees=a.scale_degrees;
 refresh_parameters_step(t,&step);

 int note=int(state.root_note)+int(step.note)+int(song_transpose_)-60; if(note<0)note=0; if(note>127)note=127; r.retrigger_period=step_period(t);r.retrigger_count=uint8_t(step.ratchet*(state.arp_mode?(1u<<state.arp_rate):1));if(state.arp_mode)trigger_step_arp(t,step.velocity,note,step,r.accumulator_offset,a.scale_degrees,0);else trigger_step_chord(t,step.velocity,note,step,r.accumulator_offset,a.scale_degrees);
 r.retrigger_note=int16_t(note); r.retriggers=uint8_t(r.retrigger_count-1); r.retrigger_velocity=step.velocity; r.retrigger_origin=int64_t(sample_count_);r.retrigger_fraction=0;r.retrigger_index=1;schedule_retrigger(t);
}
bool Engine::mount_override(unsigned t,unsigned slot,bool twin){
 prepared_attacks_&=~(1u<<t);
 if(project_->twins[t].active && !twin)return false;
 {
 RenderEventScope audit(render_audit_,event_work_,RenderAudit::MountValidate);
 if(slot>=kPresetSlots){return false;}const auto& sound=project_->sounds[slot];
 if(sound.instrument==Instrument::Empty || sound.instrument==Instrument::Unknown || !preset_assets_ready(sound))return false;
 if(sound.instrument==Instrument::SoundFont && !soundfont_name(samples_[sound.sample_slot].soundfont,unsigned(sound.soundfont.values[0]),unsigned(sound.soundfont.values[1])))return false;
 if(sound.instrument==Instrument::Layer)for(unsigned i=0;i<sound.layer.count;++i){const auto& child=sound.layer.parts[i].sound;if(child.instrument==Instrument::SoundFont && !soundfont_name(samples_[child.sample_slot].soundfont,unsigned(child.soundfont.values[0]),unsigned(child.soundfont.values[1])))return false;}
 if(sound.instrument==Instrument::Sampler && (sound.sample_slot>=kSampleAssets || !samples_[sound.sample_slot].frames || project_->assets[sound.sample_slot].metadata.missing))return false;
 if(sound.instrument==Instrument::DrumKit)for(const auto& pad:sound.kit.pads)for(auto slot:pad.sample)if(slot<kSampleAssets && (!samples_[slot].frames || project_->assets[slot].metadata.missing))return false;
 if(!events_.free_space() || !attached_payload_ || !attached_payload_->free_space()){__atomic_store_n(&project_event_loss_,1,__ATOMIC_RELEASE);return false;}
 }
 const auto& sound=project_->sounds[slot];
 {RenderEventScope audit(render_audit_,event_work_,RenderAudit::MountPublish);if(!attached_payload_->push(sound,slot,sound_payload_epoch_)){__atomic_store_n(&project_event_loss_,1,__ATOMIC_RELEASE);return false;}}
 PresetFxSnapshot strip;
 if(twin){strip.capture(track(t));collect_twin_held(t);twin_tail_l_[t]=twin_last_l_[t];twin_tail_r_[t]=twin_last_r_[t];twin_fade_[t]=64;stop_twin_voice(t);}
 {RenderEventScope audit(render_audit_,event_work_,RenderAudit::MountCopy);auto previous=track(t).instrument;retire_sampler_source(t);mount_sound(track(t),sound);track(t).preset_slot=uint16_t(slot);if(twin)strip.apply(track(t));else if(previous!=sound.instrument)reset_track_morph(*project_,t);}
 if(twin)retrigger_twin_held(t);
 event(EngineEventType::SoundAttached,uint8_t(t),uint8_t(twin && !project_->twins[t].active),uint8_t(twin),uint16_t(slot));return true;
}
void Engine::launch_clip(unsigned t,unsigned pattern,bool playing) {
 if(twin_isolated_ && t==freeze_track_){freeze_state_=4;event(EngineEventType::ClipLaunchRejected,uint8_t(t),uint8_t(pattern));return;}
 sound_payload_plan_dirty_=true;
 if(preset_preview_track_==t)stop_preset_preview();
 if(t>=16 || pattern>=kPatterns) return;
 if(audio_lane_mask_&(1u<<t))return;
 unsigned override=project_->twins[t].active?kNoPreset:track_views_.at(pattern,t).sound_override;
 if(playing && override!=kNoPreset && !mount_override(t,override)){event(EngineEventType::ClipLaunchRejected,uint8_t(t),uint8_t(pattern));return;}
 RenderEventScope audit(render_audit_,event_work_,RenderAudit::ClipReset);
 arrangement_restarts_|=uint16_t(1u<<t);arrangement_dirty_=true;
 auto& rt=runtime_[t];
 rt.scene_glide.remaining=0;
 // A stopped, empty lane keeps its strip, voices and insert tails when a
 // scene selects another stopped phrase. Its static targets are identical.
 bool reuse=!playing && !rt.playing && !rt.automation_live && !rt.pressure_from_pad &&
     !poly_track_mask_[t] && track(t).instrument==Instrument::Empty &&
     voices_[t].instrument==unsigned(Instrument::Empty) && !project_->morph_enabled &&
     !gesture_overlay_.morph_active && !gesture_overlay_.count && !control_all_ &&
     !(control_refresh_mask_&(1u<<t)) && live_record_restart_track_!=t;
 if(reuse){
  for(const auto& lock:rt.active_locks)reuse&=!lock.enabled;
  for(unsigned m=0;m<8;++m)reuse&=!project_->macros[m].active && !gesture_overlay_.macro_active[m];
 }
 note_off(t);rt.pressure_from_pad=false;rt.pattern=uint8_t(pattern);rt.playing=playing;
 project_->clips[t]={uint8_t(pattern),playing};reset_track(t,true,!reuse);
 event(EngineEventType::ClipLaunched,uint8_t(t),uint8_t(pattern),uint8_t(playing));
}
void Engine::announce_scene(unsigned scene){
 if(speaker_ && speaker_->scene_speech){
  for(auto& slot:poly_voices_)if(&slot.voice==speaker_ && slot.owner<kTracks){release_poly(slot,true);break;}
 }
 speaker_=nullptr;
 for(unsigned t=0;t<kTracks;++t){
  const auto state=track(t);
  if(!runtime_[t].playing || audio_muted(t) || (audio_has_solo() && !audio_solo_track(t)) || state.instrument!=Instrument::Chimera ||
     !state.chimera.values[ChimeraSceneSpeak-kChimeraMacroCount])continue;
  const auto* score=chimera_speech_.effective(t,state.chimera_phrase);
  if(!score || !score->count)continue;
  announcing_=chimera_speech_.phrase(t,60+scene,state.chimera_phrase);
  if(!announcing_)announcing_=&score->phrases[0];
  auto* voice=trigger(t,100,60+int(scene));
  announcing_=nullptr;
  if(voice){speaker_=voice;speaker_track_=t;return;}
 }
}
void Engine::blend_scene(unsigned slot,uint16_t mask,unsigned bars,float position){
 prepared_attacks_=0;
 auto& mix=scene_blend_;
 const uint16_t previous=mix.destination.mask;
 if(slot>=kScenes)mask=0;
 else mask&=project_->scene_banks[slot].mask;
 mask&=uint16_t(~audio_lane_mask_);
 if(mask && (bars || slot!=mix.slot || previous!=mask)){
  for(unsigned t=0;t<kTracks;++t)if(mask&(1u<<t)){
   SceneTone from;
   capture_scene_tone(from,*project_,t);
   if(mix.includes(t)){
    for(unsigned i=0;i<SceneTone::count;++i)mix.resolve(t,SceneTone::target(i),from.strip[i]);
    auto* d=engine_descriptor(unsigned(from.engine));
    if(d)for(unsigned i=0;i<d->parameters.count && i<kEngineMorphParameters;++i)
     mix.resolve(t,engine_target(from.engine,i),from.voice[i]);
   }
   mix.source.tones[t]=from;
   mix.destination.tones[t]=project_->scene_banks[slot].tones[t];
  }
 }
 mix.destination.mask=mask;mix.slot=mask?slot:kScenes;
 mix.position=bars?0:position;
 mix.start=sample_count_;mix.next=sample_count_;
 mix.duration=mask && bars?uint64_t(rate_)*240*bars/bpm_:0;
 gesture_overlay_.scene=mask?&mix:nullptr;
 control_refresh_mask_|=previous|mask;
 va_candidates_dirty_=true;
}
void Engine::update_scene_blend(){
 auto& mix=scene_blend_;
 if(!mix.duration || sample_count_<mix.next)return;
 const auto elapsed=sample_count_-mix.start;
 if(elapsed>=mix.duration){mix.position=1;mix.duration=0;}
 else mix.position=float(elapsed)/float(mix.duration);
 mix.next=sample_count_+rate_/200;
 control_refresh_mask_|=mix.destination.mask;
}
void Engine::launch_scene(unsigned scene,bool manual) {
 if(scene>=kScenes) return;
 if(manual && project_->chain.enabled){
  project_->chain.enabled=false;
  event(EngineEventType::ChainFollowChanged,0,0);
 }
 const auto& state=project_->scenes[scene];
 if(manual && scene_bars_)blend_scene(scene,scene_arm_,scene_bars_,0);
 else if(scene_blend_.destination.mask)blend_scene(kScenes,0,0,0);
 const unsigned beats16[]={0,1,4,16};
 const unsigned frames=manual && pending_glide_?
     unsigned(uint64_t(rate_)*15*beats16[pending_glide_]/bpm_):0;
 if(manual)pending_glide_=0;
 for(unsigned t=0;t<16;++t){
  const bool active=!(state.mute_mask&(1u<<t));
  const bool entering=!runtime_[t].playing;
  launch_clip(t,state.pattern_for_track[t],active);
  auto& strip=runtime_[t];
  if(frames && active && strip.playing && strip.pattern==state.pattern_for_track[t] && !(audio_lane_mask_&(1u<<t))){
   strip.scene_glide.begin(strip.current,frames);
   if(entering)strip.scene_glide.start[0]=0;
   strip.strip_smoothing.wake();
  }
 }
 project_->active_scene=uint8_t(scene);announce_scene(scene); event(EngineEventType::SceneLaunched,0,uint8_t(scene));
}
uint16_t Engine::captured_mute_mask()const{uint16_t mask=0;for(unsigned t=0;t<kTracks;++t)if(audio_muted(t) || (audio_has_solo() && !audio_solo_track(t)))mask|=uint16_t(1u<<t);return mask;}
void Engine::apply_song_section(unsigned index,bool force_restart){
 sound_payload_plan_dirty_=true;
 const auto& song=project_->song;if(index>=song.length)return;const auto& section=song.sections[index];uint16_t previous_mute=song_snapshot_?song_mute_mask_:captured_mute_mask();
 song_snapshot_=section.ticks!=0;snapshot_solo_=0;song_mute_mask_=section.mute_mask;song_transpose_=section.transpose;
 for(unsigned t=0;t<16;++t){unsigned pattern=section.ticks?section.patterns[t]:project_->scenes[section.scene].pattern_for_track[t];bool playing=section.ticks?bool(section.playing_mask&(1u<<t)):!(project_->scenes[section.scene].mute_mask&(1u<<t)) && !(section.mute_mask&(1u<<t));
  if(!section.ticks || force_restart || (section.restart_mask&(1u<<t)) || runtime_[t].pattern!=pattern || runtime_[t].playing!=playing)launch_clip(t,pattern,playing);
  if(section.ticks && !(previous_mute&(1u<<t)) && (section.mute_mask&(1u<<t))){runtime_[t].retriggers=0;note_off(t);}
 }
 project_->active_scene=section.scene;song_section_=uint8_t(index);song_bars_=0;song_section_bars_=uint16_t((song_section_ticks(section)+kSongTicksPerBar-1)/kSongTicksPerBar);song_elapsed_ticks_=0;song_duration_ticks_=song_section_ticks(section);
 announce_scene(section.scene);
 event(EngineEventType::SceneLaunched,0,section.scene,uint8_t(section.ticks!=0),section.mute_mask);
}
bool Engine::follow_song(bool boundary,bool tick){
 const auto& song=project_->song;if(!song.enabled || !song.length){song_snapshot_=false;song_transpose_=0;song_mute_mask_=0;return false;}
 if(song_finished_)return true;
 if(song_armed_){if(boundary){audio_clock_.reset();song_armed_=false;apply_song_section(0,true);if(stem_start_pending_){stem_start_pending_=false;stems_.begin_audio();}}return true;}
 if(!tick)return true;
 ++song_elapsed_ticks_;song_bars_=uint16_t(song_elapsed_ticks_/kSongTicksPerBar);
 if(song_elapsed_ticks_<song_duration_ticks_)return true;
 unsigned next=song_section_+1;
 if(next>=song.length){stems_.finish();if(!song.loop){bool captured=song_has_snapshots(song);song_finished_=true;song_snapshot_=false;song_transpose_=0;song_mute_mask_=0;if(captured)command({CommandType::Stop,0,0,0});return true;}audio_clock_.reset();next=0;}
 apply_song_section(next,next==0);return true;
}
 void Engine::reset_clip_follow_seeds(){for(unsigned t=0;t<16;++t){clip_follow_seed_[t]=project_->random_seed^(0x85ebca6bu*(t+1));if(!clip_follow_seed_[t])clip_follow_seed_[t]=1;}}
 void Engine::follow_clip(unsigned t){
  auto& r=runtime_[t];r.follow_due=false;
  if(!r.playing || pending_scene_>=0 || pending_pattern_[t]>=0 || (pending_stop_&(1u<<t)) || (!scene_take_.active() && ((project_->song.enabled && project_->song.length) || (project_->chain.enabled && project_->chain.length))) || scene_take_.state()==SceneTake::Ready)return;
  int destination=clip_follow_destination(track(t).clip_follow,r.pattern,r.cycle,clip_follow_seed_[t]);
  if(destination==-2)launch_clip(t,r.pattern,false);else if(destination>=0)launch_clip(t,unsigned(destination),true);
 }
 void Engine::follow_scene(){
 const auto& chain=project_->chain;if(!chain.enabled || !chain.length)return;
 if(chain_armed_){chain_position_=chain_bars_=0;chain_armed_=false;launch_scene(chain.scenes[0]);return;}
 const auto& rule=chain.follow[chain.scenes[chain_position_]];unsigned bars=rule.bars?rule.bars:chain.bars;
 if(++chain_bars_<bars)return;
 chain_bars_=0;if((rule.condition==FollowCondition::Fill && !fill_) || (rule.condition==FollowCondition::NotFill && fill_))return;
 unsigned probability=rule.probability==255?chain.probability:rule.probability;if(next_random(meta_random_)%100>=probability)return;
 unsigned next=(chain_position_+1)%chain.length;
 if(chain.mode!=FollowMode::Sequential){
  unsigned total=0;for(unsigned i=0;i<chain.length;++i)if(chain.mode!=FollowMode::NoRepeat || chain.scenes[i]!=chain.scenes[chain_position_])total+=chain.follow[chain.scenes[i]].weight;
  if(!total){return;}unsigned choice=next_random(meta_random_)%total;
  for(unsigned i=0;i<chain.length;++i){if(chain.mode==FollowMode::NoRepeat && chain.scenes[i]==chain.scenes[chain_position_])continue;unsigned weight=chain.follow[chain.scenes[i]].weight;if(choice<weight){next=i;break;}choice-=weight;}
 }
 chain_position_=uint8_t(next);launch_scene(chain.scenes[chain_position_]);
}
void Engine::apply_launches() {
 if(pending_scene_>=0) { launch_scene(unsigned(pending_scene_),true); pending_scene_=-1; }
 for(unsigned t=0;t<16;++t) {
  if(pending_pattern_[t]>=0) { launch_clip(t,unsigned(pending_pattern_[t]),true); pending_pattern_[t]=-1; }
  if(pending_stop_&(1u<<t)) { launch_clip(t,runtime_[t].pattern,false); pending_stop_&=uint16_t(~(1u<<t)); }
 }
}
void Engine::gesture_capture(const CommandState& c){
 if(!gesture_recording_ || gesture_replay_){return;}GesturePoint p;p.tick=uint16_t(gesture_phase_/(uint64_t(rate_)*60));p.track=c.track;p.pattern=c.pattern<16?c.pattern:runtime_[c.track].pattern;p.value=c.scalar;p.parameter=c.parameter;
 if(c.type==CommandType::SetEngineParameter){p.parameter=engine_target(track(c.track).instrument,c.parameter);if(!valid_target(p.parameter,p.value))return;}
 else if(c.type==CommandType::SetParameter){p.parameter=bind_parameter_target(track(c.track).instrument,p.parameter);if(!valid_target(p.parameter,p.value))return;}
 else if(c.type==CommandType::SetMorph && c.scalar>=0 && c.scalar<=1){p.target=GestureTarget::Morph;p.parameter=0;}
 else if(c.type==CommandType::SetMacroValue && c.step<8 && c.scalar>=0 && c.scalar<=1){p.target=GestureTarget::Macro;p.parameter=c.step;}
 else return;
 auto& g=project_->gesture;if(p.tick>=g.ticks)return;if(g.count && g.points[g.count-1].tick==p.tick && g.points[g.count-1].target==p.target && g.points[g.count-1].track==p.track && g.points[g.count-1].pattern==p.pattern && g.points[g.count-1].parameter==p.parameter)g.points[g.count-1]=p;
 else if(g.count<128)g.points[g.count++]=p;else {gesture_recording_=false;event(EngineEventType::GestureState,0,4);return;}
 event(EngineEventType::GesturePoint,p.track,p.pattern,uint8_t(p.target),p.parameter,p.value,p.tick);
}
void Engine::gesture_tick(){
 if(!playing_ || (!gesture_recording_ && !gesture_playing_)){return;}const auto& g=project_->gesture;uint64_t unit=uint64_t(rate_)*60;
 if(gesture_playing_){unsigned tick=unsigned(gesture_phase_/unit);bool changed=false;while(gesture_cursor_<g.count && g.points[gesture_cursor_].tick<=tick){gesture_overlay_.apply(g.points[gesture_cursor_++]);changed=true;}if(changed)control_refresh_mask_=0xffff;}
 gesture_phase_+=uint64_t(tempo_eff_)*96;if(gesture_phase_>=unit*g.ticks){gesture_phase_-=unit*g.ticks;gesture_cursor_=0;if(gesture_recording_){gesture_recording_=false;event(EngineEventType::GestureState,0,0);}}
}
void Engine::release_local_midi(unsigned pad){if(pad>=16)return;for(auto& n:local_midi_[pad])if(n.held){n.releasing=true;if(midi(uint8_t(0x80|n.channel),n.note,0))n.held=false;}}
void Engine::release_local(){
 for(unsigned pad=0;pad<16;++pad){release_local_midi(pad);replace_repeat_pad(pad);for(unsigned t=0;t<16;++t)release_midi_channel(t,uint16_t(256+pad),false);}
}
}
