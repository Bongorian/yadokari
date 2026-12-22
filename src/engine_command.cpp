#include "audio_render_slot.h"
#include "drum_gm.h"
#include "engine.h"
#include "block_edit.h"
#include "alloc_policy.h"
#include "pcm_output.h"
#include "note_transform.h"
#include "instrument_math.h"
#include <math.h>
namespace groove {
void Engine::command(const CommandState& incoming,const SoundState* payload) {
 prepared_attacks_=0;
 va_candidates_dirty_=true;
 // Only the asynchronous bundle worker can hold an older checkpoint.
 if(bundle_helper_){
  for(auto& v:voices_)++v.voice_epoch;
  for(auto& p:poly_voices_)++p.voice.voice_epoch;
 }
 if(multitimbral_ && incoming.type==CommandType::MidiInput && incoming.value<0xf0 && incoming.parameter<16 && incoming.track!=(incoming.value&15)){CommandState routed=incoming;routed.track=uint8_t(incoming.value&15);command(routed,payload);return;}
 const CommandState& c=incoming;
 if(c.type==CommandType::Start && c.value==kStartSongStems){
  if(!stems_.accept_audio(c.frames))return;
  if(playing_ || multitimbral_ || external_clock_ || !project_->song.enabled || !project_->song.length ||
     scene_take_.active()){stems_.interrupt();return;}
  stem_start_pending_=true;
 }else if(c.type==CommandType::Start || c.type==CommandType::Stop || c.type==CommandType::ApplySnapshot ||
          (c.type==CommandType::SceneTakeControl && c.step==0) ||
          c.type==CommandType::SetMultitimbral || c.type==CommandType::SetExternalClock || c.type==CommandType::SeekSong || c.type==CommandType::Continue || c.type==CommandType::SetSong || c.type==CommandType::SetSongFlag || c.type==CommandType::SetSongSection){
  if(stem_start_pending_ || stems_.running())stems_.interrupt();
  stem_start_pending_=false;
 }
 if(multitimbral_ && (c.type==CommandType::Start || c.type==CommandType::Continue || c.type==CommandType::StartCountIn)){event(EngineEventType::Transport,0,0);return;}

 // Any edit/transport transaction restores the real instance first. Notes may
 // play the audition; stale completion cannot overwrite a later edit or load.
 const unsigned midi_kind=c.value&0xf0;
 if(c.type!=CommandType::PreviewPreset && c.type!=CommandType::Trigger && c.type!=CommandType::NoteOff && !(c.type==CommandType::MidiInput && (midi_kind==0x80 || midi_kind==0x90 || c.value==0xf8 || c.value==0xfe)))stop_preset_preview();

 const auto& command_sound=payload?*payload:*sound_command_consumer_;
 if(c.track>=16) return;
 gesture_capture(c);
 // O-10: any command that can change what resolve_parameter sees
 // for MIDI CC/NRPN ids bumps the generation; refresh_cc skips
 // its scan while the generation and the dynamic inputs (locks,
 // cell, morph position, control-all, pattern, channel, program)
 // are all unchanged. The list is deliberately generous.
 if(scene_take_.active()){
  if(c.type==CommandType::Stop || c.type==CommandType::Panic || (c.type==CommandType::Start && scene_take_.state()!=SceneTake::Armed))scene_take_.fail(SceneTake::Interrupted);
  if(c.type==CommandType::SetSong || c.type==CommandType::SetSongFlag || c.type==CommandType::SetSongSection)scene_take_.fail(SceneTake::Unsupported);
 }
 switch(c.type){case CommandType::ApplyBlockEdit:case CommandType::ApplySnapshot:case CommandType::ApplyPattern:case CommandType::SetSound:case CommandType::RegisterPreset:++sound_payload_epoch_;sound_payload_plan_dirty_=true;break;case CommandType::Start:case CommandType::Stop:case CommandType::Continue:case CommandType::SetSongFlag:case CommandType::SetSong:case CommandType::SetSongSection:case CommandType::SetScene:case CommandType::SetChain:case CommandType::SetSoundOverride:case CommandType::LaunchClip:case CommandType::LaunchScene:case CommandType::StopClip:sound_payload_plan_dirty_=true;break;default:break;}
 switch(c.type){case CommandType::SetEngineParameter:case CommandType::SetParameter:case CommandType::SetAutomation:case CommandType::SetMacroValue:case CommandType::SetMacroRoute:case CommandType::ResetLive:case CommandType::StoreMorph:case CommandType::SetMorph:case CommandType::SetMorphEnabled:case CommandType::SetMorphSet:case CommandType::ApplyBlockEdit:case CommandType::ApplySnapshot:case CommandType::ApplyPattern:case CommandType::SetSound:case CommandType::RegisterPreset:case CommandType::ApplySound:case CommandType::SetStepLock:case CommandType::ClearStepLock:case CommandType::SetSoundLock:case CommandType::GestureRecord:case CommandType::GesturePlay:case CommandType::GestureClear:case CommandType::SetMidiChannel:case CommandType::SetNrpnConfig:case CommandType::SetChain:case CommandType::LaunchClip:case CommandType::LaunchScene:case CommandType::SetScene:case CommandType::SetSongSection:case CommandType::SetSongFlag:case CommandType::SetSong:case CommandType::SetGrooveSnapshot:case CommandType::SetRecordedStep:case CommandType::SetStep:case CommandType::SetKitPad:case CommandType::SetKitStep:case CommandType::BindSample:case CommandType::SetSample:case CommandType::SetSampleEdit:case CommandType::SetCreative:case CommandType::SetAdvanced:case CommandType::ResendMidiState:++cc_generation_;break;default:break;}
 auto& state=edit_track(c);const auto previous_engine=state.instrument;
 switch(c.type) {
  case CommandType::SetKitPad:command_set_kit_pad(c,state);break;
  case CommandType::SetKitSolo:if(state.instrument==Instrument::DrumKit){state.kit.solo_mask=c.value;if(true && c.value){for(unsigned pad=0;pad<16;++pad)if(!(c.value&(1u<<pad))){kit_repeat_[c.track][pad].remaining=0;kit_early_[c.track][pad].remaining=0;}kit_early_pads_[c.track]&=c.value;if(!kit_early_pads_[c.track])kit_early_tracks_&=uint16_t(~(1u<<c.track));kit_repeat_pads_[c.track]&=c.value;if(!kit_repeat_pads_[c.track])kit_repeat_tracks_&=uint16_t(~(1u<<c.track));for(auto& voice:poly_voices_)if(voice.owner==c.track && voice.voice.kit_pad<16 && !(c.value&(1u<<voice.voice.kit_pad))){release_poly(voice);voice.voice.sampler.release();}}}break;
  case CommandType::SetKitStep:if(c.parameter<16 && state.instrument==Instrument::DrumKit){const auto& s=c.kit_step;if(valid_kit_fx_locks(s) && s.enabled<=1 && s.velocity<=127 && s.probability<=100 && s.ratchet>=1 && s.ratchet<=8 && (s.sample_lock<kSampleAssets || s.sample_lock==255) && (s.filter_lock<=127 || s.filter_lock==255) && (s.level_lock<=127 || s.level_lock==255) && (s.delay_lock<=127 || s.delay_lock==255) && (s.reverb_lock<=127 || s.reverb_lock==255) && s.reverse_lock<=2 && s.pitch_lock>=-48 && s.pitch_lock<=48 && s.microtiming>=-48 && s.microtiming<=48){state.kit.steps[c.parameter][c.step]=s;if(&state==&track(c.track) && playing_ && runtime_[c.track].position==c.step)plan_kit_early_pad(c.track,c.parameter);}}break;
  case CommandType::SetInputGain:input_gain_target_=powf(10,float(int(c.value)-24)/20);if(tuner_source_!=c.step){tuner_source_=c.step;tuner_write_=tuner_div_=0;tuner_sum_=0;for(auto& v:tuner_ring_)v=0;}break;
  case CommandType::ReleaseLocal:release_local();break;
  case CommandType::LocalPad:command_local_pad(c,state);break;
  case CommandType::SetMultitimbral:
   if(c.value<=1){command({CommandType::Stop,0,1,0});note_record_armed_=false;multitimbral_=c.value!=0;for(auto& cable:module_bank_)for(auto& channel:cable)channel[0]=channel[1]=0;for(unsigned t=0;t<16;++t){module_slot_[t]=kNoPreset;module_reason_[t]=0;}external_clock_estimator_.reset();}break;
  case CommandType::Trigger:command_trigger(c,state);break;
  case CommandType::ArmNoteRecord:if(!c.value){finish_recorded_all(true);event(EngineEventType::RecordStopped,0,0);}else{if(!note_record_armed_){++recording_take_;if(!recording_take_)++recording_take_;}note_record_track_=c.track;for(auto& stamp:record_erased_[c.track])stamp=0;}note_record_armed_=c.value!=0;break;
  case CommandType::SetNoteInputQuantize:if(c.value<=1)project_->ui.note_quantized=c.value!=0;break;
  case CommandType::SetClickSettings:if(c.value<8){project_->ui.metronome=c.value&1;project_->ui.count_in=c.value&2;project_->ui.click_main=c.value&4;}break;
  case CommandType::SetNoteReplace:if(c.value<=1){project_->ui.note_replace=c.value!=0;if(c.value)for(auto& stamp:record_erased_[note_record_track_])stamp=0;}break;
  case CommandType::SetRecordedStep:if(valid_step(c.recorded_step))state.steps[c.step]=c.recorded_step;break;
  case CommandType::SetStepAttributes:if(c.value<=3){state.steps[c.step].attributes=uint8_t(c.value);}break;
  case CommandType::SetStep: state.steps[c.step].enabled=c.value!=0; break;
  case CommandType::SetLength: if(c.value>=1 && c.value<=kSteps) { state.length=c.value; if(&state==&track(c.track)) reset_track(c.track,false); } break;
  case CommandType::SetTempo: set_tempo(c.value); break;
  case CommandType::RecallMix:{
   const auto* mix=live_mixes_.peek_front();
   if(!mix)break;
   const auto muted=[&](unsigned t){return audio_muted(t) || (audio_has_solo() && !audio_solo_track(t));};
   uint16_t silent=0;
   for(unsigned t=0;t<kTracks;++t)if(muted(t))silent|=uint16_t(1u<<t);
   mix->apply(*project_);
   live_mixes_.pop_advance();
   for(unsigned t=0;t<kTracks;++t)if(!(silent&(1u<<t)) && muted(t)){
    runtime_[t].retriggers=0;
    if(!(audio_lane_mask_&(1u<<t)))note_off(t);
   }
   arrangement_dirty_=true;
   ++cc_generation_;
   // Reuse the bounded macro refresh and existing strip smoothers.
   control_refresh_mask_=0xffff;
   refresh_effects();
   break;
  }
  case CommandType::SetMute:arrangement_dirty_=true;if(song_snapshot_ && (c.parameter!=1 || c.pattern==runtime_[c.track].pattern))set_track_mixer_flag(song_mute_mask_,c.track,c.value!=0); if(c.parameter==1){if(c.pattern<kPatterns)set_track_mixer_flag(project_->patterns[c.pattern].mute_mask,c.track,c.value!=0);}else set_track_mixer_flag(project_->muted_tracks,c.track,c.value!=0);if(audio_muted(c.track) && !(audio_lane_mask_&(1u<<c.track))){runtime_[c.track].retriggers=0;note_off(c.track);}break;
  case CommandType::SetSolo:arrangement_dirty_=true;if(song_snapshot_)set_track_mixer_flag(snapshot_solo_,c.track,c.value!=0); set_track_mixer_flag(project_->solo_tracks,c.track,c.value!=0);{bool solo=audio_has_solo();if(solo)for(unsigned i=0;i<16;++i)if(!audio_solo_track(i)){runtime_[i].retriggers=0;note_off(i);}}break;
  case CommandType::SetInstrument:command_set_instrument(c,state);break;
  case CommandType::SetProbability: if(c.value<=100) state.steps[c.step].probability=uint8_t(c.value); break;
  case CommandType::SetVelocity: if(c.value<128) state.steps[c.step].velocity=uint8_t(c.value); break;
  case CommandType::SetAudioLane:command_set_audio_lane(c);break;
  case CommandType::BindSample: if(c.value<kSampleAssets){bind_sample(c.value,c.sample);if(c.parameter==1)project_->assets[c.value].metadata=c.metadata;}break;
  case CommandType::SetSample:command_set_sample(c,state);break;
  case CommandType::RestoreSampleAssignment:if(c.value<kSampleAssets && c.step<unsigned(Instrument::Unknown) && engine_rate_supported(Instrument(c.step),rate_)){retire_sampler_source(c.track);state.sample_slot=uint8_t(c.value);state.instrument=Instrument(c.step);}break;
  case CommandType::SetNote: if(c.value<128) state.root_note=uint8_t(c.value); break;
  case CommandType::SetEngineParameter:if(edit_engine_parameter(*project_,state,c.track,c.parameter,c.scalar,c.step,c.scalar2,c.scalar3))refresh_parameters(c.track);break;
  case CommandType::SetDx7Bank: if(plaits_ && c.value<3){for(unsigned t=0;t<16;++t)plaits_[t].set_dx7_bank(c.value,c.bank);if(poly_plaits_)for(unsigned i=0;i<kSharedVoiceCapacity;++i)poly_plaits_[i].set_dx7_bank(c.value,c.bank);}break;
  case CommandType::SetParameter:command_set_parameter(c,state);break;
  case CommandType::StoreMorph: if(c.value<2 && __atomic_load_n(&morph_stage_pending_[c.value],__ATOMIC_ACQUIRE)){
   auto* destination=c.value?project_->morph_b:project_->morph_a;
   for(unsigned t=0;t<kTracks;++t)destination[t]=morph_staging_[c.value][t];
   __atomic_store_n(&morph_stage_pending_[c.value],0,__ATOMIC_RELEASE);
  }break;
  case CommandType::ClearStepLock: if(c.value<kLocks) state.steps[c.step].locks[c.value].enabled=false; break;
  case CommandType::SetStepLock: if(c.value<kLocks && (valid_target(c.parameter,c.scalar) || valid_step_sample_lock(c.parameter,c.scalar) || (c.parameter>=128 && c.parameter<256 && c.scalar>=0 && c.scalar<=127))) state.steps[c.step].locks[c.value]={c.parameter,c.scalar,true}; break;
  case CommandType::SetCondition: if(c.value<=unsigned(TrigCondition::Cycle)) state.steps[c.step].condition=TrigCondition(c.value); break;
  case CommandType::SetSoundLock: if(c.value<kPresetSlots || c.value==kNoPreset) state.steps[c.step].sound=c.value; break;
  case CommandType::SetRatchet: if(c.value>=1 && c.value<=8) state.steps[c.step].ratchet=uint8_t(c.value); break;
  case CommandType::SetGate:if(c.value>=1 && c.value<=384)state.steps[c.step].gate=c.value;break;
  case CommandType::SetCycle:if(c.value>=1 && c.value<=16 && c.parameter<c.value){state.steps[c.step].cycle_every=uint8_t(c.value);state.steps[c.step].cycle_phase=uint8_t(c.parameter);state.steps[c.step].condition=c.scalar>=1 && c.scalar<=6?TrigCondition(unsigned(c.scalar)-1):TrigCondition::Cycle;}break;
  case CommandType::SetSampleRegion:if(c.value>=1 && c.value<=64 && c.step<c.value && c.parameter<=3){state.sample_slices=uint8_t(c.value);state.sample_slice=c.step;state.sample_loop=c.parameter&1;state.sample_reverse=c.parameter&2;if(state.sample_loop)state.sample_edit.mode=SampleMode::Loop;else if(state.sample_edit.mode==SampleMode::Loop)state.sample_edit.mode=SampleMode::OneShot;}break;
  case CommandType::SetMicrotiming: if(c.scalar>=-192 && c.scalar<=192){state.steps[c.step].microtiming=int16_t(c.scalar);if(&state==&track(c.track) && runtime_[c.track].position==c.step)update_timing(c.track);} break;
  case CommandType::SetDirection: if(c.value<=2) state.direction=PlaybackDirection(c.value); break;
  case CommandType::SetSpeed: if(c.value>=1 && c.value<=8 && c.step>=1 && c.step<=8) { state.speed_num=uint8_t(c.value); state.speed_den=c.step; } break;
  case CommandType::SetTranspose: if(c.scalar>=-48 && c.scalar<=48)state.transpose=int8_t(c.scalar);break;
  case CommandType::SetScale: if(c.value && c.value<=0x0fff && c.step<12){state.scale_mask=c.value;state.scale_root=c.step;}break;
  case CommandType::SetVelocityScale: if(c.scalar>=0 && c.scalar<=2)state.velocity_scale=c.scalar;break;
  case CommandType::SetExternalClock: external_clock_=project_->midi_clock_slave=c.value!=0;external_clock_estimator_.reset();external_tempo_pending_=false;tempo_q16_=uint32_t(bpm_)<<16;slave_last_applied_q16_=tempo_q16_;slave_integrator_q32_=0;slave_base_valid_=false;slave_have_tick_=false;slave_anchored_=false;slave_locked_=false;for(unsigned t=0;t<16;++t)update_timing(t);if(external_clock_ && counting_){counting_=false;click_remaining_=0;event(EngineEventType::CountInState,0,0,1);}break;
  case CommandType::MidiInput:command_midi_input(c,state);break;
  case CommandType::SetFill: fill_=c.value!=0; break;
  case CommandType::SetNoteRepeat:if(c.value<=2 && c.step<8){repeat_mode_=uint8_t(c.value);if(!repeat_mode_)clear_latched_notes();repeat_rate_=project_->ui.repeat_rate=c.step;repeat_phase_=0;repeat_index_=0;repeat_random_=project_->random_seed^0x41c6ce57u;if(!repeat_random_)repeat_random_=1;}break;
  case CommandType::SeekSong:seek_song(c.value,true);break;
  case CommandType::SetTrackArp:if(c.value<=4 && c.step<=3 && c.parameter>=1 && c.parameter<=4){state.arp_mode=uint8_t(c.value);state.arp_rate=c.step;state.arp_octaves=uint8_t(c.parameter);}break;
  case CommandType::SetRepeatLatch:repeat_latch_=c.value!=0;if(!repeat_latch_)clear_latched_notes();break;
  case CommandType::SetChordConfig:if(c.value<kChordShapes && c.parameter<=3){project_->ui.chord_shape=uint8_t(c.value);project_->ui.chord_inversion=uint8_t(c.parameter);}break;
  case CommandType::SetRepeatConfig:if(c.step<4 && c.parameter>=1 && c.parameter<=4 && c.value>=10 && c.value<=100){project_->ui.arp_direction=c.step;project_->ui.arp_octaves=uint8_t(c.parameter);project_->ui.repeat_gate=uint8_t(c.value);repeat_index_=0;}break;
  case CommandType::SetMorph: if(c.scalar>=0 && c.scalar<=1) { project_->morph_position=c.scalar; control_refresh_mask_=0xffff; } break;
  case CommandType::SetMorphEnabled: project_->morph_enabled=c.value!=0; control_refresh_mask_=0xffff; break;
  case CommandType::SetMorphSet: if(c.value<4 && project_->morph_set!=c.value){ morph_swap_sets(*project_,c.value); control_refresh_mask_=0xffff; } break;
  case CommandType::CaptureRetro:capture_retro(c.value!=0);break;
  case CommandType::LaunchClip: if(c.value<kPatterns){pending_scene_=-1;pending_pattern_[c.track]=-1;pending_stop_&=uint16_t(~(1u<<c.track));if(c.step==0 || !playing_) launch_clip(c.track,c.value,true); else { pending_pattern_[c.track]=int8_t(c.value); pending_stop_&=uint16_t(~(1u<<c.track)); } } break;
  case CommandType::StopClip:pending_scene_=-1;pending_pattern_[c.track]=-1;pending_stop_&=uint16_t(~(1u<<c.track));if(c.step==0 || !playing_) launch_clip(c.track,runtime_[c.track].pattern,false); else { pending_stop_|=uint16_t(1u<<c.track); pending_pattern_[c.track]=-1; } break;
  case CommandType::LaunchScene:
   if(c.step==2){if(pending_scene_==int(c.value))pending_scene_=-1;break;}
   if(c.value<kScenes){
    pending_scene_=-1;pending_stop_=0;
    for(auto& pending:pending_pattern_)pending=-1;
    pending_glide_=c.parameter<=3?c.parameter:0;
    scene_bars_=c.frames<=16?uint8_t(c.frames):0;scene_arm_=uint16_t(c.pattern_revision);
    if(c.step==0 || !playing_)launch_scene(c.value,true);
    else pending_scene_=int8_t(c.value);
   }break;
  case CommandType::AppendChain:if(c.value<16 && project_->chain.length<16)project_->chain.scenes[project_->chain.length++]=uint8_t(c.value);break;
  case CommandType::ClearChain:reset_scene_chain(project_->chain);chain_armed_=true;event(EngineEventType::ChainFollowChanged,0,project_->chain.enabled);break;
  case CommandType::SetChainEnabled:project_->chain.enabled=c.value!=0;chain_armed_=true;event(EngineEventType::ChainFollowChanged,0,project_->chain.enabled);chain_bars_=chain_position_=0;break;
  case CommandType::SetGrooveSnapshot:if(valid_groove(c.groove))state.groove=c.groove;break;
  case CommandType::SetAdvanced: if(c.parameter<=unsigned(AdvancedGroup::Lane) && c.scalar>=-96 && c.scalar<=384)set_advanced(state,AdvancedGroup(c.parameter),c.value,int(c.scalar),c.step);break;
  case CommandType::SetFollow:if(c.value<=2 && c.step<=100){project_->chain.mode=FollowMode(c.value);project_->chain.probability=c.step;}break;
  case CommandType::SetChainBars:if(c.value>=1 && c.value<=16){project_->chain.bars=uint8_t(c.value);if(chain_bars_>=c.value)chain_bars_=uint8_t(c.value-1);}break;
  case CommandType::SetStutter: if(c.step==2 || c.step==4 || c.step==8 || c.step==16)stutter_subdivision_=c.step;stutter_=c.value!=0; break;
  case CommandType::SetPerformanceFx:if(c.value<=unsigned(PerformanceFx::PitchRise) && c.scalar>=0 && c.scalar<=1 && c.parameter<=2 && c.step<=1){
   performance_fx_.set_return_tail(c.step==0);
   const auto mode=PerformanceFx(c.value);
   if(mode==PerformanceFx::Off || !playing_ || !c.parameter || mode==performance_fx_manual_mode_){performance_fx_quantize_pending_=0;performance_fx_manual_mode_=mode;performance_fx_manual_amount_=c.scalar;performance_fx_applied_=mode==PerformanceFx::Off?performance_fx_auto_mode_:mode;performance_fx_.set(performance_fx_applied_,mode==PerformanceFx::Off?performance_fx_auto_amount_:c.scalar);}
   else {performance_fx_pending_mode_=mode;performance_fx_pending_amount_=c.scalar;performance_fx_quantize_pending_=uint8_t(c.parameter);}
  }break;
  case CommandType::SetDelayMix: if(c.scalar>=0 && c.scalar<=1) project_->effects.delay_mix=c.scalar; break;
  case CommandType::SetDelayFeedback: if(c.scalar>=0 && c.scalar<=0.95f) project_->effects.delay_feedback=c.scalar; break;
  case CommandType::SetDelayTime: if(c.value>=1 && c.value<=1000) project_->effects.delay_ms=c.value; break;
  case CommandType::StartLiveRecord:if(__atomic_load_n(&live_record_state_,__ATOMIC_ACQUIRE)==1){__atomic_store_n(&live_record_highwater_,0,__ATOMIC_RELEASE);live_record_source_=c.step<=kCaptureMax?c.step:project_->routing.capture_bus;live_record_input_drops_=input_audio_dropped();live_record_remaining_=c.frames;live_record_bounded_=c.frames!=0;live_record_bars_=uint8_t(c.parameter);live_record_restart_track_=c.pattern<kPatterns?c.track:255;live_record_restart_pattern_=c.pattern;if((live_record_restart_track_<16 || live_record_bars_) && !playing_){__atomic_store_n(&live_record_failed_,1,__ATOMIC_RELEASE);__atomic_store_n(&live_record_state_,3,__ATOMIC_RELEASE);}else __atomic_store_n(&live_record_state_,c.value && playing_?4:2,__ATOMIC_RELEASE);}break;
  case CommandType::StopLiveRecord:{unsigned state=__atomic_load_n(&live_record_state_,__ATOMIC_ACQUIRE);if(state==4 || state==1)__atomic_store_n(&live_record_state_,3,__ATOMIC_RELEASE);else if(state==2 || state==5)__atomic_store_n(&live_record_state_,c.value && playing_?5:3,__ATOMIC_RELEASE);break;}
  case CommandType::RequestCapture: break; // serviced at callback entry, after command ordering
  case CommandType::ApplySnapshot:command_apply_snapshot();break;
  case CommandType::NoteOff:command_note_off(c,state);break;
  case CommandType::SetClipFollow:if(valid_clip_follow(c.clip_follow))state.clip_follow=c.clip_follow;break;
  case CommandType::SceneTakeControl:if(c.step==0){if(scene_take_.arm())scene_take_live_arm_=playing_;}else if(c.step==1)scene_take_.finish();else scene_take_.fail(SceneTake::Interrupted);break;
  case CommandType::Continue:command_continue(c);break;
  case CommandType::StartCountIn:if(!playing_ && !external_clock_){counting_=true;count_phase_=0;count_beat_=1;start_click(true);event(EngineEventType::CountInState,0,1);}break;
  case CommandType::Start:command_start(c);break;
  case CommandType::Stop:command_stop(c);break;
  case CommandType::SetControlAll:if(c.scalar>=-1 && c.scalar<=1 && (!c.value || valid_target_address(c.parameter))){control_all_=c.value!=0;if(c.value)control_all_id_=c.parameter;control_all_delta_=c.scalar;control_refresh_mask_=0xffff;}break;
  case CommandType::SetNrpnConfig:if(c.step<4 && c.parameter<=16383 && c.value<=1 && (c.scalar==0 || c.scalar==1) && !(c.value && c.scalar==1 && c.parameter==16383)){state.nrpn[c.step].number=c.parameter;state.nrpn[c.step].enabled=c.value!=0;state.nrpn[c.step].registered=c.scalar==1;{runtime_[c.track].nrpn_sent[c.step]=65535;refresh_parameters(c.track);}}break;
  case CommandType::StripExpression:{auto& r=runtime_[c.track];
   if(c.step==1){r.strip_pitch_active=c.value!=0;r.strip_pitch=c.value?int16_t(int(c.value)-8192):0;}
   else if(c.step==2){r.strip_mod_active=c.value!=0;r.strip_mod=c.value?float(c.value-1)/16382:0;r.cc_dirty=true;refresh_cc(c.track);}
   else {r.strip_pitch_active=r.strip_mod_active=false;r.strip_pitch=0;r.strip_mod=0;r.cc_dirty=true;refresh_cc(c.track);}
   if(!refresh_expression(c.track))expression_resend_mask_|=uint16_t(1u<<c.track);
  }break;
  case CommandType::SendMidiCC:if(c.step<128 && c.value<128){midi(uint8_t(0xb0|state.midi_channel),c.step,uint8_t(c.value));}break;
  case CommandType::ApplyBlockEdit:command_apply_block_edit(c);break;
  case CommandType::ApplyPattern:command_apply_pattern(c);break;
  case CommandType::SetAutomation:if(c.step<2 && valid_automation(c.automation)){state.automation[c.step]=c.automation;if(&state==&track(c.track))refresh_parameters(c.track);}break;
  case CommandType::SetMacroValue:if(c.step<8 && c.scalar>=0 && c.scalar<=1){project_->macros[c.step].value=c.scalar;project_->macros[c.step].active=c.value!=0;control_refresh_mask_=0xffff;}break;
  case CommandType::SetMacroRoute:if(c.step<8 && c.value<kMacroRoutes && (!c.route.enabled || macro_target_allowed(c.route.parameter)) && c.route.tracks && unsigned(c.route.curve)<=unsigned(MacroCurve::Smooth) && unsigned(c.route.source)<=unsigned(ModSource::Velocity) && valid_target_layer(c.route.parameter,c.route.mode,c.route.low) && valid_target_layer(c.route.parameter,c.route.mode,c.route.high)){project_->macros[c.step].routes[c.value]=c.route;control_refresh_mask_=0xffff;}break;
  case CommandType::ResetLive:command_reset_live();break;
  case CommandType::ResendMidiState:for(unsigned t=0;t<16;++t){auto& r=runtime_[t];r.program_sent=255;for(auto& value:r.cc_sent)value=255;for(auto& value:r.nrpn_sent)value=65535;r.expression_sent_bend=65535;r.expression_sent_pressure=255;refresh_cc(t);if(!refresh_expression(t))expression_resend_mask_|=uint16_t(1u<<t);else expression_resend_mask_&=uint16_t(~(1u<<t));}break;
  case CommandType::ResendMidiTransport:transport_resend_=true;break;
  case CommandType::SetChain:{if(valid_scene_chain(c.chain)){bool restart=project_->chain.enabled!=c.chain.enabled || !project_->chain.length || chain_position_>=c.chain.length;project_->chain=c.chain;event(EngineEventType::ChainFollowChanged,0,project_->chain.enabled);if(restart){chain_armed_=true;chain_bars_=chain_position_=0;}}}break;
  case CommandType::SetSongFlag:{
   auto& song=project_->song;
   if(!c.step){song.loop=c.value!=0;break;}
   song.enabled=c.value!=0;
   if(!song.enabled){song_snapshot_=false;song_mute_mask_=0;song_transpose_=0;}
   else if(playing_ && !song_armed_ && !song_finished_ && song_section_<song.length){
    const auto& section=song.sections[song_section_];
    song_snapshot_=section.ticks!=0;song_mute_mask_=section.mute_mask;song_transpose_=section.transpose;
   }
   break;
  }
  case CommandType::SetScene:
   if(c.step==1){
    if(c.value<kScenes && c.track<kTracks && (!c.parameter || c.scene_tone.valid())){
     if(scene_blend_.slot==c.value)blend_scene(kScenes,0,0,0);
     project_->scene_banks[c.value].set(c.track,c.parameter!=0,c.scene_tone);
    }
    break;
   }
   if(c.step==2){
    if(c.value<=kScenes && c.frames<=16 && c.scalar>=0 && c.scalar<=1)
     blend_scene(c.value,c.parameter,c.frames,c.scalar);
    break;
   }
   if(c.value<16){bool valid=true;for(auto pattern:c.scene.pattern_for_track)if(pattern>=16)valid=false;if(valid)project_->scenes[c.value]=c.scene;}break;   case CommandType::SetSongSection:if(c.value<32 && valid_song_section(c.song_section))project_->song.sections[c.value]=c.song_section;break;   case CommandType::SetSong:if(valid_song(c.song_state)){
   project_->song=c.song_state;
   if(c.step==1 && scene_take_.state()==SceneTake::Ready){
    song_armed_=false;scene_take_.acknowledge();break;
   }
   if(!c.song_state.enabled){song_snapshot_=false;song_mute_mask_=0;song_transpose_=0;}if(playing_ && c.song_state.enabled && c.song_state.length){song_armed_=true;song_finished_=false;}}break;
  case CommandType::SetSoundOverride:if(c.value<kPresetSlots || c.value==kNoPreset)state.sound_override=c.value;break;
  case CommandType::InstallTwin:command_install_twin();break;
  case CommandType::ToggleTwin:command_toggle_twin(c);break;
  case CommandType::SetSound:command_set_sound(c,command_sound);break;
  case CommandType::RegisterPreset:command_register_preset(c,state,command_sound);break;
  case CommandType::ApplySound:command_apply_sound(c,state,command_sound);break;
  case CommandType::StartMidiCapture:if(!midi_capture_active_ && c.value<=1){for(auto& voice:voices_)voice.capture_note=false;for(auto& poly:poly_voices_)poly.voice.capture_note=false;for(unsigned t=0;t<16;++t){capture_bend_[t]=65535;capture_pressure_[t]=255;}midi_capture_internal_=c.value==1;MidiEvent marker{sample_count_,0,0,{0,0,0}};if(midi_capture_events_->push({marker,1}))midi_capture_active_=true;else __atomic_store_n(&midi_capture_failed_,1,__ATOMIC_RELEASE);}break;
  case CommandType::StopMidiCapture:if(midi_capture_active_){MidiEvent marker{sample_count_,0,0,{0,0,0}};midi_capture_active_=false;if(!midi_capture_events_->push({marker,2}))__atomic_store_n(&midi_capture_failed_,1,__ATOMIC_RELEASE);}break;
  case CommandType::SetMidiInputRoute:if(c.step<16 && c.value<=16)project_->midi_input_route[c.step]=uint8_t(c.value);break;
  case CommandType::SetMidiProgram:if(c.value<=128){state.midi_program=uint8_t(c.value);refresh_cc(c.track);}break;
  case CommandType::SetMidiChannel:if(c.value<16){note_off(c.track);state.midi_channel=uint8_t(c.value);for(auto& held:runtime_[c.track].cc_held)held=false;refresh_parameters(c.track);}break;
  case CommandType::SetSwing:if(c.value<=100)project_->patterns[c.pattern<16?c.pattern:runtime_[c.track].pattern].swing=uint8_t(c.value);break;
  case CommandType::SetStepNote:if(c.value<128)state.steps[c.step].note=uint8_t(c.value);break;
  case CommandType::SetStepChord:if(c.parameter<kChordTones && (c.value<128 || c.value==255))state.steps[c.step].chord[c.parameter]=uint8_t(c.value);break;
  case CommandType::SetSampleEdit:if(valid_sample_edit(c.sample_edit) && (c.parameter!=1 || (c.value>=1 && c.value<=64 && c.step<c.value))){state.sample_edit=c.sample_edit;state.sample_loop=c.sample_edit.mode==SampleMode::Loop;if(c.parameter==1){state.sample_slice=c.step;state.sample_slices=uint8_t(c.value);}}break;
  case CommandType::SetRouting:if(valid_routing(c.routing)){if(c.routing.capture_bus!=project_->routing.capture_bus)captures_[capture_active_].reset();project_->routing=c.routing;output_gains_.set(c.routing,rate_/500);}break;
  case CommandType::SetTrackBus:if(c.value<=3)state.output_bus=uint8_t(c.value);break;
  case CommandType::SetTrackSendMode:if(c.value<=3)state.send_prefader=uint8_t(c.value);break;
  case CommandType::PreviewPreset:start_preset_preview(c);break;
  case CommandType::PreviewSample:preview_ticket_=c.frames&0x7fffffffu;if(c.parameter==1)preview_.start_edit(c.sample,rate_,1,false,c.value!=0,c.sample_edit);else preview_.start(c.sample,rate_,1,false);__atomic_store_n(&preview_state_,(preview_ticket_<<1)|unsigned(preview_.active()),__ATOMIC_RELEASE);break;
  case CommandType::SetAssetPlayback:if(c.value<64 && c.metadata.root<128 && c.metadata.bpm<=300){project_->assets[c.value].metadata.root=c.metadata.root;project_->assets[c.value].metadata.bpm=c.metadata.bpm;}break;
  case CommandType::SetAssetFavorite:if(c.value<64)project_->assets[c.value].metadata.favorite=c.step!=0;break;
  case CommandType::DiagnosticTone:diagnostic_remaining_=c.value?rate_:0;diagnostic_gain_=c.value==2?0.02f:0.05f;break;
  case CommandType::StopPreview:preview_.release();break;
  case CommandType::SetSampleSlot:if(c.value<64){if(state.sample_slot!=c.value)retire_sampler_source(c.track);state.sample_slot=uint8_t(c.value);}break;
  case CommandType::SetCreative:if(valid_creative(c.creative)){state.creative=c.creative;
   auto& voice=voices_[c.track];
   if(voice.instrument>=unsigned(Instrument::WaveSequence) && voice.instrument<=unsigned(Instrument::SpectralFreeze))voice.creative_state=c.creative;}break;
  case CommandType::SetMutation:if(c.frames && c.value<=100 && c.parameter<=1){state.mutation={c.frames,uint8_t(c.value),c.parameter!=0};if(&state==&track(c.track))update_timing(c.track);}break;
  case CommandType::SetTuning:if(c.step<12 && c.scalar>=-100 && c.scalar<=100)project_->tuning[c.step]=c.scalar;break;
  case CommandType::GestureRecord:gesture_overlay_.clear();gesture_recording_=c.value!=0;gesture_playing_=false;gesture_phase_=0;gesture_cursor_=0;if(gesture_recording_){project_->gesture.count=0;if(c.parameter>=96 && c.parameter<=1536)project_->gesture.ticks=c.parameter;}event(EngineEventType::GestureState,0,uint8_t(gesture_recording_),0,project_->gesture.ticks);control_refresh_mask_=0xffff;break;
  case CommandType::GesturePlay:gesture_overlay_.clear();gesture_recording_=false;gesture_playing_=c.value && project_->gesture.count;gesture_phase_=0;gesture_cursor_=0;event(EngineEventType::GestureState,0,uint8_t(gesture_playing_?2:0));control_refresh_mask_=0xffff;break;
  case CommandType::GestureClear:gesture_overlay_.clear();gesture_recording_=gesture_playing_=false;project_->gesture.count=0;event(EngineEventType::GestureState,0,3);control_refresh_mask_=0xffff;break;
  case CommandType::Panic:command_panic();break;
 }
 if((c.type==CommandType::SetStepLock || c.type==CommandType::SetRecordedStep) && c.scalar3==1 &&
    playing_ && runtime_[c.track].playing && c.pattern==runtime_[c.track].pattern && c.step==runtime_[c.track].last_step)
  refresh_parameters_step(c.track,&state.steps[c.step]);
 if(c.type!=CommandType::ApplySnapshot && c.type!=CommandType::ApplyPattern && c.type!=CommandType::PreviewPreset && c.type!=CommandType::ToggleTwin && state.instrument!=previous_engine){reset_track_morph(*project_,c.track);refresh_parameters(c.track);}
 if(c.restore_morph){restore_track_morph(*project_,c.track,*morph_command_consumer_);refresh_parameters(c.track);}
 auto& twin=project_->twins[c.track];if(twin.prepared())twin.active=track(c.track).instrument==Instrument::Sampler && track(c.track).preset_slot==twin.sampled;

}

}
