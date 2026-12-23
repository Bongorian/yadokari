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
  int heard[kStepNotes] = {effective(note)};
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
  if (!trigger(t, velocity, note, &step, nullptr, accumulator, degrees)) return;
  if (!live_poly_capable(actual) && actual != Instrument::ExternalMidi) return;
  bool chord = false;
  for (uint8_t n : step.chord) chord |= n < 128;
  if (!chord) return;
  const auto& rt = runtime_[t];
  const auto& attack = attacks_[t];
  const auto& prepared = attack.chord;
  const bool valid = (prepared_attacks_ & (1u << t)) && prepared.count && attack.serial == rt.step_serial &&
                     attack.pattern == rt.pattern && attack.position == rt.last_step &&
                     attack.instrument == actual && &step == &rt.effective_step && prepared.note == note &&
                     prepared.accumulator == accumulator && prepared.degrees == degrees;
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
