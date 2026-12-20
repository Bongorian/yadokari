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
  case CommandType::SetKitPad:if(c.step<16 && state.instrument==Instrument::DrumKit && valid_sample_edit(c.kit_pad.edit)){
   auto& pad=state.kit.pads[c.step];KitPadState prior=pad;pad=c.kit_pad;
   bool valid=(pad.sample[0]<kSampleAssets || pad.sample[0]==255) && (pad.sample[1]<kSampleAssets || pad.sample[1]==255) && pad.layer_mode<=3 && pad.velocity_split<=127 && pad.level>=0 && pad.level<=1 && pad.pan>=-1 && pad.pan<=1 && pad.filter>=0 && pad.filter<=1 && pad.delay_send>=0 && pad.delay_send<=1 && pad.reverb_send>=0 && pad.reverb_send<=1 && pad.insert_fx[0]>=0 && pad.insert_fx[0]<kFxCount && pad.insert_fx[0]==float(unsigned(pad.insert_fx[0])) && pad.insert_fx[1]>=0 && pad.insert_fx[1]<=1 && pad.insert_fx[2]>=0 && pad.insert_fx[2]<=1 && pad.insert_fx[3]>=0 && pad.insert_fx[3]<=1;
   if(!valid){pad=prior;break;}if(c.parameter==1 && c.value<kSampleAssets){bind_sample(c.value,c.sample);project_->assets[c.value].metadata=c.metadata;}
   refresh_parameters(c.track);
   if(pad.muted && !prior.muted){kit_early_[c.track][c.step].remaining=0;kit_early_pads_[c.track]&=uint16_t(~(1u<<c.step));if(!kit_early_pads_[c.track])kit_early_tracks_&=uint16_t(~(1u<<c.track));kit_repeat_[c.track][c.step].remaining=0;kit_repeat_pads_[c.track]&=uint16_t(~(1u<<c.step));if(!kit_repeat_pads_[c.track])kit_repeat_tracks_&=uint16_t(~(1u<<c.track));for(auto& voice:poly_voices_)if(voice.owner==c.track && voice.voice.kit_pad==c.step)release_poly(voice,true);}
  }break;
  case CommandType::SetKitSolo:if(state.instrument==Instrument::DrumKit){state.kit.solo_mask=c.value;if(true && c.value){for(unsigned pad=0;pad<16;++pad)if(!(c.value&(1u<<pad))){kit_repeat_[c.track][pad].remaining=0;kit_early_[c.track][pad].remaining=0;}kit_early_pads_[c.track]&=c.value;if(!kit_early_pads_[c.track])kit_early_tracks_&=uint16_t(~(1u<<c.track));kit_repeat_pads_[c.track]&=c.value;if(!kit_repeat_pads_[c.track])kit_repeat_tracks_&=uint16_t(~(1u<<c.track));for(auto& voice:poly_voices_)if(voice.owner==c.track && voice.voice.kit_pad<16 && !(c.value&(1u<<voice.voice.kit_pad))){release_poly(voice);voice.voice.sampler.release();}}}break;
  case CommandType::SetKitStep:if(c.parameter<16 && state.instrument==Instrument::DrumKit){const auto& s=c.kit_step;if(valid_kit_fx_locks(s) && s.enabled<=1 && s.velocity<=127 && s.probability<=100 && s.ratchet>=1 && s.ratchet<=8 && (s.sample_lock<kSampleAssets || s.sample_lock==255) && (s.filter_lock<=127 || s.filter_lock==255) && (s.level_lock<=127 || s.level_lock==255) && (s.delay_lock<=127 || s.delay_lock==255) && (s.reverb_lock<=127 || s.reverb_lock==255) && s.reverse_lock<=2 && s.pitch_lock>=-48 && s.pitch_lock<=48 && s.microtiming>=-48 && s.microtiming<=48){state.kit.steps[c.parameter][c.step]=s;if(&state==&track(c.track) && playing_ && runtime_[c.track].position==c.step)plan_kit_early_pad(c.track,c.parameter);}}break;
  case CommandType::SetInputGain:input_gain_target_=powf(10,float(int(c.value)-24)/20);if(tuner_source_!=c.step){tuner_source_=c.step;tuner_write_=tuner_div_=0;tuner_sum_=0;for(auto& v:tuner_ring_)v=0;}break;
  case CommandType::ReleaseLocal:release_local();break;
  case CommandType::LocalPad:{unsigned pad=c.parameter==4?unsigned(c.scalar):c.step;if(pad>=16 || c.value>127)break;release_local_midi(pad);bool busy=false;for(auto& n:local_midi_[pad])busy|=n.held;if(busy || midi_events_.free_space()<72)break;uint8_t notes[kStepNotes]{};unsigned count=1;
   if(c.parameter==3 && c.scalar>=0 && c.scalar<=127 && c.scalar2>=0 && c.scalar2<kChordShapes && c.scalar3>=0 && c.scalar3<=3)count=chord_inputs(int(c.scalar),state,notes,unsigned(c.scalar2),unsigned(c.scalar3));
   else notes[0]=uint8_t(c.parameter==4?36+c.step:bounded(int(c.scalar),0,127));
   for(unsigned i=0;i<count;++i){if(c.parameter==4)notes[i]=kit_gm_note(state.kit,c.step);else notes[i]=uint8_t(c.parameter==3 && c.scalar2>0?bounded(notes[i]+state.transpose,0,127):transform_note(notes[i],state));if(midi(uint8_t(0x90|state.midi_channel),notes[i],uint8_t(c.value)))local_midi_[pad][i]={true,state.midi_channel,notes[i],false};}
   break;}
  case CommandType::SetMultitimbral:
   if(c.value<=1){command({CommandType::Stop,0,1,0});note_record_armed_=false;multitimbral_=c.value!=0;for(auto& cable:module_bank_)for(auto& channel:cable)channel[0]=channel[1]=0;for(unsigned t=0;t<16;++t){module_slot_[t]=kNoPreset;module_reason_[t]=0;}external_clock_estimator_.reset();}break;
  case CommandType::Trigger:if(c.parameter==4 && state.instrument==Instrument::DrumKit && c.step<16 && c.scalar>=0 && c.scalar<16){Voice* v=trigger(c.track,c.value,-1,nullptr,&state,0,false,true,-1,c.step);kit_midi_[c.track][c.step].hardware=uint8_t(c.scalar);if(v){v->received_channel=uint16_t(256+unsigned(c.scalar));v->input_note=c.step;if(v->layer_peer){v->layer_peer->received_channel=v->received_channel;v->layer_peer->input_note=c.step;}}record_kit_hit(c.track,c.step,c.value);break;}
  if(c.parameter==3){if(c.step>=16 || !(c.scalar>=0 && c.scalar<=127))break;if(!(c.scalar2>=0 && c.scalar2<kChordShapes && c.scalar3>=0 && c.scalar3<=3))break;uint8_t notes[kStepNotes];unsigned count=chord_inputs(int(c.scalar),state,notes,unsigned(c.scalar2),unsigned(c.scalar3));unsigned audible=chord_voice_limit(state.instrument,state.plaits_model);prepare_repeat_input();replace_repeat_pad(c.step);for(unsigned i=0;i<count;++i){record_note(c.track,notes[i],c.value,256+c.step,true,c.scalar2>0);if(state.instrument==Instrument::Chimera?i+1!=count:i>=audible)continue;Voice* v=trigger(c.track,c.value,notes[i],nullptr,&state,0,false,true,-1,-1,nullptr,-1,nullptr,nullptr,nullptr,c.scalar2>0);if(v){for(auto* child=v;child;child=child->layer_peer){child->received_channel=uint16_t(256+c.step);child->oscillator.hold_daisy();}repeat_pads_[c.step+i*16]={true,c.track,v->input_note,uint8_t(c.value),v->received_channel,uint8_t(c.pattern<16?c.pattern:runtime_[c.track].pattern),state.sample_slice};repeat_pads_[c.step+i*16].chromatic=c.scalar2>0;}}break;}if((c.parameter==1 || c.parameter==2) && !(c.scalar>=0 && c.scalar<=127))break;if(c.parameter==2 && c.step>=16)break;if(c.pattern==254 && !(c.scalar3>=0 && c.scalar3<64))break; {bool held=c.parameter==1 || c.parameter==2;if(held){prepare_repeat_input();if(c.parameter==2)replace_repeat_pad(c.step);}Voice* v=trigger(c.track,c.value,held?int(c.scalar):-1,nullptr,&state,0,false,held,c.pattern==254?int(c.scalar3):-1);if(v){for(auto* child=v;child;child=child->layer_peer){if(held)child->oscillator.hold_daisy();if(c.parameter==2)child->received_channel=uint16_t(256+c.step);}if(held && c.step<16){repeat_pads_[c.step]={true,c.track,v->input_note,uint8_t(c.value),v->received_channel,uint8_t(c.pattern<16?int(c.pattern):int(runtime_[c.track].pattern)),uint8_t(c.pattern==254?int(c.scalar3):state.sample_slice)};}record_note(c.track,v->input_note,c.value,v->received_channel,held);}}break;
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
  case CommandType::SetInstrument:
   if(c.value<unsigned(Instrument::Unknown) && engine_rate_supported(Instrument(c.value),rate_) && (c.value!=unsigned(Instrument::Resonator) || resonators_) && (c.value!=unsigned(Instrument::Texture) || textures_)){
    Instrument previous=state.instrument;
    if(previous!=Instrument(c.value))release_native(c.track);
    if(previous!=Instrument(c.value)){retire_sampler_source(c.track);state.mod_routes.count=0;state.definition_cookie=0;state.preset_name[0]=0;state.preset_identity={};state.preset_slot=kNoPreset;state.preset_fx={};state.output_trim=1;}state.instrument=Instrument(c.value);
    {
     // Editing one track must never unmute the other tracks after Panic.
     if(previous!=state.instrument && state.instrument==Instrument::Texture)
      suspended_textures_&=uint16_t(~(1u<<c.track));
     if(state.instrument==Instrument::Empty){note_off(c.track);clear_poly(c.track);voices_[c.track].sampler.stop();voices_[c.track].env=0;voices_[c.track].instrument=unsigned(Instrument::Empty);runtime_[c.track].retriggers=0;}
     if(resonators_ && (previous==Instrument::Resonator || state.instrument==Instrument::Resonator))resonators_[c.track].reset(project_->random_seed^(c.track*0x9e3779b9u));
     if(textures_ && (previous==Instrument::Texture || state.instrument==Instrument::Texture))textures_[c.track].reset(project_->random_seed^(c.track*0x9e3779b9u));
     if(voices_[c.track].instrument==unsigned(Instrument::Texture) || voices_[c.track].instrument==unsigned(Instrument::Resonator)){voices_[c.track].instrument=unsigned(Instrument::Empty);voices_[c.track].env=0;voices_[c.track].sound_locked=false;}
     if(state.instrument!=Instrument::DrumKit){kit_repeat_pads_[c.track]=0;kit_repeat_tracks_&=uint16_t(~(1u<<c.track));clear_kit_early(c.track);}
    }
   }break;
  case CommandType::SetProbability: if(c.value<=100) state.steps[c.step].probability=uint8_t(c.value); break;
  case CommandType::SetVelocity: if(c.value<128) state.steps[c.step].velocity=uint8_t(c.value); break;
  case CommandType::SetAudioLane:{
   if(!valid_audio_lane(c.audio_lane))break;
   unsigned count=0;for(unsigned t=0;t<16;++t)if(t!=c.track && project_->audio[t].kind!=TrackKind::Instrument)++count;
   if(c.audio_lane.kind!=TrackKind::Instrument && count>=kAudioLanes)break;
   const auto old=project_->audio[c.track];bool restart=old.kind!=c.audio_lane.kind || old.enabled!=c.audio_lane.enabled;
   for(unsigned n=0;n<kAudioClips;++n){const auto& a=old.clips[n];const auto& b=c.audio_lane.clips[n];restart|=a.asset!=b.asset || a.tick!=b.tick || a.first!=b.first || a.frames!=b.frames;}
   if((restart || c.value<kSampleAssets) && old.enabled && c.audio_lane.enabled && old.kind==TrackKind::Audio &&
      c.audio_lane.kind==TrackKind::Audio && audio_last_tick_!=0xffffffffu){
    // An edit to a future placement must not seek the sounding WAV with the
    // current BPM: the original audio cursor has already crossed tempo changes.
    int before=audio_clip_at(old,audio_last_tick_),after=audio_clip_at(c.audio_lane,audio_last_tick_);
    if(before<0 && after<0)restart=false;
    if(before>=0 && after>=0){
      const auto& a=old.clips[before];const auto& b=c.audio_lane.clips[after];
      restart=a.asset!=b.asset || a.tick!=b.tick || a.first!=b.first || a.frames!=b.frames || c.value==a.asset;
      if(!restart && audio_clip_[c.track]==before)audio_clip_[c.track]=int8_t(after);
    }
   }
   if(c.value<kSampleAssets){bind_sample(c.value,c.sample);project_->assets[c.value].metadata=c.metadata;}
   project_->audio[c.track]=c.audio_lane;uint16_t bit=uint16_t(1u<<c.track);
   if(c.audio_lane.kind==TrackKind::Instrument)audio_lane_mask_&=uint16_t(~bit);else audio_lane_mask_|=bit;
   if(old.kind!=c.audio_lane.kind){runtime_[c.track].pattern=c.audio_lane.kind==TrackKind::Instrument?project_->clips[c.track].pattern:0;reset_track(c.track,true);}
   if(restart){if(!(playing_ && old.kind==TrackKind::Looper && c.audio_lane.kind==TrackKind::Looper)){note_off(c.track);clear_poly(c.track);voices_[c.track].sampler.stop();voices_[c.track].env=0;audio_clip_[c.track]=-1;}audio_pending_|=bit;}
   refresh_parameters(c.track);break;}
  case CommandType::BindSample: if(c.value<kSampleAssets){bind_sample(c.value,c.sample);if(c.parameter==1)project_->assets[c.value].metadata=c.metadata;}break;
  case CommandType::SetSample: if(c.value<kSampleAssets){
   if(c.step==unsigned(Instrument::Wavetable) && state.instrument==Instrument::Wavetable && read_wavetable_asset(c.sample).frames){
    bind_sample(c.value,c.sample);if(c.parameter==1)project_->assets[c.value].metadata=c.metadata;
    state.wavetable.values[WavetableTable]=float(kWavetableFirstAsset+c.value);break;
   }
   // Rebinding material is not replacement of the attached Sampler instance.
   // Existing voices retain their WavView/rate/root and follow its live speed.
   if(state.instrument!=Instrument::Sampler){retire_sampler_source(c.track);voices_[c.track].sampler.stop();}
   bind_sample(c.value,c.sample);if(c.parameter==1)project_->assets[c.value].metadata=c.metadata;state.sample_slot=uint8_t(c.value);{auto next=c.step==unsigned(Instrument::Granular)?Instrument::Granular:Instrument::Sampler;if(state.instrument!=next){state.mod_routes.count=0;state.definition_cookie=0;state.preset_name[0]=0;state.preset_identity={};state.preset_slot=kNoPreset;state.preset_fx={};state.output_trim=1;}state.instrument=next;}}break;
  case CommandType::RestoreSampleAssignment:if(c.value<kSampleAssets && c.step<unsigned(Instrument::Unknown) && engine_rate_supported(Instrument(c.step),rate_)){retire_sampler_source(c.track);state.sample_slot=uint8_t(c.value);state.instrument=Instrument(c.step);}break;
  case CommandType::SetNote: if(c.value<128) state.root_note=uint8_t(c.value); break;
  case CommandType::SetEngineParameter:if(edit_engine_parameter(*project_,state,c.track,c.parameter,c.scalar,c.step,c.scalar2,c.scalar3))refresh_parameters(c.track);break;
  case CommandType::SetDx7Bank: if(plaits_ && c.value<3){for(unsigned t=0;t<16;++t)plaits_[t].set_dx7_bank(c.value,c.bank);if(poly_plaits_)for(unsigned i=0;i<kSharedVoiceCapacity;++i)poly_plaits_[i].set_dx7_bank(c.value,c.bank);}break;
  case CommandType::SetParameter:
   if(c.step==1 && (!valid_parameter(c.parameter,c.scalar2) || !valid_parameter(c.parameter,c.scalar3)))break;
   if(set_parameter_base(*project_,state,c.parameter,c.scalar)){if(c.parameter>=128 && c.parameter<256 && c.value==2)state.midi_cc_used[(c.parameter-128)/8]&=uint8_t(~(1u<<((c.parameter-128)%8)));if(c.parameter>=260 && c.parameter<=261 && c.value==2)state.expression_used&=uint8_t(~(1u<<(c.parameter-260)));if(c.parameter>=128 && c.parameter<256){runtime_[c.track].cc_held[c.parameter-128]=true;runtime_[c.track].cc_sent[c.parameter-128]=255;}
    if(c.step==1 || (c.step==0 && project_->morph_enabled)){unsigned owner=morph_project_parameter(c.parameter)?0:c.track;set_morph_endpoint(project_->morph_a[owner],state,c.parameter,c.step?c.scalar2:c.scalar);set_morph_endpoint(project_->morph_b[owner],state,c.parameter,c.step?c.scalar3:c.scalar);}
    {refresh_parameters(c.track);}refresh_effects();
   } break;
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
  case CommandType::MidiInput: {
   if(!(c.scalar>=0 && c.scalar<128))break;
   uint8_t status=uint8_t(c.value),data=uint8_t(c.scalar);uint16_t input_identity=(c.parameter&0x800)?272:uint16_t((c.parameter&15)*16+(status&15));
   if(multitimbral_ && status>=0xf0)break;
   if(multitimbral_ && (status&0xf0)==0xb0 && (c.step==0 || c.step==32) && c.parameter<16){module_bank_[c.parameter][status&15][c.step==32?1:0]=data;break;}
   if(multitimbral_ && (status&0xf0)==0xc0 && c.parameter<16){const auto& bank=module_bank_[c.parameter][status&15];unsigned slot=(unsigned(bank[0])*128+bank[1])*128+c.step;unsigned reason=0;
    if(project_->audio[c.track].kind!=TrackKind::Instrument)reason=5;else if(slot>=kPresetSlots)reason=1;else if(project_->sounds[slot].instrument==Instrument::Empty)reason=2;else if(project_->sounds[slot].instrument==Instrument::Unknown)reason=3;else if(!events_.free_space() || !attached_payload_ || !attached_payload_->free_space() || !mount_override(c.track,slot))reason=4;
    if(!reason){note_off(c.track);refresh_parameters(c.track);module_slot_[c.track]=uint16_t(slot);}module_reason_[c.track]=uint8_t(reason);break;}
   // Received transport is applied locally, never echoed back to its source.
   if(status==0xfa){command({CommandType::Start,0,1,0});external_clock_estimator_.reset();if(external_clock_){slave_anchored_=false;slave_base_valid_=false;slave_have_tick_=false;}}
   else if(status==0xfc)command({CommandType::Stop,0,1,0});
   else if(status==0xfb){command({CommandType::Continue,0,1,0});if(external_clock_)slave_anchor(false);}
   else if(status==0xf2 && external_clock_){if(seek_song(unsigned(c.step)|(unsigned(data)<<7),false))slave_anchor(false);}
   else if(status==0xf8 && external_clock_)slave_clock_tick(); else if((status&0xf0)==0x90 && data){int kit_pad=state.instrument==Instrument::DrumKit?kit_gm_pad(state.kit,c.step):-1;if(state.instrument==Instrument::DrumKit && kit_pad<0)break;prepare_repeat_input();incoming_midi_=true;Voice* v=trigger(c.track,data,state.instrument==Instrument::DrumKit?36+kit_pad:c.step,nullptr,&state,0,false,true,-1,kit_pad);incoming_midi_=false;if(v){for(auto* child=v;child;child=child->layer_peer){child->received_channel=input_identity;if(kit_pad>=0)child->input_note=c.step;child->oscillator.hold_daisy();}RepeatPad* slot=nullptr;for(auto& held:repeat_midi_)if(held.held && held.track==c.track && held.note==c.step && held.channel==input_identity){slot=&held;break;}if(!slot)for(auto& held:repeat_midi_)if(!held.held){slot=&held;break;}if(slot){*slot={true,c.track,c.step,data,input_identity,uint8_t(c.pattern<16?c.pattern:runtime_[c.track].pattern),state.sample_slice};slot->kit_pad=kit_pad>=0?uint8_t(kit_pad):255;slot->native_drum=!(c.parameter&0x800);}else __atomic_add_fetch(&repeat_dropped_,1,__ATOMIC_RELAXED);if(state.instrument!=Instrument::DrumKit)record_note(c.track,c.step,data,input_identity,true,false,!(c.parameter&0x800));}if(state.instrument==Instrument::DrumKit)record_kit_hit(c.track,unsigned(kit_pad),data);}
   else if((status&0xf0)==0x80 || ((status&0xf0)==0x90 && !data)){bool retained=false;for(auto& held:repeat_midi_)if(held.held && held.track==c.track && held.note==c.step && held.channel==input_identity){if(repeat_mode_ && repeat_latch_ && input_identity!=272){held.down=false;retained=true;}else{finish_repeat_pad(held);held.held=false;}}refresh_repeat_gate();if(!retained){finish_recorded_note(c.track,c.step,input_identity);release_note(c.track,c.step,input_identity);}}
   else if((status&0xf0)==0xb0){if(c.step==120 || c.step==123){if(state.instrument==Instrument::ExternalMidi && !(c.parameter&0x400))midi(uint8_t(0xb0|state.midi_channel),c.step,data);for(auto& held:repeat_midi_)if(held.held && held.track==c.track && held.channel==input_identity){finish_repeat_pad(held);held.held=false;}refresh_repeat_gate();finish_recorded_channel(c.track,input_identity);release_midi_channel(c.track,input_identity,c.step==120);break;}uint16_t id=state.instrument==Instrument::ExternalMidi?uint16_t(128+c.step):c.step==7?1:c.step==10?2:c.step==74?3:0;if(id){float value=id>=128?float(data):id==2?float(data)/63.5f-1:float(data)/127;CommandState edit{CommandType::SetParameter,c.track,0,0};edit.pattern=c.pattern;edit.parameter=id;edit.scalar=value;command(edit);event(EngineEventType::ParameterChanged,c.track,c.pattern<16?c.pattern:runtime_[c.track].pattern,0,id,value);}}
   else if((status&0xf0)==0xc0){if(state.instrument==Instrument::ExternalMidi){state.midi_program=c.step;event(EngineEventType::ProgramChanged,c.track,c.pattern<16?c.pattern:runtime_[c.track].pattern,0,c.step);refresh_cc(c.track);}else {int local=engine_model_parameter(state.instrument);if(local>=0 && set_engine_parameter(state,unsigned(local),float(c.step)))event(EngineEventType::EngineParameterChanged,c.track,c.pattern<16?c.pattern:runtime_[c.track].pattern,0,uint16_t(local),float(c.step));}}
   else if((status&0xf0)==0xe0){unsigned raw=unsigned(c.step)|(unsigned(data)<<7);set_track_parameter(state,260,float(raw));if(project_->morph_enabled)project_->morph_a[c.track].values[morph_index(260)]=project_->morph_b[c.track].values[morph_index(260)]=float(raw);event(EngineEventType::ParameterChanged,c.track,c.pattern<16?c.pattern:runtime_[c.track].pattern,0,260,float(raw));refresh_parameters(c.track);}
   else if((status&0xf0)==0xd0 || (status&0xf0)==0xa0){bool pressure_match=(status&0xf0)==0xd0 || voices_[c.track].input_note==c.step;for(const auto& p:poly_voices_)if(p.owner==c.track && (p.voice.input_note==c.step || ((c.parameter&0x200) && p.voice.received_channel==uint16_t(256+(c.parameter&15)))))pressure_match=true;if(pressure_match){runtime_[c.track].pressure_from_pad=(c.parameter&0x100)!=0;uint8_t pressure=(status&0xf0)==0xd0?c.step:data;set_track_parameter(state,261,float(pressure));if(project_->morph_enabled)project_->morph_a[c.track].values[morph_index(261)]=project_->morph_b[c.track].values[morph_index(261)]=float(pressure);if(state.instrument==Instrument::ExternalMidi && (status&0xf0)==0xa0){auto& r=runtime_[c.track];auto resolved=resolve_parameter(*project_,state,c.track,261,r.active_locks,unsigned(r.automation_cell),control_all_,control_all_id_,control_all_delta_,nullptr,r.automation_live,&gesture_overlay_,r.pattern);bool sent=false;if(c.parameter&0x200){uint16_t identity=uint16_t(256+(c.parameter&15));for(const auto& voice:poly_voices_)if(voice.owner==c.track && !voice.sequenced && !voice.voice.released && voice.voice.received_channel==identity)sent=midi(uint8_t(0xa0|voice.voice.channel),voice.voice.note,uint8_t(resolved.value)) || sent;}else sent=midi(uint8_t(0xa0|state.midi_channel),transform_note(c.step,state),uint8_t(resolved.value));if(sent){r.expression_channel=state.midi_channel;r.expression_sent_pressure=uint8_t(resolved.value);}}event(EngineEventType::ParameterChanged,c.track,c.pattern<16?c.pattern:runtime_[c.track].pattern,0,261,float(pressure));refresh_parameters(c.track);}}

  } break;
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
  case CommandType::ApplySnapshot:chimera_last_stopped_=255;twin_prepare_track_=255;twin_pending_=0;for(unsigned t=0;t<16;++t){twin_fade_[t]=0;twin_last_l_[t]=twin_last_r_[t]=0;}lfo_transport_beat_=lfo_transport_fraction_=0;for(auto& r:runtime_)r.tempo_lfo.initialized=false;kit_midi_release();for(unsigned i=0;i<16;++i)release_local_midi(i);multitimbral_=false;seek_armed_=false;repeat_mode_=0;repeat_latch_=false;repeat_next_gate_=0;for(auto& pad:repeat_pads_)pad=RepeatPad{};for(auto& pad:repeat_midi_)pad=RepeatPad{};counting_=false;click_remaining_=0;{unsigned state=__atomic_load_n(&live_record_state_,__ATOMIC_ACQUIRE);if(state==2 || state==4 || state==5)__atomic_store_n(&live_record_state_,3,__ATOMIC_RELEASE);}preview_.stop();__atomic_store_n(&preview_state_,preview_ticket_<<1,__ATOMIC_RELEASE);{RenderResetScope audit_scope(render_audit_,RenderAudit::PerformanceReset);performance_history_.reset();performance_fx_.reset();performance_throws_.reset();}{RenderResetScope audit_scope(render_audit_,RenderAudit::GroupReset);for(auto& group:group_inserts_)for(auto& group_insert:group)group_insert.reset();}performance_fx_applied_=performance_fx_manual_mode_=performance_fx_auto_mode_=PerformanceFx::Off;performance_fx_quantize_pending_=0;beat_repeat_.reset();gesture_overlay_.clear();gesture_recording_=gesture_playing_=false;note_record_armed_=false;finish_recorded_all(false);
   if(__atomic_load_n(&snapshot_pending_,__ATOMIC_ACQUIRE)) {RenderResetScope audit_scope(render_audit_,RenderAudit::SnapshotReset);
    speaker_=nullptr;speech_duck_=1;speaker_track_=kTracks;for(auto& pose:talk_pose_)pose={};
    chimera_speech_.apply_project();preview_.stop();compressor_.reset();if(staging_->routing.capture_bus!=project_->routing.capture_bus)captures_[capture_active_].reset();if(playing_){clock_event(ClockEventType::Stop);}playing_=false;restart_pending_=false;first_=false;stopped_at_=sample_count_;clock_phase_=bar_phase_=song_phase_=0;song_position_=0;fill_=stutter_=false;stutter_wet_=0;generation_=snapshot_generation_;clear_retro();scene_take_.reset();song_snapshot_=false;arrangement_tick_=arrangement_tick_phase_=0;arrangement_dirty_=false;arrangement_restarts_=0;__atomic_store_n(&project_event_loss_,0,__ATOMIC_RELEASE);expression_resend_mask_=0;auto* previous=project_; project_=staging_; staging_=previous;track_views_.bind(*project_);reset_clip_follow_seeds();external_clock_=project_->midi_clock_slave;external_clock_estimator_.reset();external_tempo_pending_=false; bpm_=project_->tempo;tempo_q16_=uint32_t(bpm_)<<16;slave_last_applied_q16_=tempo_q16_;slave_integrator_q32_=0;slave_base_valid_=false;slave_have_tick_=false;slave_anchored_=false;slave_locked_=false; random_=project_->random_seed;meta_random_=random_; if(plaits_)for(unsigned t=0;t<16;++t)plaits_[t].seed(random_ ^ (0x9e3779b9u*t));if(poly_plaits_){plaits_reset_seed_=random_;plaits_reset_pending_=uint16_t((1u<<kSharedVoiceCapacity)-1);}control_all_=false;control_all_delta_=0;
    // The generation switch discards partial frames. Discard their
    // unpublished peaks and waveform history at the same boundary.
    scene_blend_.destination.mask=0;scene_blend_.slot=kScenes;scene_blend_.duration=0;
    gesture_overlay_.scene=nullptr;scene_bars_=0;
    stereo_energy_={};
    for(float& peak:visual_peak_)peak=0;
    for(float& peak:input_peaks_)peak=0;
    visual_master_peak_=visual_input_peak_=visual_cue_peak_=visual_delay_input_=0;
    visual_limit_main_=visual_limit_cue_=0;
    visual_invalid_audio_=false;
    __builtin_memset(visual_wave_,0,sizeof visual_wave_);
    __builtin_memset(visual_master_wave_,0,sizeof visual_master_wave_);
    // A new project must not inherit signal or carrier selections from
    // the previous one. Bypass fades belong to edits within one project.
    {RenderResetScope audit_scope(render_audit_,RenderAudit::DelayReset);delay_.reset();}
    {RenderResetScope audit_scope(render_audit_,RenderAudit::ReverbReset);reverb_.reset();}
    delay_env_=reverb_env_=0;delay_sleep_=reverb_sleep_=true;
    // Start smoothing from the same values as a cold Engine.
    constexpr GroupBus defaults{};
    for(unsigned g=0;g<8;++g){
     group_gain_[g]=defaults.gain;
     auto& group=group_fx_current_[g];
     for(unsigned i=0;i<8;++i)group[i]=defaults.insert_fx[i];
     group[8]=group[9]=group[10]=0;
    }
    reset_audio_lanes();pending_scene_=-1; pending_stop_=0; if(staged_assets_)for(unsigned i=0;i<kSampleAssets;++i)bind_sample(i,staged_samples_[i]);
    native_budget_.clear();for(auto& retry:native_retry_sample_)retry=0;__atomic_store_n(&native_refused_,0u,__ATOMIC_RELEASE);__atomic_store_n(&native_active_,0u,__ATOMIC_RELEASE);suspended_textures_=0;external_fx_suspended_=false;for(auto& bank:texture_buses_)for(auto& bus:bank)bus={};texture_read_bank_=0;
    // Balance native 48-frame calls across consecutive 24-frame callbacks.
    // Rank active processors rather than using track parity (sparse kits).
    unsigned texture_rank=0;
    const bool spread=__builtin_popcount(staged_texture_mask_)>=4;
    for(unsigned t=0;t<16;++t) {
     auto& strip=runtime_[t];
     declick_[t]={};
     strip.scene_glide.remaining=0;
     strip.filter_l=strip.filter_r=0;
     {RenderResetScope audit_scope(render_audit_,RenderAudit::TrackReset);
      for(auto& slot:strip.insert)slot.reset();}
     layer_failure_[t]=0;track_compressors_[t].reset();runtime_[t].compressor_active=false;creative_[t].reset();if(textures_){
     const uint32_t seed=project_->random_seed^(t*0x9e3779b9u);
     if(staged_texture_mask_&(1u<<t))textures_[t].accept_layout(seed,spread?texture_rank++:0);else textures_[t].reset(seed);
    }if(resonators_)resonators_[t].reset(project_->random_seed^(t*0x9e3779b9u));follower_[t]=follower_next_[t]=follower_amount_[t]=0;note_off(t);clear_poly(t);runtime_[t].pressure_from_pad=false; voices_[t].sampler.stop();voices_[t].env=0;voices_[t].instrument=unsigned(Instrument::Empty);voices_[t].sound_locked=false; pending_pattern_[t]=-1;
     // A program change can reset the receiving synth even on the same
     // channel. Prime all controller families again for the new snapshot.
     // A channel reused without expression must receive the neutral
     // values once if this strip previously drove bend or pressure.
     const auto& destination=track(t);
     if(destination.instrument!=Instrument::ExternalMidi || destination.midi_channel!=strip.expression_channel)
      strip.expression_held_bend=strip.expression_held_pressure=false;
     strip.cc_primed=false;
     strip.cc_channel=strip.program_channel=strip.nrpn_channel=strip.expression_channel=255;
     for(auto& held:strip.cc_held)held=false;
     strip.pattern=(audio_lane_mask_&(1u<<t))?0:project_->clips[t].pattern; runtime_[t].playing=project_->clips[t].playing; reset_track(t,true);
     for(unsigned i=0;i<8;++i)strip.insert_current[i]=defaults.insert_fx[i];
    }
    if(audio_render_slot_)audio_render_slot_->snapshot_reserve(false);
    __atomic_store_n(&snapshot_pending_,0,__ATOMIC_RELEASE);
   } break;
  case CommandType::NoteOff:if(c.step<16){release_local_midi(c.step);kit_midi_release(c.step);}if(c.parameter==4 && c.step<16 && c.value<16){for(auto& voice:poly_voices_)if(voice.owner==c.track && voice.voice.kit_pad==c.value && voice.voice.received_channel==uint16_t(256+c.step))release_poly(voice);break;}if(c.parameter==3 && c.step<16){uint16_t channel=uint16_t(256+c.step);bool retained=false;for(unsigned i=0;i<kStepNotes;++i){auto& held=repeat_pads_[c.step+i*16];if(held.held && held.track==c.track && held.channel==channel){if(repeat_mode_ && repeat_latch_){held.down=false;retained=true;}else{finish_repeat_pad(held);held.held=false;}}}refresh_repeat_gate();if(!retained){finish_recorded_channel(c.track,channel);release_midi_channel(c.track,channel,false);}if(runtime_[c.track].pressure_from_pad){bool any=false;for(const auto& voice:poly_voices_)if(voice.owner==c.track && !voice.sequenced && !voice.voice.released && voice.voice.received_channel>=256)any=true;const auto& main=voices_[c.track];if(main.received_channel>=256 && main.received_channel!=channel && !main.released)any=true;if(!any){runtime_[c.track].pressure_from_pad=false;if(state.pressure){set_track_parameter(state,261,0);if(project_->morph_enabled)project_->morph_a[c.track].values[morph_index(261)]=project_->morph_b[c.track].values[morph_index(261)]=0;event(EngineEventType::ParameterChanged,c.track,c.pattern<16?c.pattern:runtime_[c.track].pattern,0,261,0);refresh_parameters(c.track);}}}break;}if(c.parameter==1 || (c.parameter==2 && c.step<16)){unsigned channel=c.parameter==2?256+c.step:65535;if(c.step<16){auto& held=repeat_pads_[c.step];if(held.held && held.track==c.track && held.note==c.value && held.channel==channel){if(repeat_mode_ && repeat_latch_){held.down=false;break;}finish_repeat_pad(held);held.held=false;}}refresh_repeat_gate();finish_recorded_note(c.track,c.value,channel);release_note(c.track,uint8_t(c.value),uint16_t(channel));if(channel>=256 && runtime_[c.track].pressure_from_pad){bool any=false;for(const auto& held:repeat_pads_)if(held.held && held.track==c.track)any=true;if(!any){runtime_[c.track].pressure_from_pad=false;if(state.pressure){set_track_parameter(state,261,0);if(project_->morph_enabled)project_->morph_a[c.track].values[morph_index(261)]=project_->morph_b[c.track].values[morph_index(261)]=0;event(EngineEventType::ParameterChanged,c.track,c.pattern<16?c.pattern:runtime_[c.track].pattern,0,261,0);refresh_parameters(c.track);}}}}else if(c.parameter==0){for(auto& pad:repeat_pads_)if(pad.held && pad.track==c.track){finish_repeat_pad(pad);pad.held=false;}for(auto& pad:repeat_midi_)if(pad.held && pad.track==c.track){finish_repeat_pad(pad);pad.held=false;}refresh_repeat_gate();for(auto& held:recorded_held_)if(held.id && held.track==c.track)finish_recorded_note(c.track,held.note,held.channel);note_off(c.track);}break;
  case CommandType::SetClipFollow:if(valid_clip_follow(c.clip_follow))state.clip_follow=c.clip_follow;break;
  case CommandType::SceneTakeControl:if(c.step==0){if(scene_take_.arm())scene_take_live_arm_=playing_;}else if(c.step==1)scene_take_.finish();else scene_take_.fail(SceneTake::Interrupted);break;
  case CommandType::Continue: audio_pending_=audio_lane_mask_;audio_last_tick_=0xffffffffu;if(!seek_armed_ && (c.step==2 || (project_->song.enabled && song_has_snapshots(project_->song)))){event(EngineEventType::Transport,0,0);break;}suspended_textures_=0;external_fx_suspended_=false;seek_armed_=false;counting_=false;event(EngineEventType::CountInState,0,0);if(!external_clock_ && c.step!=1)midi(0xfb,0,0,1); if(!playing_)for(unsigned t=0;t<16;++t){runtime_[t].grid+=int64_t(sample_count_-stopped_at_);runtime_[t].due=step_due(t);} playing_=true;event(EngineEventType::Transport,0,2,0,song_position_); break;
  case CommandType::StartCountIn:if(!playing_ && !external_clock_){counting_=true;count_phase_=0;count_beat_=1;start_click(true);event(EngineEventType::CountInState,0,1);}break;
  case CommandType::Start:if(c.value==1 && playing_){restart_pending_=true;break;}restart_pending_=false;reset_audio_lanes();suspended_textures_=0;external_fx_suspended_=false; arrangement_tick_=arrangement_tick_phase_=0;arrangement_dirty_=false;arrangement_restarts_=0;song_snapshot_=false;seek_armed_=false;if(counting_){counting_=false;event(EngineEventType::CountInState,0,0);}metro_ticks_=0;song_position_=0;song_phase_=0;lfo_transport_beat_=lfo_transport_fraction_=0;for(auto& r:runtime_)r.tempo_lfo.initialized=false;clock_event(ClockEventType::Start,c.step!=1); clock_phase_=bar_phase_=0; for(unsigned t=0;t<16;++t){if(!(project_->song.enabled && project_->song.length) && !(project_->chain.enabled && project_->chain.length) && runtime_[t].playing && !(audio_lane_mask_&(1u<<t))){unsigned slot=track(t).sound_override;if(slot!=kNoPreset && !mount_override(t,slot)){runtime_[t].playing=false;project_->clips[t].playing=false;event(EngineEventType::ClipLaunched,uint8_t(t),runtime_[t].pattern,0);event(EngineEventType::ClipLaunchRejected,uint8_t(t),runtime_[t].pattern);}}reset_track(t,true);} playing_=true; first_=true; chain_armed_=true;chain_bars_=chain_position_=0;song_armed_=true;song_finished_=false;song_section_=song_bars_=0;song_transpose_=0;song_mute_mask_=0;random_=project_->random_seed;meta_random_=random_;reset_clip_follow_seeds();event(EngineEventType::Transport,0,1,0,song_position_); if(external_clock_){slave_anchor(true);slave_anchor_q32_+=int64_t(1)<<32;slave_base_valid_=false;slave_have_tick_=false;} break;
  case CommandType::Stop:if(scene_blend_.destination.mask)blend_scene(kScenes,0,0,0);for(auto& r:runtime_)r.scene_glide.remaining=0;finish_retro();twin_prepare_track_=255;if((freeze_audio_active_ || freeze_capture_state()==5) && twin_capture_request_)__atomic_store_n(&freeze_cancel_,1u,__ATOMIC_RELEASE);for(unsigned t=0;t<16;++t)if(twin_pending_&(1u<<t))apply_twin_switch(t);twin_pending_=0;for(unsigned t=0;t<16;++t){twin_fade_[t]=0;twin_last_l_[t]=twin_last_r_[t]=0;}kit_midi_release();restart_pending_=false;for(unsigned i=0;i<16;++i)release_local_midi(i);song_snapshot_=false;restart_pending_=false;seek_armed_=false;song_transpose_=0;song_mute_mask_=0;song_finished_=false;counting_=false;click_remaining_=0;event(EngineEventType::CountInState,0,0);finish_recorded_all(true);{unsigned state=__atomic_load_n(&live_record_state_,__ATOMIC_ACQUIRE);if(state==4 || state==5 || (state==2 && (live_record_bounded_ || live_record_bars_)))__atomic_store_n(&live_record_state_,3,__ATOMIC_RELEASE);}gesture_overlay_.clear();gesture_recording_=gesture_playing_=false;event(EngineEventType::GestureState,0,0);pending_scene_=-1;pending_stop_=0;for(auto& pending:pending_pattern_)pending=-1;clock_event(ClockEventType::Stop,c.step!=1); if(playing_)stopped_at_=sample_count_; playing_=false; first_=false; repeat_mode_=0;repeat_latch_=false;repeat_next_gate_=0;stutter_=false;stutter_wet_=0;{RenderResetScope audit_scope(render_audit_,RenderAudit::PerformanceReset);performance_history_.reset();performance_fx_.reset();performance_throws_.reset();}{RenderResetScope audit_scope(render_audit_,RenderAudit::GroupReset);for(auto& group:group_inserts_)for(auto& group_insert:group)group_insert.reset();}performance_fx_applied_=performance_fx_manual_mode_=performance_fx_auto_mode_=PerformanceFx::Off;performance_fx_quantize_pending_=0;beat_repeat_.reset();{RenderResetScope audit_scope(render_audit_,RenderAudit::DelayReset);delay_.reset();}{RenderResetScope audit_scope(render_audit_,RenderAudit::ReverbReset);reverb_.reset();}preview_.stop();__atomic_store_n(&preview_state_,preview_ticket_<<1,__ATOMIC_RELEASE); for(auto& pad:repeat_pads_)pad=RepeatPad{};for(auto& pad:repeat_midi_)pad=RepeatPad{};for(unsigned t=0;t<16;++t) { note_off(t);clear_poly(t);voices_[t].sampler.stop();voices_[t].env=0;voices_[t].instrument=unsigned(Instrument::Empty);declick_[t]={};runtime_[t].filter_l=runtime_[t].filter_r=0;{RenderResetScope audit_scope(render_audit_,RenderAudit::TrackReset);for(auto& slot:runtime_[t].insert)slot.reset();}runtime_[t].retriggers=0;for(auto& repeat:kit_repeat_[t])repeat.remaining=0;kit_repeat_pads_[t]=0;runtime_[t].strip_pitch=0;runtime_[t].strip_mod=runtime_[t].strip_mod_current=0;runtime_[t].strip_pitch_active=runtime_[t].strip_mod_active=false;runtime_[t].cc_dirty=true;runtime_[t].automation_live=false;for(auto& lock:runtime_[t].active_locks)lock.enabled=false;refresh_parameters(t); }kit_repeat_tracks_=0;for(unsigned t=0;t<16;++t){clear_kit_early(t);cancel_step_anticipation(t);}event(EngineEventType::Transport,0,0,1,song_position_); break;
  case CommandType::SetControlAll:if(c.scalar>=-1 && c.scalar<=1 && (!c.value || valid_target_address(c.parameter))){control_all_=c.value!=0;if(c.value)control_all_id_=c.parameter;control_all_delta_=c.scalar;control_refresh_mask_=0xffff;}break;
  case CommandType::SetNrpnConfig:if(c.step<4 && c.parameter<=16383 && c.value<=1 && (c.scalar==0 || c.scalar==1) && !(c.value && c.scalar==1 && c.parameter==16383)){state.nrpn[c.step].number=c.parameter;state.nrpn[c.step].enabled=c.value!=0;state.nrpn[c.step].registered=c.scalar==1;{runtime_[c.track].nrpn_sent[c.step]=65535;refresh_parameters(c.track);}}break;
  case CommandType::StripExpression:{auto& r=runtime_[c.track];
   if(c.step==1){r.strip_pitch_active=c.value!=0;r.strip_pitch=c.value?int16_t(int(c.value)-8192):0;}
   else if(c.step==2){r.strip_mod_active=c.value!=0;r.strip_mod=c.value?float(c.value-1)/16382:0;r.cc_dirty=true;refresh_cc(c.track);}
   else {r.strip_pitch_active=r.strip_mod_active=false;r.strip_pitch=0;r.strip_mod=0;r.cc_dirty=true;refresh_cc(c.track);}
   if(!refresh_expression(c.track))expression_resend_mask_|=uint16_t(1u<<c.track);
  }break;
  case CommandType::SendMidiCC:if(c.step<128 && c.value<128){midi(uint8_t(0xb0|state.midi_channel),c.step,uint8_t(c.value));}break;
  case CommandType::ApplyBlockEdit:
   if(__atomic_load_n(&pattern_pending_,__ATOMIC_ACQUIRE)==2){
    pending_block_->apply(*project_,c.step!=0);
    pending_block_->changed_ranges([&](unsigned pattern,uint16_t mask){
     for(unsigned t=0;t<kTracks;++t)if(mask&(1u<<t)){
      pattern_revisions_->audio[pattern][t]=c.pattern_revision;
      if(runtime_[t].pattern==pattern){clear_kit_early(t);runtime_[t].position%=track(t).length;update_timing(t);}
     }
    });
    __atomic_store_n(&pattern_pending_,0,__ATOMIC_RELEASE);
   }
   break;
  case CommandType::ApplyPattern:if(c.value<16 && __atomic_load_n(&pattern_pending_,__ATOMIC_ACQUIRE)==1){if(pattern_staging_->groove_only){install_pattern(*project_,c.value,*pattern_staging_,c.parameter?c.parameter:0xffff);for(unsigned t=0;t<kTracks;++t)if(!c.parameter || (c.parameter&(1u<<t))){clear_kit_early(t);update_timing(t);}__atomic_store_n(&pattern_pending_,0,__ATOMIC_RELEASE);break;}if(pattern_assets_)for(unsigned i=0;i<kSampleAssets;++i){bind_sample(i,pattern_samples_[i]);project_->assets[i].metadata=pattern_sample_metadata_[i];}if(c.frames && c.frames<=kSampleAssets){unsigned slot=c.frames-1;bind_sample(slot,c.sample);project_->assets[slot].metadata=c.metadata;}for(unsigned t=0;t<16;++t)if((!c.parameter || (c.parameter&(1u<<t))) && pattern_staging_->include_settings){const auto& old=track(t);const auto& next=pattern_staging_->tracks[t];if(!pattern_staging_->install.annotations && (old.instrument!=next.instrument || old.sample_slot!=next.sample_slot || old.sample_loop!=next.sample_loop || old.sample_reverse!=next.sample_reverse || old.sample_slice!=next.sample_slice || old.sample_slices!=next.sample_slices || !same_sample_edit(old.sample_edit,next.sample_edit)))retire_sampler_source(t);}for(unsigned i=0;i<pattern_staging_->install.clones.count;++i){const auto& clone=pattern_staging_->install.clones.rows[i];bind_sample(clone.to,samples_[clone.from]);}install_pattern(*project_,c.value,*pattern_staging_,c.parameter?c.parameter:0xffff);if(pattern_staging_->install.lane_change)for(unsigned t=0;t<16;++t)if(!c.parameter || (c.parameter&(1u<<t))){uint16_t bit=uint16_t(1u<<t);if(project_->audio[t].kind==TrackKind::Instrument)audio_lane_mask_&=uint16_t(~bit);else audio_lane_mask_|=bit;note_off(t);clear_poly(t);voices_[t].sampler.stop();voices_[t].env=0;audio_clip_[t]=-1;runtime_[t].pattern=project_->audio[t].kind==TrackKind::Instrument?project_->clips[t].pattern:0;audio_pending_|=bit;}for(unsigned t=0;t<16;++t)if(!c.parameter || (c.parameter&(1u<<t))){pattern_revisions_->audio[c.value][t]=c.pattern_revision;if(c.step!=1)layer_failure_[t]=0;if(runtime_[t].pattern==c.value){if(c.step==1){clear_kit_early(t);runtime_[t].position%=track(t).length;update_timing(t);}else{note_off(t);reset_track(t,false);}}else if(pattern_staging_->include_settings)refresh_parameters(t);}__atomic_store_n(&pattern_pending_,0,__ATOMIC_RELEASE);}break;
  case CommandType::SetAutomation:if(c.step<2 && valid_automation(c.automation)){state.automation[c.step]=c.automation;if(&state==&track(c.track))refresh_parameters(c.track);}break;
  case CommandType::SetMacroValue:if(c.step<8 && c.scalar>=0 && c.scalar<=1){project_->macros[c.step].value=c.scalar;project_->macros[c.step].active=c.value!=0;control_refresh_mask_=0xffff;}break;
  case CommandType::SetMacroRoute:if(c.step<8 && c.value<kMacroRoutes && (!c.route.enabled || macro_target_allowed(c.route.parameter)) && c.route.tracks && unsigned(c.route.curve)<=unsigned(MacroCurve::Smooth) && unsigned(c.route.source)<=unsigned(ModSource::Velocity) && valid_target_layer(c.route.parameter,c.route.mode,c.route.low) && valid_target_layer(c.route.parameter,c.route.mode,c.route.high)){project_->macros[c.step].routes[c.value]=c.route;control_refresh_mask_=0xffff;}break;
  case CommandType::ResetLive:
   gesture_overlay_.clear();
   if(gesture_recording_ || gesture_playing_)event(EngineEventType::GestureState,0,0);
   gesture_recording_=gesture_playing_=false;
   project_->morph_enabled=false;
   for(auto& macro:project_->macros)macro.active=false;
   control_all_=stutter_=fill_=false;
   performance_fx_.set(PerformanceFx::Off,0);
   performance_fx_applied_=performance_fx_manual_mode_=performance_fx_auto_mode_=PerformanceFx::Off;
   performance_fx_quantize_pending_=0;
   control_all_delta_=0;
   control_refresh_mask_=0xffff;
   break;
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
  case CommandType::InstallTwin:{auto* p=__atomic_load_n(&twin_install_,__ATOMIC_ACQUIRE);if(!p)break;bool ok=!__atomic_load_n(&p->cancel,__ATOMIC_ACQUIRE) && p->generation==generation_ && p->revision==cc_generation_ && p->track<16 && p->asset<kSampleAssets && p->twin.prepared() && twin_capture_allowed(p->track);if(ok){project_->sounds[p->twin.source]=p->source;project_->sounds[p->twin.sampled]=p->sampled;project_->assets[p->asset]=p->material;bind_sample(p->asset,p->view);project_->twins[p->track]=p->twin;++sound_payload_epoch_;sound_payload_plan_dirty_=true;}__atomic_store_n(&p->status,ok?1u:2u,__ATOMIC_RELEASE);break;}
  case CommandType::ToggleTwin:sound_payload_plan_dirty_=true;if(project_->twins[c.track].prepared()){if(playing_)twin_pending_|=uint16_t(1u<<c.track);else apply_twin_switch(c.track);}break;
  case CommandType::SetSound:if(c.value<kPresetSlots && valid_sound(command_sound))install_pool_definition(*project_,c.value,command_sound);break;
  case CommandType::RegisterPreset:if(c.value<kPresetSlots && valid_sound(command_sound) && command_sound.identity.assigned()){project_->sounds[c.value]=command_sound;state.preset_identity=command_sound.identity;state.preset_slot=c.value;state.preset_fx=command_sound.fx;state.output_trim=command_sound.output_trim;copy_track_field(state.preset_name,command_sound.preset_name);twin_registered(*project_,c.track,c.value);}break;
  case CommandType::ApplySound:layer_failure_[c.track]=0;if(valid_sound(command_sound) && command_sound.instrument!=Instrument::Unknown){retire_sampler_source(c.track);mount_sound(state,command_sound);state.preset_slot=preset_slot_for(*project_,command_sound.identity);refresh_parameters(c.track);}break;
  case CommandType::StartMidiCapture:if(!midi_capture_active_ && c.value<=1){for(auto& voice:voices_)voice.capture_note=false;for(auto& poly:poly_voices_)poly.voice.capture_note=false;for(unsigned t=0;t<16;++t){capture_bend_[t]=65535;capture_pressure_[t]=255;}midi_capture_internal_=c.value==1;MidiEvent marker{sample_count_,0,0,{0,0,0}};if(midi_capture_events_->push({marker,1}))midi_capture_active_=true;else __atomic_store_n(&midi_capture_failed_,1,__ATOMIC_RELEASE);}break;
  case CommandType::StopMidiCapture:if(midi_capture_active_){MidiEvent marker{sample_count_,0,0,{0,0,0}};midi_capture_active_=false;if(!midi_capture_events_->push({marker,2}))__atomic_store_n(&midi_capture_failed_,1,__ATOMIC_RELEASE);}break;
  case CommandType::SetMidiInputRoute:if(c.step<16 && c.value<=16)project_->midi_input_route[c.step]=uint8_t(c.value);break;
  case CommandType::SetMidiProgram:if(c.value<=128){state.midi_program=uint8_t(c.value);refresh_cc(c.track);}break;
  case CommandType::SetMidiChannel:if(c.value<16){note_off(c.track);state.midi_channel=uint8_t(c.value);for(auto& held:runtime_[c.track].cc_held)held=false;refresh_parameters(c.track);}break;
  case CommandType::SetSwing:if(c.value<=100)project_->patterns[c.pattern<16?c.pattern:runtime_[c.track].pattern].swing=uint8_t(c.value);break;
  case CommandType::SetStepNote:if(c.value<128)state.steps[c.step].note=uint8_t(c.value);break;
  case CommandType::SetStepChord:if(c.parameter<kChordTones && (c.value<128 || c.value==255))state.steps[c.step].chord[c.parameter]=uint8_t(c.value);break;
  case CommandType::SetSampleEdit:if(valid_sample_edit(c.sample_edit) && (c.parameter!=1 || (c.value>=1 && c.value<=64 && c.step<c.value))){state.sample_edit=c.sample_edit;state.sample_loop=c.sample_edit.mode==SampleMode::Loop;if(c.parameter==1){state.sample_slice=c.step;state.sample_slices=uint8_t(c.value);}}break;
  case CommandType::SetRouting:if(valid_routing(c.routing)){if(c.routing.capture_bus!=project_->routing.capture_bus)captures_[capture_active_].reset();project_->routing=c.routing;}break;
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
  case CommandType::Panic:if(scene_blend_.destination.mask)blend_scene(kScenes,0,0,0);for(auto& r:runtime_)r.scene_glide.remaining=0;twin_prepare_track_=255;if((freeze_audio_active_ || freeze_capture_state()==5) && twin_capture_request_)freeze_capture_abort();kit_midi_release();native_budget_.clear();for(auto& retry:native_retry_sample_)retry=0;__atomic_store_n(&native_refused_,0u,__ATOMIC_RELEASE);__atomic_store_n(&native_active_,0u,__ATOMIC_RELEASE);for(unsigned i=0;i<16;++i)release_local_midi(i);suspended_textures_=0xffff;external_fx_suspended_=true;repeat_mode_=0;repeat_latch_=false;repeat_next_gate_=0;for(auto& pad:repeat_pads_)pad=RepeatPad{};for(auto& pad:repeat_midi_)pad=RepeatPad{};note_record_armed_=false;__atomic_add_fetch(&midi_epoch_,1,__ATOMIC_RELEASE);command({CommandType::Stop,0,0,0});event(EngineEventType::RecordStopped,0,0);gesture_recording_=gesture_playing_=false;pending_scene_=-1;pending_stop_=0;for(unsigned t=0;t<16;++t){layer_failure_[t]=0;pending_pattern_[t]=-1;if(textures_)textures_[t].reset(project_->random_seed^(t*0x9e3779b9u));if(resonators_)resonators_[t].reset(project_->random_seed^(t*0x9e3779b9u));clear_poly(t);voices_[t].sampler.stop();voices_[t].env=0;voices_[t].instrument=unsigned(Instrument::Empty);}fill_=false;stutter_=false;stutter_wet_=0;control_all_=false;control_all_delta_=0;for(unsigned t=0;t<16;++t)refresh_parameters(t);panic_channels_=0xffff;break;
 }
 if((c.type==CommandType::SetStepLock || c.type==CommandType::SetRecordedStep) && c.scalar3==1 &&
    playing_ && runtime_[c.track].playing && c.pattern==runtime_[c.track].pattern && c.step==runtime_[c.track].last_step)
  refresh_parameters_step(c.track,&state.steps[c.step]);
 if(c.type!=CommandType::ApplySnapshot && c.type!=CommandType::ApplyPattern && c.type!=CommandType::PreviewPreset && c.type!=CommandType::ToggleTwin && state.instrument!=previous_engine){reset_track_morph(*project_,c.track);refresh_parameters(c.track);}
 if(c.restore_morph){restore_track_morph(*project_,c.track,*morph_command_consumer_);refresh_parameters(c.track);}
 auto& twin=project_->twins[c.track];if(twin.prepared())twin.active=track(c.track).instrument==Instrument::Sampler && track(c.track).preset_slot==twin.sampled;

}
}
