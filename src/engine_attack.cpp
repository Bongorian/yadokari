#include "drum_gm.h"
#include "engine.h"
#include "audio_render_slot.h"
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
static float plaits_target(const ProjectState& project, const ConstTrackView& state, unsigned t,
                           const GestureOverlay& gesture, unsigned i, float base) {
  const auto id = engine_target(Instrument::PlaitsMacro, i);
  ParameterValue result{base, 0};
  apply_target_morph(result, project, state, t, id, &gesture);
  return clamp_target(id, result.value);
}

void Engine::publish_texture_attack(uint64_t next_step) {
  // The normal event scan already found the earliest deadline. Inspect
  // individual tracks only in the final 3 ms, including unprepared hits.
  // Count requests, since admission itself is part of the work at onset.
  const uint64_t end = sample_count_ + 6 * AudioRenderSlot::block;
  unsigned hits = 0;
  if (playing_ && next_step < end) {
    for (unsigned t = 0; t < kTracks && hits < 4; ++t) {
      const auto& r = runtime_[t];
      if (!r.playing || r.due >= end || (audio_lane_mask_ & (1u << t))) continue;
      const auto& state = track(t);
      if (state.instrument == Instrument::Texture && state.steps[r.position].enabled) ++hits;
    }
  }
  const bool pending = hits >= 4;
  if (texture_attack_pending() != pending)
    __atomic_store_n(&texture_attack_pending_, unsigned(pending), __ATOMIC_RELAXED);
}

