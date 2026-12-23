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
bool Engine::slide_voice(unsigned t, unsigned velocity, int note, const StepState& step, ConstTrackView state,
                         int accumulator, bool degrees) {
  auto& v = voices_[t];
  const auto& r = runtime_[t];
  ++v.voice_epoch;
  if (!velocity || !v.step_mono || v.released || v.a <= 0 || state.arp_mode || !step_monophonic(step) ||
      v.step_sound != step.sound || v.instrument != unsigned(state.instrument) ||
      !step_legato_engine(state.instrument) || v.source_pattern != r.pattern)
    return false;
  if (note < 0) note = state.root_note;
  note = step.chromatic ? bounded(note + int(state.transpose), 0, 127) : transform_note(note, state);
  note = degrees ? scale_move(note, accumulator, state) : bounded(note + accumulator, 0, 127);
  float target =
      440.0f * powf(2.0f, (float(note) + project_->tuning[note % 12] / 100 + v.pitch_bend - 69) / 12);
  capture_voice_off(v);
  v.step_pitch.start(v.frequency, target, rate_);
  v.note = uint8_t(note);
  v.input_note = uint8_t(note);
  v.step_accent = step.accent();
  v.tie_pending = false;
  unsigned scaled = unsigned(float(velocity) * state.velocity_scale);
  v.a = float(scaled > 127 ? 127 : scaled) / 127;
  uint64_t length = ((r.retrigger_period * step.gate) / (96 * r.retrigger_count)) >> 32;
  v.off_at = sample_count_ + (length ? length : 1);
  capture_voice_on(v, t, scaled > 127 ? 127 : scaled);
  event(EngineEventType::Note, uint8_t(t), v.note);
  return true;
}
bool Engine::hold_for_slide(unsigned t, Voice& v) {
  auto& r = runtime_[t];
  const auto state = track(t);
  if (!playing_ || !r.playing || r.follow_due || v.tie_pending || !v.step_mono || v.released ||
      !step_legato_engine(Instrument(v.instrument)) || state.arp_mode || audio_muted(t) ||
      (audio_has_solo() && !audio_solo_track(t)) || v.source_pattern != r.pattern || sample_count_ >= r.due)
    return false;
  const auto next = mutation_step(state, r.position);
  Instrument actual = next.sound < kPresetSlots ? project_->sounds[next.sound].instrument : state.instrument;
  if (!next.slide() || !next.enabled || !next.probability || next.sound != v.step_sound ||
      unsigned(actual) != v.instrument || !step_monophonic(next) ||
      !step_condition_passes(next, r.cycle, fill_) ||
      step_probability_draw(project_->random_seed, t, r.pattern, r.automation_tick) >= next.probability)
    return false;
  const auto& a = state.accumulator;
  uint32_t cycle = a.reset ? r.cycle % a.reset : r.cycle;
  int velocity =
      state.lanes_enabled ? state.lanes[1].values[lane_cell(state.lanes[1], r.lane_triggers)] : next.velocity;
  if (int64_t(velocity) + int64_t(cycle) * a.velocity +
          groove_velocity(state.groove, r.position) * state.groove.amount / 100 <=
      0)
    return false;
  v.tie_pending = true;
  v.off_at = r.due + 1;
  return true;
}
void Engine::build_chord(ChordPlan& plan, unsigned t, int note, const StepState& step, int accumulator,
                         bool degrees, Instrument actual) {
  plan.note = note;
  plan.accumulator = accumulator;
  plan.degrees = degrees;
  plan.count = 0;
  const auto& state = track(t);
  auto effective = [&](int input) {
    int value = step.chromatic ? bounded(input + state.transpose, 0, 127) : transform_note(input, state);
    return degrees ? scale_move(value, accumulator, state) : bounded(value + accumulator, 0, 127);
  };
  plan.root_pitch = uint8_t(effective(note));
  int heard[kStepNotes] = {plan.root_pitch};
  unsigned count = 1;
  const auto limit = chord_voice_limit(actual, step.sound < kPresetSlots ? project_->sounds[step.sound].model
                                                                         : state.plaits_model);
  for (uint8_t chord_note : step.chord) {
    if (chord_note >= 128 || count >= limit) continue;
    int next = bounded(int(state.root_note) + int(chord_note) - 60, 0, 127), pitch = effective(next);
    bool duplicate = false;
    for (unsigned i = 0; i < count; ++i) duplicate |= heard[i] == pitch;
    if (duplicate) continue;
    heard[count++] = pitch;
    plan.inputs[plan.count] = uint8_t(next);
    plan.pitches[plan.count++] = uint8_t(pitch);
  }
}
// Reuse only a matching main voice. Keep admission, modulation edits,
// polyphonic allocation and non-grid events on the general trigger path.
bool Engine::retrigger_prepared(unsigned t, unsigned velocity, const StepState& step, const ChordPlan& notes) {
  auto& v = voices_[t];
  const auto& state = track(t);
  const auto& attack = attacks_[t];
  const auto engine = attack.instrument;
  if (attack.due != sample_count_ || step.sound < kPresetSlots || step.slide() || twin_isolated_ ||
      t == twin_prepare_track_ || audition_triggering_ || (audio_lane_mask_ & (1u << t)) ||
      v.instrument != unsigned(engine) || v.sound_locked || v.midi_note || gesture_playing_ ||
      gesture_overlay_.count || gesture_overlay_.morph_active || scene_blend_.includes(t))
    return false;
  if (engine == Instrument::PlaitsMacro) {
    if (!plaits_ || !poly_plaits_ || poly_track_mask_[t] || !step_monophonic(step)) return false;
  } else {
    if (!native_budget_.held(t) || (native_refused_mask() & (1u << t)) || !unmodulated_track(t))
      return false;
    if (engine == Instrument::Texture) {
      // The input bus belongs to the live strip, not the attack patch.
      if (!textures_ || !v.voice_instance || v.kit_pad < 16 || __builtin_memcmp(state.texture.values, native_values_[t], sizeof state.texture.values))
        return false;
    } else if (engine != Instrument::Resonator || !resonators_ || !notes.count ||
               !resonators_[t].can_trigger(1 + notes.count) ||
               __builtin_memcmp(attack.patch, native_values_[t], sizeof state.resonator.values))
      return false;
  }

  RenderEventScope audit(render_audit_, event_work_, RenderAudit::TriggerWork);
  auto& r = runtime_[t];
  va_candidates_dirty_ = true;
  velocity = velocity > 127 ? 127 : velocity;
  r.last_velocity = float(velocity) / 127.0f;
  velocity = unsigned(float(velocity) * state.velocity_scale);
  if (velocity > 127) velocity = 127;
  note_off_main(t);
  v.last_l = v.last_r = 0;
  v.source_pattern = r.pattern;
  v.model = engine == Instrument::PlaitsMacro ? uint8_t(attack.patch[5]) : state.plaits_model;
  v.sampler_source_epoch = sampler_source_epoch_[t];
  v.sample_slot = state.sample_slot;
  v.looping = state.sample_loop;
  v.channel = state.midi_channel;
  v.received_channel = 65535;
  if (engine == Instrument::Resonator) v.resonator_state = state.resonator;
  if (engine == Instrument::Texture) v.texture_state = state.texture;
  for (unsigned i = 0; i < 5; ++i) {
    v.base_parameters[i] = state.engine_parameters[i];
    v.targets[i] = v.parameters[i] = engine == Instrument::PlaitsMacro ? attack.patch[i] : v.base_parameters[i];
  }
  v.step_pitch.reset();
  v.tie_pending = false;
  v.step_mono = step_monophonic(step);
  v.step_accent = step.accent();
  v.step_sound = step.sound;
  v.a = float(velocity) / 127.0f;
  v.env = velocity ? 1 : 0;
  v.released = false;
  v.off_at = step_gate_end(t, step);
  // TEXTURE takes a single trigger even if the grid stores chord tones.
  const unsigned extra = engine == Instrument::Resonator ? notes.count : 0;
  v.input_note = extra ? notes.inputs[extra - 1] : uint8_t(notes.note);
  // Each additional note closes the previous capture and replaces the
  // main voice. Queue space was checked before changing any state.
  v.voice_epoch += 1 + 2 * extra;
  v.voice_instance += 1 + extra;
  float pitch = 0;
  for (unsigned i = 0; i <= extra; ++i) {
    if (i && v.capture_note) capture_voice_off(v);
    v.note = i ? notes.pitches[i - 1] : notes.root_pitch;
    pitch = float(v.note) + project_->tuning[v.note % 12] / 100;
    if (engine == Instrument::Resonator) {
      resonators_[t].reseed(next_event_seed(t, v.note));
      resonators_[t].trigger(pitch);
    } else if (engine == Instrument::Texture) {
      suspended_textures_ &= uint16_t(~(1u << t));
      textures_[t].reseed(next_event_seed(t, v.note));
      textures_[t].trigger();
    } else {
      auto& dsp = plaits_[t];
      dsp.set_model(v.model);
      dsp.set_note_float(pitch + v.pitch_bend);
      for (unsigned p = 0; p < 5; ++p) dsp.set_parameter(p, v.parameters[p]);
      dsp.trigger(uint8_t(velocity), true);
    }
    if (midi_capture_active_ && midi_capture_internal_) capture_voice_on(v, t, velocity);
    event(EngineEventType::Note, uint8_t(t), v.note);
  }
  // Bend and tuning may change between preparation and the actual onset.
  const float sounding = pitch + v.pitch_bend;
  v.frequency = engine == Instrument::Texture && attack.texture_hz && attack.texture_pitch == sounding
                    ? attack.texture_hz
                    : 440.0f * powf(2.0f, (sounding - 69.0f) / 12.0f);
  return true;
}
void Engine::trigger_step_chord(unsigned t, unsigned velocity, int note, const StepState& step, int accumulator,
                                bool degrees) {
  if (!release_sequence(t)) return;
  Instrument actual = step.sound < kPresetSlots ? project_->sounds[step.sound].instrument : track(t).instrument;
  if (actual == Instrument::Chimera &&
      chimera_voice_mode(step.sound < kPresetSlots ? project_->sounds[step.sound].chimera : track(t).chimera) !=
          ChimeraPoly) {
    int last = note;
    for (uint8_t chord_note : step.chord)
      if (chord_note < 128)
        last = bounded(int(track(t).root_note) + int(chord_note) + int(song_transpose_) - 60, 0, 127);
    trigger(t, velocity, last, &step, nullptr, accumulator, degrees);
    return;
  }
  const auto& rt = runtime_[t];
  const auto& attack = attacks_[t];
  const auto& prepared = attack.chord;
  const bool valid = (prepared_attacks_ & (1u << t)) && prepared.root_pitch < 128 && attack.serial == rt.step_serial &&
                     attack.pattern == rt.pattern && attack.position == rt.last_step &&
                     attack.instrument == actual && &step == &rt.effective_step && prepared.note == note &&
                     prepared.accumulator == accumulator && prepared.degrees == degrees;
  if (valid && retrigger_prepared(t, velocity, step, prepared)) return;
  if (!trigger(t, velocity, note, &step, nullptr, accumulator, degrees)) return;
  if (!live_poly_capable(actual) && actual != Instrument::ExternalMidi) return;
  bool chord = false;
  for (uint8_t n : step.chord) chord |= n < 128;
  if (!chord) return;
  ChordPlan live;
  if (!valid) build_chord(live, t, note, step, accumulator, degrees, actual);
  const auto& notes = valid ? prepared : live;
  const auto& state = track(t);
  // Rings plays a chord through one Part. The first trigger has already
  // resolved and reserved the static patch. Queue subsequent strums on that
  // same Part, retaining the seed, gate, capture and UI event of each note.
  const bool strums = actual == Instrument::Resonator && step.sound >= kPresetSlots && !twin_isolated_ &&
                      !audition_triggering_ && unmodulated_track(t);
  for (unsigned i = 0; i < notes.count; ++i) {
    const int next = notes.inputs[i], pitch = notes.pitches[i];
    if (!strums) {
      trigger(t, velocity, next, &step, nullptr, accumulator, degrees, true);
      continue;
    }
    auto& v = voices_[t];
    const auto gate = v.off_at;
    note_off_main(t);
    ++v.voice_epoch;
    ++v.voice_instance;
    v.input_note = uint8_t(next);
    v.note = uint8_t(pitch);
    const float tuning = project_->tuning[pitch % 12] / 100;
    v.frequency = 440.0f * powf(2.0f, (float(pitch) + tuning + v.pitch_bend - 69.0f) / 12.0f);
    auto& part = resonators_[t];
    part.reseed(next_event_seed(t, unsigned(pitch)));
    if (!part.trigger(float(pitch) + tuning)) continue;
    v.released = false;
    v.off_at = gate;
    const unsigned scaled = unsigned(float(velocity > 127 ? 127 : velocity) * state.velocity_scale);
    capture_voice_on(v, t, scaled > 127 ? 127 : scaled);
    event(EngineEventType::Note, uint8_t(t), v.note);
  }
}
// Transform and deduplicate before ordering, so scale quantization cannot generate duplicate pitches.
void Engine::trigger_step_arp(unsigned t, unsigned velocity, int note, const StepState& step, int accumulator,
                              bool degrees, unsigned index) {
  const auto& state = track(t);
  struct Choice {
    uint8_t input, pitch;
  };
  Choice choices[kStepNotes * 4];
  unsigned count = 0;
  for (unsigned oct = 0; oct < state.arp_octaves; ++oct)
    for (unsigned n = 0; n < kStepNotes; ++n) {
      int source = n ? step.chord[n - 1] : step.note;
      if (source >= 128) continue;
      int input = bounded(int(state.root_note) + source - 60, 0, 127) + int(oct) * 12;
      if (input > 127) continue;
      int pitch = (step.chromatic ? bounded(input + state.transpose, 0, 127) : transform_note(input, state));
      pitch = degrees ? scale_move(pitch, accumulator, state) : bounded(pitch + accumulator, 0, 127);
      bool duplicate = false;
      for (unsigned i = 0; i < count; ++i) duplicate |= choices[i].pitch == pitch;
      if (!duplicate) choices[count++] = {uint8_t(input), uint8_t(pitch)};
    }
  if (!count) {
    return;
  }
  for (unsigned i = 1; i < count; ++i) {
    Choice key = choices[i];
    unsigned j = i;
    while (j && choices[j - 1].pitch > key.pitch) {
      choices[j] = choices[j - 1];
      --j;
    }
    choices[j] = key;
  }
  unsigned selected = 0;
  switch (state.arp_mode) {
  case 2:
    selected = count - 1 - index % count;
    break;
  case 3:
    if (count > 1) {
      unsigned phase = index % (2 * count - 2);
      selected = phase < count ? phase : 2 * count - 2 - phase;
    }
    break;
  case 4:
    selected = next_random(runtime_[t].arp_random) % count;
    break;
  default:
    selected = index % count;
    break;
  }
  if (!release_sequence(t)) {
    return;
  }
  trigger(t, velocity, choices[selected].input, &step, nullptr, accumulator, degrees);
}
} // namespace groove
