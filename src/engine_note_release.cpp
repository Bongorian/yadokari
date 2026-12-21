#include "drum_gm.h"
#include "engine.h"
#include "live_arp.h"
#include "alloc_policy.h"
#include "hardware_profile.h"
#include "pcm_output.h"
#include "note_transform.h"
#include "voice_seed.h"
#include "instrument_math.h"
#include <math.h>
namespace groove {
bool Engine::note_off_main(unsigned t) {
 auto& v=voices_[t]; ++v.voice_epoch;v.step_mono=v.tie_pending=false;v.step_pitch.reset();capture_voice_off(v);if(v.instrument==unsigned(Instrument::Sampler) && (v.looping || v.sample_mode==SampleMode::Gate))v.sampler.release(); v.oscillator.release_daisy(); if(v.instrument==unsigned(Instrument::PolySaw) || v.instrument==unsigned(Instrument::PlaitsMacro) || v.instrument==unsigned(Instrument::FM) || v.instrument==unsigned(Instrument::Acid) || v.instrument>=unsigned(Instrument::WaveSequence))v.released=true;if(auto* dsp=plaits_dsp(t,v))dsp->release(); v.off_at=0;
 if(v.midi_note && !midi(uint8_t(0x80|v.channel),v.note,0)){pending_midi_off_|=uint16_t(1u<<t);return false;}
 v.midi_note=false;pending_midi_off_&=uint16_t(~(1u<<t));return true;
}
bool Engine::release_poly(PolyVoice& p,bool immediate){va_candidates_dirty_=true;auto& v=p.voice;if(p.owner>=16)return true;++v.voice_epoch;capture_voice_off(v);if(v.midi_note){if(!midi(uint8_t(0x80|v.channel),v.note,0)){p.pending=true;return false;}v.midi_note=false;p.pending=false;set_poly_owner(p,255);return true;}if(immediate){if(chimera_dsp(v))for(unsigned n=0;n<v.tract_count;++n)chimeras_[v.tract_slots[n]].stop();if(auto* dsp=plaits_dsp(p.owner,v))dsp->stop();v.sampler.stop();v.oscillator.release_daisy();v.env=0;set_poly_owner(p,255);return true;}if(v.instrument==unsigned(Instrument::Sampler) && (v.looping || v.sample_mode==SampleMode::Gate))v.sampler.release();v.oscillator.release_daisy();if(auto* dsp=plaits_dsp(p.owner,v))dsp->release();v.released=true;v.off_at=0;return true;}
bool Engine::note_off(unsigned t){kit_midi_release(255,t);bool ok=true;for(uint32_t mask=poly_track_mask_[t];mask;mask&=mask-1)if(!release_poly(poly_voices_[unsigned(__builtin_ctz(mask))]))ok=false;return note_off_main(t) && ok;}
bool Engine::release_sequence(unsigned t){
 bool ok=true;
 for(uint32_t mask=poly_track_mask_[t];mask;mask&=mask-1){
  auto& p=poly_voices_[unsigned(__builtin_ctz(mask))];
  if(p.sequenced && !p.voice.released && !release_poly(p))ok=false;
 }
 return ok;
}
void Engine::clear_poly(unsigned t){for(uint32_t mask=poly_track_mask_[t];mask;mask&=mask-1)release_poly(poly_voices_[unsigned(__builtin_ctz(mask))],true);}
bool Engine::release_poly_key(PolyVoice& poly,unsigned note,uint16_t channel,bool immediate){
 auto& voice=poly.voice;
 if(auto* dsp=chimera_dsp(voice)){
  dsp->forget(channel,note);
  if(voice.released || voice.received_channel!=channel || (note<128 && voice.input_note!=note))return true;
  if(!immediate && !repeat_mode_ && chimera_voice_mode(voice.chimera_base)!=ChimeraPoly &&
     dsp->previous_key(voice.received_channel,voice.input_note,voice.note,voice.frequency,voice.a)){
   capture_voice_off(voice);
   const bool legato=chimera_voice_mode(voice.chimera_base)==ChimeraLegato;
   if(!legato)voice.voice_score=chimera_speech_.phrase(poly.owner,voice.note,track(poly.owner).chimera_phrase);
   for(unsigned n=0;n<voice.tract_count;++n)chimeras_[voice.tract_slots[n]].trigger(voice.note,legato);
   capture_voice_on(voice,poly.owner,unsigned(voice.a*127));
   event(EngineEventType::Note,poly.owner,voice.note);
   return true;
  }
 }else if(voice.received_channel!=channel || (note<128 && voice.input_note!=note))return true;
 return release_poly(poly,immediate);
}
bool Engine::release_note(unsigned t,uint8_t note,uint16_t channel){
 bool ok=true;
 for(uint32_t mask=poly_track_mask_[t];mask;mask&=mask-1){
  auto& poly=poly_voices_[unsigned(__builtin_ctz(mask))];
  if(!poly.sequenced && !release_poly_key(poly,note,channel))ok=false;
 }
 auto& voice=voices_[t];
 if(!live_poly_capable(Instrument(voice.instrument)) && voice.instrument!=unsigned(Instrument::ExternalMidi) &&
    voice.input_note==note && voice.received_channel==channel && !note_off_main(t))ok=false;
 return ok;
}
void Engine::finish_repeat_pad(RepeatPad& pad){finish_recorded_note(pad.track,pad.recorded_note<128?pad.recorded_note:pad.note,pad.channel);pad.recorded_note=255;pad.gate_due=0;}
void Engine::refresh_repeat_gate(){repeat_next_gate_=0;for(unsigned i=0;i<16*kStepNotes+16;++i){const auto& pad=i<16*kStepNotes?repeat_pads_[i]:repeat_midi_[i-16*kStepNotes];if(pad.gate_due && (!repeat_next_gate_ || pad.gate_due<repeat_next_gate_))repeat_next_gate_=pad.gate_due;}}
// Released latch notes are owned by the repeat engine until replaced or stopped.
void Engine::clear_latched_notes(){for(unsigned i=0;i<16*kStepNotes+16;++i){auto& pad=i<16*kStepNotes?repeat_pads_[i]:repeat_midi_[i-16*kStepNotes];if(pad.held && !pad.down){release_note(pad.track,pad.note,pad.channel);finish_repeat_pad(pad);pad.held=false;}}refresh_repeat_gate();}
void Engine::prepare_repeat_input(){if(!repeat_mode_ || !repeat_latch_)return;for(unsigned i=0;i<16*kStepNotes+16;++i){const auto& pad=i<16*kStepNotes?repeat_pads_[i]:repeat_midi_[i-16*kStepNotes];if(pad.held && pad.down)return;}clear_latched_notes();repeat_index_=0;}
void Engine::replace_repeat_pad(unsigned hardware){if(hardware>=16)return;for(unsigned i=0;i<kStepNotes;++i){auto& old=repeat_pads_[hardware+i*16];if(old.held){release_note(old.track,old.note,old.channel);finish_repeat_pad(old);old=RepeatPad{};}}refresh_repeat_gate();}
void Engine::repeat_tick(){
 auto input=[&](unsigned i)->RepeatPad&{return i<16*kStepNotes?repeat_pads_[i]:repeat_midi_[i-16*kStepNotes];};
 if(repeat_next_gate_ && sample_count_>=repeat_next_gate_){for(unsigned i=0;i<16*kStepNotes+16;++i){auto& pad=input(i);if(pad.gate_due && sample_count_>=pad.gate_due){if(release_note(pad.track,pad.note,pad.channel))finish_repeat_pad(pad);else pad.gate_due=sample_count_+64;}}refresh_repeat_gate();}
 if(!repeat_mode_)return;
 static const uint8_t divisions[8]={1,2,4,8,16,3,6,12};
 repeat_phase_+=uint64_t(tempo_eff_)*divisions[repeat_rate_];const uint64_t quarter=uint64_t(rate_)*60;if(repeat_phase_<quarter)return;repeat_phase_-=quarter;
 uint8_t order[16*kStepNotes+16];bool released[16*kStepNotes+16]{};unsigned count=0;
 for(unsigned i=0;i<16*kStepNotes+16;++i)if(input(i).held){auto& pad=input(i);released[i]=release_note(pad.track,pad.note,pad.channel);if(released[i])finish_repeat_pad(pad);order[count++]=uint8_t(i);}
 if(!count){refresh_repeat_gate();return;}
 unsigned octave=0;
 if(repeat_mode_==2){
  static_assert(sizeof order<=255,"LiveArp counts one entry per held input per pitch");
  const auto& ui=project_->ui;
  LiveArp arp;
  auto note=[&](unsigned i){return input(i).note;};
  for(unsigned i=0;i<count;++i)arp.add(note(order[i]),ui.arp_octaves);
  unsigned selected;
  if(!arp.select(order,count,note,ui.arp_octaves,ui.arp_direction,repeat_index_,
                 repeat_random_,selected,octave)){
   refresh_repeat_gate();
   return;
  }
  order[0]=uint8_t(selected);
  ++repeat_index_;
  count=1;
 }
 uint64_t duration=quarter/(uint64_t(bpm_)*divisions[repeat_rate_]);uint64_t gate=duration*project_->ui.repeat_gate/100;if(!gate)gate=1;
 for(unsigned n=0;n<count;++n){unsigned i=order[n];if(!released[i])continue;auto& pad=input(i);if(audio_muted(pad.track) || (audio_has_solo() && !audio_solo_track(pad.track)))continue;const auto state=track_views_.at(pad.pattern,pad.track);unsigned note=pad.note+(repeat_mode_==2?octave:0);incoming_midi_=pad.native_drum || pad.kit_pad<16;Voice* v=trigger(pad.track,pad.velocity,int(note),nullptr,&state,0,false,true,pad.slice,pad.kit_pad<16?int(pad.kit_pad):-1,nullptr,-1,nullptr,nullptr,nullptr,pad.chromatic);incoming_midi_=false;if(pad.kit_pad<16)record_kit_hit(pad.track,pad.kit_pad,pad.velocity);if(v){for(auto* child=v;child;child=child->layer_peer){child->received_channel=pad.channel;child->input_note=pad.note;child->oscillator.hold_daisy();}if(pad.kit_pad>=16)record_note(pad.track,note,pad.velocity,pad.channel,true,pad.chromatic,pad.native_drum);pad.recorded_note=uint8_t(note);pad.gate_due=sample_count_+gate;}}
 refresh_repeat_gate();
}

void Engine::release_midi_channel(unsigned t,uint16_t channel,bool immediate){
 for(uint32_t mask=poly_track_mask_[t];mask;mask&=mask-1){
  auto& poly=poly_voices_[unsigned(__builtin_ctz(mask))];
  if(!poly.sequenced)release_poly_key(poly,255,channel,immediate);
 }
 auto& voice=voices_[t];
 if(voice.received_channel==channel){note_off_main(t);if(immediate){voice.sampler.stop();voice.env=0;}}
}
}