void Engine::prepare_attack(size_t frames) {
  // One track per quantum, starting one full sweep before the grid.
  // A command can discard the whole sweep at constant cost. Missed work
  // (including the first beat) always falls through to live resolution.
  const unsigned t = attack_cursor_;
  attack_cursor_ = (t + 1) % kTracks;
  const unsigned bit = 1u << t;
  const auto& r = runtime_[t];
  if (!r.playing || r.follow_due || r.due <= sample_count_ || r.due - sample_count_ < frames ||
      r.due - sample_count_ > frames * (kTracks + 1) || (audio_lane_mask_ & bit) || control_all_ ||
      gesture_playing_ || gesture_overlay_.count || gesture_overlay_.morph_active || scene_blend_.includes(t))
    return;
  prepared_attacks_ &= ~bit;
  const auto& base = track(t);
  const auto engine = base.instrument;
  const bool kit = engine == Instrument::DrumKit;
  const auto& step = base.steps[r.position];
  if (!kit && engine != Instrument::PlaitsMacro && engine != Instrument::Texture &&
      engine != Instrument::Resonator)
    return;
  if (base.mutation.amount || base.mod_routes.count || base.frozen_asset < kSampleAssets ||
      (!kit && (!step.enabled || step.sound < kPresetSlots || step.slide())))
    return;
  for (const auto& lock : step.locks)
    if (lock.enabled && !(kit && bus_or_master_parameter(lock.id))) return;
  for (const auto& lane : base.automation)
    if (lane.enabled) return;
  for (unsigned i = 0; i < 8; ++i) {
    if (gesture_overlay_.macro_active[i]) return;
    if (!project_->macros[i].active) continue;
    for (const auto& route : project_->macros[i].routes)
      if (route.enabled && (route.tracks & bit) &&
          (route.source != ModSource::Macro || engine_target(route.parameter)))
        return;
  }
  auto& plan = attacks_[t];
  plan.due = r.due;
  plan.serial = r.step_serial + 1;
  plan.pattern = r.pattern;
  plan.position = r.position;
  plan.instrument = engine;
  plan.chord.count = 0;
  plan.chord.root_pitch = 255;
  if (!kit && !base.arp_mode && !base.lanes_enabled) {
    const int root = bounded(int(base.root_note) + int(step.note) + int(song_transpose_) - 60, 0, 127);
    build_chord(plan.chord, t, root, step, accumulated_pitch(base.accumulator, r.cycle),
                base.accumulator.scale_degrees, engine);
  }
  if (kit) {
    auto& lanes = kit_plan_[t];
    if (lanes.pattern != r.pattern || lanes.position != r.position) return;
    // Macro and morph edits invalidate the revision too. Refresh only the
    // enabled mask here. Negative-offset notes may have already sounded.
    if (lanes.revision != cc_generation_) {
      uint16_t enabled = 0;
      for (unsigned pad = 0; pad < 16; ++pad)
        if (base.kit.steps[pad][r.position].enabled) enabled |= uint16_t(1u << pad);
      lanes.enabled = enabled;
      lanes.revision = cc_generation_;
    }
    // Fetch the following column here too, while the adjacent step in
    // each pad lane is hot. The real advance validates the prediction.
    plan.next_position =
        base.direction == PlaybackDirection::Forward
            ? (r.position + 1 >= base.length ? 0 : r.position + 1)
            : (base.direction == PlaybackDirection::Reverse ? (r.position ? r.position - 1 : base.length - 1)
                                                            : 255);
    plan.next_enabled = plan.next_early = 0;
    if (plan.next_position < base.length) {
      for (unsigned pad = 0; pad < 16; ++pad) {
        const auto& next = base.kit.steps[pad][plan.next_position];
        if (!next.enabled) continue;
        plan.next_enabled |= uint16_t(1u << pad);
        if (next.microtiming < 0) plan.next_early |= uint16_t(1u << pad);
      }
    }
    plan.pad = 255;
    plan.repeats = 0;
    if (!lanes.enabled) {
      prepared_attacks_ |= bit;
      return;
    }
    // Prepare relative ratchet spacing and the absolute first deadline.
    // Selection, probability and negative offsets stay with the live grid.
    plan.period = step_period(t) >> 32;
    if (!plan.period) plan.period = 1;
    for (unsigned mask = lanes.enabled; mask; mask &= mask - 1) {
      const unsigned pad = unsigned(__builtin_ctz(mask));
      const auto& hit = base.kit.steps[pad][r.position];
      if (hit.microtiming < 0 || !hit.ratchet) continue;
      auto& next = plan.hits[pad];
      next.step = uint8_t(r.position);
      next.velocity = hit.velocity;
      next.remaining = hit.ratchet;
      next.period = plan.period / hit.ratchet;
      if (!next.period) next.period = 1;
      next.due = plan.due + uint64_t(hit.microtiming) * plan.period / 96;
      plan.repeats |= uint16_t(1u << pad);
    }
    if (!plan.repeats) {
      prepared_attacks_ |= bit;
      return;
    }
    plan.pad = uint8_t(__builtin_ctz(plan.repeats));
    const auto& hit = base.kit.steps[plan.pad][r.position];

    uint8_t locks[9];
    kit_hit_locks(&hit, locks);
    const ModRuntime mod{};
    const KitControlSources controls{
        step.locks, unsigned(r.automation_tick), true, gesture_overlay_, r.pattern, false, 0, 0, mod};
    resolve_kit_targets(*project_, base, t, plan.pad, controls, locks, plan.insert, plan.mix);
  } else if (engine == Instrument::PlaitsMacro) {
    const ConstTrackView state(base);
    for (unsigned i = 0; i < 6; ++i)
      plan.patch[i] = plaits_target(*project_, state, t, gesture_overlay_, i,
                                    i == 5 ? float(base.plaits_model) : base.engine_parameters[i]);
  } else {
    const float* values = engine == Instrument::Texture ? base.texture.values : base.resonator.values;
    plan.patch[12] = 0; // Shared TEXTURE input is resolved at the DSP boundary.
    if (!resolve_unlayered_engine(*project_, base, t, engine, step.locks, true, &gesture_overlay_, r.pattern,
                                  false, 0, values, plan.patch))
      return;
  }
  // Resolve the last sounding pitch once per preparation slot. The
  // sympathetic bank queues the other chord members before this note.
  plan.prepared_hz = 0;
  if (!kit && plan.chord.root_pitch < 128 &&
      (engine == Instrument::PlaitsMacro || native_budget_.held(t))) {
    const auto& chord = plan.chord;
    const unsigned note = engine == Instrument::Resonator && chord.count
                              ? chord.pitches[chord.count - 1] : chord.root_pitch;
    if (note < 128) {
      plan.prepared_pitch = float(note) + project_->tuning[note % 12] / 100 + voices_[t].pitch_bend;
      plan.prepared_hz = 440.0f * powf(2.0f, (plan.prepared_pitch - 69.0f) / 12.0f);
    }
  }
  prepared_attacks_ |= bit;
}
} // namespace groove
