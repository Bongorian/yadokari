#include "drum_gm.h"
#include "engine.h"
#include "alloc_policy.h"
#include "pcm_output.h"
#include "note_transform.h"
#include "instrument_math.h"
#include <math.h>
namespace groove {
void Engine::prepare_render_control(size_t frames, unsigned& attacks, bool& snapshot_applied) {
  // Retire queued note-offs before accepting new notes on the same channel.
  for (auto& pad : local_midi_) {
    for (auto& n : pad) {
      if (n.held && n.releasing && midi(uint8_t(0x80 | n.channel), n.note, 0)) {
        n.held = false;
      }
    }
  }
  for (unsigned t = 0; t < 16; ++t) {
    if (pending_midi_off_ & (1u << t)) {
      note_off_main(t);
    }
  }
  for (uint32_t mask = poly_active_; mask; mask &= mask - 1) {
    auto& p = poly_voices_[__builtin_ctz(mask)];
    if (p.pending) {
      release_poly(p);
    }
  }
  bool score_changed = chimera_speech_.consume();
  bool launched = false;
  bool timing_changed = score_changed;
  for (unsigned n = 0; n < 255; ++n) {
    const CommandState* front = commands_->peek_front();
    if (!front) {
      break;
    }
    // A browser audition has no musical timestamp. Give a same-block scene
    // launch the worker quantum, provided no other queued control would wait.
    // This defers the lone preview by at most one millisecond.
    if (launched && frames && frames <= rate_ / 1000 && front->type == CommandType::PreviewPreset &&
        commands_->front_is_last()) {
      break;
    }
    if (front->type == CommandType::Trigger || front->type == CommandType::LocalPad ||
        (front->type == CommandType::MidiInput && (front->value & 0xf0) == 0x90 && front->scalar > 0)) {
      ++attacks;
    }
    launched |= front->type == CommandType::LaunchScene && !front->step;
    const SoundState* payload = nullptr;
    if (carries_sound(front->type)) {
      if (!sound_commands_->pop(*sound_command_consumer_)) {
        __atomic_store_n(&project_event_loss_, 1, __ATOMIC_RELEASE);
        commands_->pop_advance();
        continue;
      }
      payload = sound_command_consumer_;
    }
    if (front->restore_morph && !morph_commands_->pop(*morph_command_consumer_)) {
      __atomic_store_n(&project_event_loss_, 1, __ATOMIC_RELEASE);
      commands_->pop_advance();
      continue;
    }
    snapshot_applied |= front->type == CommandType::ApplySnapshot;
    auto audit_at = render_audit_.command_begin();
    command(*front, payload);
    render_audit_.command_end(audit_at, unsigned(front->type), front->track);
    commands_->pop_advance();
    timing_changed = true;
  }
  if (__atomic_exchange_n(&stop_requested_, 0, __ATOMIC_ACQUIRE)) {
    command({CommandType::Stop, 0, 0, 0});
    timing_changed = true;
  }
  if (__atomic_exchange_n(&panic_requested_, 0, __ATOMIC_ACQUIRE)) {
    auto audit_at = render_audit_.command_begin();
    command({CommandType::Panic, 0, 0, 0});
    render_audit_.command_end(audit_at, unsigned(CommandType::Panic), 0);
    timing_changed = true;
  }
  if (stem_start_pending_ || stems_.running()) {
    stems_.check_cancel();
  }
  consume_freeze_capture();
  // A reconnect snapshot must not echo a slave clock. In master mode reserve
  // the complete SPP/Continue pair before sending either part.
  if (transport_resend_) {
    if (external_clock_) {
      transport_resend_ = false;
    } else if (midi_events_.free_space() >= (playing_ ? 2u : 1u)) {
      if (playing_) {
        midi(0xf2, uint8_t(song_position_ & 127), uint8_t(song_position_ >> 7));
        midi(0xfb, 0, 0, 1);
      } else {
        midi(0xfc, 0, 0, 1);
      }
      transport_resend_ = false;
    }
  }
  // Cache rational periods and deadlines at the control boundary rather than
  // performing sixteen 64-bit divisions at every audio sample.
  // A strip sweep can queue many positions before one audio callback. Apply
  // only the latest position and spread target recomputation across callbacks.
  // WT reads its scoped matrix at each 32-sample voice boundary. Scheduling
  // track mixer, MIDI and insert refreshes for the same routes duplicates work.
  for (const auto& macro : project_->macros) {
    if (macro.active) {
      for (const auto& route : macro.routes) {
        if (!route.enabled || route.source == ModSource::Macro) {
          continue;
        }
        if (engine_target(route.parameter) && target_engine(route.parameter) == Instrument::Wavetable) {
          continue;
        }
        control_refresh_mask_ |= route.tracks;
      }
    }
  }
  for (unsigned t = 0; t < kTracks; ++t) {
    const auto& state = track(t);
    const auto& voice = voices_[t];
    if ((state.mod_routes.count && state.instrument != Instrument::Wavetable) ||
        (voice.sound_locked && voice.locked_routes.count &&
         voice.instrument != unsigned(Instrument::Wavetable))) {
      control_refresh_mask_ |= uint16_t(1u << t);
    }
  }
  for (uint32_t mask = poly_active_; mask; mask &= mask - 1) {
    const auto& slot = poly_voices_[__builtin_ctz(mask)];
    if (slot.voice.sound_locked && slot.voice.locked_routes.count &&
        slot.voice.instrument != unsigned(Instrument::Wavetable)) {
      control_refresh_mask_ |= uint16_t(1u << slot.owner);
    }
  }
  if (scene_blend_.duration) {
    update_scene_blend();
  }
  for (unsigned budget = 0; budget < 2 && control_refresh_mask_; ++budget) {
    unsigned t = control_refresh_cursor_;
    while (!(control_refresh_mask_ & (1u << t))) {
      t = (t + 1) & 15;
    }
    control_refresh_cursor_ = uint8_t((t + 1) & 15);
    control_refresh_mask_ &= uint16_t(~(1u << t));
    // Populate the same static strip fingerprint as a grid event. The
    // control pass must still apply held locks and dynamic modulation.
    if (runtime_[t].playing && (track(t).instrument == Instrument::DrumKit ||
                                track(t).instrument == Instrument::PlaitsMacro)) {
      refresh_parameters_step(t, nullptr, true);
    } else {
      refresh_parameters(t);
    }
  }
  for (unsigned t = 0; t < 16; ++t) {
    if (timing_changed) {
      update_timing(t);
    }
    refresh_cc(t);
    if ((expression_resend_mask_ & (1u << t)) && refresh_expression(t)) {
      expression_resend_mask_ &= uint16_t(~(1u << t));
    }
  }
  // Step and explicit parameter changes already refresh effects at their
  // boundary. A 200 Hz pass is sufficient for continuous morph targets.
  if (sample_count_ >= effects_refresh_due_) {
    refresh_effects();
    effects_refresh_due_ = sample_count_ + rate_ / 200;
  }
  for (unsigned ch = 0; ch < 16; ++ch) {
    if (panic_channels_ & (1u << ch)) {
      if (!midi(uint8_t(0xb0 | ch), 120, 0)) {
        break;
      }
      panic_channels_ &= uint16_t(~(1u << ch));
    }
  }
  if (__atomic_load_n(&capture_state_, __ATOMIC_ACQUIRE) == 1) {
    capture_frozen_ = capture_active_;
    capture_active_ ^= 1;
    captures_[capture_active_].reset();
    __atomic_store_n(&capture_state_, 2, __ATOMIC_RELEASE);
    event(EngineEventType::CaptureReady, 0, 0);
  }
}
// Prepare only immutable notification values. The track mount and every audible
// action remain at the original sample; one unpublished 16KiB span is the limit.
void Engine::prepare_sound_payloads() {
  if (!attached_payload_) {
    return;
  }
  if (sound_payload_plan_dirty_) {
    uint16_t wanted[48];
    unsigned count = 0;
    const auto& song = project_->song;
    unsigned next = 0;
    if (playing_ && !song_armed_) {
      next = song_section_ + 1;
      if (next >= song.length) {
        next = song.loop ? 0 : song_section_;
      }
    }
    for (unsigned t = 0; t < 16; ++t) {
      const auto& twin = project_->twins[t];
      if ((twin_pending_ & (1u << t)) && twin.prepared()) {
        wanted[count++] = twin.active ? twin.source : twin.sampled;
      }
      unsigned slot = track_views_.at(runtime_[t].pattern, t).sound_override;
      if (slot < kPresetSlots) {
        wanted[count++] = uint16_t(slot);
      }
      unsigned pattern = runtime_[t].pattern;
      if (pending_pattern_[t] >= 0) {
        pattern = unsigned(pending_pattern_[t]);
      } else if (pending_scene_ >= 0) {
        pattern = project_->scenes[unsigned(pending_scene_)].pattern_for_track[t];
      } else if (song.enabled && song.length && next < song.length) {
        const auto& section = song.sections[next];
        pattern = section.ticks ? section.patterns[t] : project_->scenes[section.scene].pattern_for_track[t];
      }
      slot = track_views_.at(pattern, t).sound_override;
      if (slot < kPresetSlots) {
        wanted[count++] = uint16_t(slot);
      }
    }
    attached_payload_->request_prepare(wanted, count, sound_payload_epoch_);
    sound_payload_plan_dirty_ = false;
  }
  attached_payload_->prepare_one(project_->sounds, sound_payload_epoch_);
}

// Canonical voice addresses remain stable; only typed private VA state is copied.
// Cache an empty VA order until ownership/trigger/command changes. Populated
// orders still rebuild every quantum, including naturally finished envelopes.
void Engine::prepare_va_candidates() {
  if (!va_candidates_dirty_ && !va_candidate_count_) {
    return;
  }
  va_candidates_dirty_ = false;
  va_candidate_count_ = 0;
  if (!va_helper_) {
    return;
  }
  for (unsigned t = 0; t < 16; ++t) {
    auto& v = voices_[t];
    if (!(audio_lane_mask_ & (1u << t)) && v.instrument == unsigned(Instrument::VirtualAnalog) && v.env > 0) {
      va_candidates_[va_candidate_count_++] = {&v, t};
    }
    for (uint32_t mask = poly_track_mask_[t]; mask; mask &= mask - 1) {
      auto& p = poly_voices_[unsigned(__builtin_ctz(mask))];
      if (!p.pending && p.owner < 16 && p.voice.instrument == unsigned(Instrument::VirtualAnalog) &&
          p.voice.env > 0) {
        va_candidates_[va_candidate_count_++] = {&p.voice, 16 + unsigned(__builtin_ctz(mask))};
      }
    }
  }
}
void Engine::dispatch_va_samples() {
  if (!va_helper_->begin(sample_count_, generation_)) {
    return;
  }
  VaCandidate chosen[VaSampleSlot::capacity + 3];
  unsigned count = 0;
  for (unsigned n = va_candidate_count_; n && count < VaSampleSlot::capacity + 3;) {
    auto candidate = va_candidates_[--n];
    auto* v = candidate.voice;
    if (v->instrument == unsigned(Instrument::VirtualAnalog) && v->env > 0 &&
        !(bundle_tracking_ready_ && bundle_job_[candidate.key] >= 0) &&
        (!v->off_at || sample_count_ < v->off_at) && VaSampleSlot::eligible(v->oscillator.dual)) {
      chosen[count++] = candidate;
    }
  }
  count = VaSampleSlot::selected_count(count);
  // Give the helper the earliest of the selected late voices first. Mixing and
  // all FX stay in the canonical order, including Layer gains / pan and Kit FX.
  while (count) {
    const auto c = chosen[--count];
    auto* v = c.voice;
    uint64_t age = c.key < 16 ? 0 : poly_voices_[c.key - 16].age;
    unsigned job = va_helper_->add(v, v->oscillator.dual, v->frequency, !v->released, age, c.key);
    if (job < VaSampleSlot::capacity) {
      va_job_[c.key] = uint8_t(job);
      va_job_sample_[c.key] = sample_count_;
    }
  }
  va_helper_->publish();
}

bool Engine::refresh_parameters_step(unsigned t, const StepState* step, bool control) {
  auto& r = runtime_[t];
  const auto& state = track(t);
  bool gesture_live = gesture_overlay_.count || gesture_overlay_.morph_active;
  for (bool b : gesture_overlay_.macro_active) {
    gesture_live = gesture_live || b;
  }
  auto apply = [&]() {
    if (!control && !step) {
      for (auto& lock : r.active_locks) {
        lock.enabled = false;
      }
    }
    refresh_parameters(t, step);
  };
  if (gesture_live || (control_refresh_mask_ & (1u << t)) || scene_blend_.includes(t)) {
    // A live edit replaces active_locks even when we skip the fingerprint.
    r.step_fp_valid = false;
    apply();
    return true;
  }
  uint64_t h = 1469598103934665603ULL;
  auto mix = [&](uint64_t v) {
    h ^= v;
    h *= 1099511628211ULL;
  };
  auto mixf = [&](float f) {
    uint32_t u;
    __builtin_memcpy(&u, &f, 4);
    mix(u);
  };
  // Kit hits resolve their own pad locks at trigger time. With no
  // cell-dependent modulation, a new grid position alone does not change
  // the strip or the targets of every sustained pad in the kit.
  // Physical voices resolve their patch at each DSP boundary. The strip
  // is independent of grid position while its sources are static.
  const auto& voice = voices_[t];
  // An unadmitted Rings track has no main voice to refresh. Its strip
  // still follows edits, modulation and locks. Invalidate on admission.
  const bool waiting = state.instrument == Instrument::Resonator &&
                       voice.instrument == unsigned(Instrument::Empty) &&
                       (native_refused_mask() & (1u << t));
  const bool native = (state.instrument == Instrument::Resonator || state.instrument == Instrument::Texture) &&
                      !poly_track_mask_[t] && !voice.sound_locked &&
                      (waiting || voice.instrument == unsigned(state.instrument)) && !project_->morph_enabled &&
                      !control_all_ && t != live_record_restart_track_;
  // A single Plaits voice with a stable patch has no cell-local strip
  // state. Trigger still resolves the note, model and patch on every hit.
  // Keep the full path for sound locks, held polyphony and dynamic sources.
  const bool plaits = state.instrument == Instrument::PlaitsMacro && !poly_track_mask_[t] &&
                      voice.instrument == unsigned(state.instrument) && !voice.sound_locked &&
                      (!step || (step->sound >= kPresetSlots && !step->slide())) &&
                      t != live_record_restart_track_;
  bool cell_dependent = (!native && !plaits && state.instrument != Instrument::DrumKit) || state.mod_routes.count;
  if (!cell_dependent && r.automation_live) {
    for (const auto& lane : state.automation) {
      cell_dependent |= lane.enabled;
    }
  }
  if (!cell_dependent) {
    for (const auto& macro : project_->macros) {
      if (!macro.active) {
        continue;
      }
      for (const auto& route : macro.routes) {
        if (route.enabled && route.source != ModSource::Macro && (route.tracks & (1u << t))) {
          cell_dependent = true;
        }
      }
    }
  }
  if (!cell_dependent) {
    for (uint32_t mask = poly_track_mask_[t]; mask; mask &= mask - 1) {
      const auto& v = poly_voices_[unsigned(__builtin_ctz(mask))].voice;
      if (v.kit_pad >= 16 || v.source_pattern != r.pattern || v.sound_locked) {
        cell_dependent = true;
        break;
      }
    }
  }
  if (control && cell_dependent) {
    apply();
    return true;
  }
  mix(cc_generation_);
  mix(r.pattern);
  mix(cell_dependent);
  if (cell_dependent) {
    mix(r.automation_cell);
  }
  mix(r.automation_live ? 1 : 0);
  mix(control_all_ ? 1 : 0);
  mix(control_all_id_);
  mixf(control_all_delta_);
  mix(project_->morph_enabled ? 1 : 0);
  mixf(project_->morph_position);
  mix(state.pitch_bend);
  mix(state.pressure);
  mix(native);
  mix(waiting);
  mix(plaits);
  if (!cell_dependent) {
    // A control refresh retains the current locks. Silent cells clear
    // them. Disabled values never contribute to the resulting targets.
    const ParameterLock* locks = control ? r.active_locks : step ? step->locks : nullptr;
    for (unsigned i = 0; locks && i < kLocks; ++i) {
      const auto& lock = locks[i];
      if (!lock.enabled || (state.instrument == Instrument::DrumKit && bus_or_master_parameter(lock.id)))
        continue;
      mix(i);
      mix(lock.id);
      mixf(lock.value);
    }
  } else if (step) {
    for (unsigned i = 0; i < kLocks; ++i) {
      const auto& l = step->locks[i];
      mix(l.id);
      mix(l.enabled ? 1 : 0);
      mixf(l.value);
    }
  } else {
    mix(0x9e3779b97f4a7c15ULL);
  }
  if (!control && r.step_fp_valid && h == r.step_fp) {
    // Bus-only lock changes must still reach refresh_effects on this
    // sample, including the release on a silent or untriggered step.
    if (!cell_dependent && state.instrument == Instrument::DrumKit) {
      if (step)
        __builtin_memcpy(r.active_locks, step->locks, sizeof r.active_locks);
      else
        for (auto& lock : r.active_locks) lock.enabled = false;
    }
    return false;
  }
  apply();
  r.step_fp = h;
  r.step_fp_valid = true;
  return true;
}
} // namespace groove
