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
void Engine::command_start(const CommandState& c) {
  if (c.value == 1 && playing_) {
    restart_pending_ = true;
    return;
  }
  restart_pending_ = false;
  reset_audio_lanes();
  suspended_textures_ = 0;
  external_fx_suspended_ = false;
  arrangement_tick_ = arrangement_tick_phase_ = 0;
  arrangement_dirty_ = false;
  arrangement_restarts_ = 0;
  song_snapshot_ = false;
  seek_armed_ = false;
  if (counting_) {
    counting_ = false;
    event(EngineEventType::CountInState, 0, 0);
  }
  metro_ticks_ = 0;
  song_position_ = 0;
  song_phase_ = 0;
  lfo_transport_beat_ = lfo_transport_fraction_ = 0;
  for (auto& r : runtime_) {
    r.tempo_lfo.initialized = false;
  }
  clock_event(ClockEventType::Start, c.step != 1);
  clock_phase_ = bar_phase_ = 0;
  for (unsigned t = 0; t < 16; ++t) {
    if (!(project_->song.enabled && project_->song.length) &&
        !(project_->chain.enabled && project_->chain.length) && runtime_[t].playing &&
        !(audio_lane_mask_ & (1u << t))) {
      unsigned slot = track(t).sound_override;
      if (slot != kNoPreset && !mount_override(t, slot)) {
        runtime_[t].playing = false;
        project_->clips[t].playing = false;
        event(EngineEventType::ClipLaunched, uint8_t(t), runtime_[t].pattern, 0);
        event(EngineEventType::ClipLaunchRejected, uint8_t(t), runtime_[t].pattern);
      }
    }
    reset_track(t, true);
  }
  playing_ = true;
  first_ = true;
  chain_armed_ = true;
  chain_bars_ = chain_position_ = 0;
  song_armed_ = true;
  song_finished_ = false;
  song_section_ = song_bars_ = 0;
  song_transpose_ = 0;
  song_mute_mask_ = 0;
  random_ = project_->random_seed;
  meta_random_ = random_;
  reset_clip_follow_seeds();
  event(EngineEventType::Transport, 0, 1, 0, song_position_);
  if (external_clock_) {
    slave_anchor(true);
    slave_anchor_q32_ += int64_t(1) << 32;
    slave_base_valid_ = false;
    slave_have_tick_ = false;
  }
}

void Engine::command_stop(const CommandState& c) {
  if (scene_blend_.destination.mask) {
    blend_scene(kScenes, 0, 0, 0);
  }
  for (auto& r : runtime_) {
    r.scene_glide.remaining = 0;
  }
  finish_retro();
  twin_prepare_track_ = 255;
  if ((freeze_audio_active_ || freeze_capture_state() == 5) && twin_capture_request_) {
    __atomic_store_n(&freeze_cancel_, 1u, __ATOMIC_RELEASE);
  }
  for (unsigned t = 0; t < 16; ++t) {
    if (twin_pending_ & (1u << t)) {
      apply_twin_switch(t);
    }
  }
  twin_pending_ = 0;
  for (unsigned t = 0; t < 16; ++t) {
    twin_fade_[t] = 0;
    twin_last_l_[t] = twin_last_r_[t] = 0;
  }
  kit_midi_release();
  restart_pending_ = false;
  for (unsigned i = 0; i < 16; ++i) {
    release_local_midi(i);
  }
  song_snapshot_ = false;
  restart_pending_ = false;
  seek_armed_ = false;
  song_transpose_ = 0;
  song_mute_mask_ = 0;
  song_finished_ = false;
  counting_ = false;
  click_remaining_ = 0;
  event(EngineEventType::CountInState, 0, 0);
  finish_recorded_all(true);
  {
    unsigned state = __atomic_load_n(&live_record_state_, __ATOMIC_ACQUIRE);
    if (state == 4 || state == 5 || (state == 2 && (live_record_bounded_ || live_record_bars_))) {
      __atomic_store_n(&live_record_state_, 3, __ATOMIC_RELEASE);
    }
  }
  gesture_overlay_.clear();
  gesture_recording_ = gesture_playing_ = false;
  event(EngineEventType::GestureState, 0, 0);
  pending_scene_ = -1;
  pending_stop_ = 0;
  for (auto& pending : pending_pattern_) {
    pending = -1;
  }
  clock_event(ClockEventType::Stop, c.step != 1);
  if (playing_) {
    stopped_at_ = sample_count_;
  }
  playing_ = false;
  first_ = false;
  repeat_mode_ = 0;
  repeat_latch_ = false;
  repeat_next_gate_ = 0;
  stutter_ = false;
  stutter_wet_ = 0;
  {
    RenderResetScope audit_scope(render_audit_, RenderAudit::PerformanceReset);
    performance_history_.reset();
    performance_fx_.reset();
    performance_throws_.reset();
  }
  {
    RenderResetScope audit_scope(render_audit_, RenderAudit::GroupReset);
    for (auto& group : group_inserts_) {
      for (auto& group_insert : group) {
        group_insert.reset();
      }
    }
  }
  performance_fx_applied_ = performance_fx_manual_mode_ = performance_fx_auto_mode_ = PerformanceFx::Off;
  performance_fx_quantize_pending_ = 0;
  beat_repeat_.reset();
  {
    RenderResetScope audit_scope(render_audit_, RenderAudit::DelayReset);
    delay_.reset();
  }
  {
    RenderResetScope audit_scope(render_audit_, RenderAudit::ReverbReset);
    reverb_.reset();
  }
  preview_.stop();
  __atomic_store_n(&preview_state_, preview_ticket_ << 1, __ATOMIC_RELEASE);
  for (auto& pad : repeat_pads_) {
    pad = RepeatPad{};
  }
  for (auto& pad : repeat_midi_) {
    pad = RepeatPad{};
  }
  for (unsigned t = 0; t < 16; ++t) {
    note_off(t);
    clear_poly(t);
    voices_[t].sampler.stop();
    voices_[t].env = 0;
    voices_[t].instrument = unsigned(Instrument::Empty);
    declick_[t] = {};
    runtime_[t].filter_l = runtime_[t].filter_r = 0;
    {
      RenderResetScope audit_scope(render_audit_, RenderAudit::TrackReset);
      for (auto& slot : runtime_[t].insert) {
        slot.reset();
      }
    }
    runtime_[t].retriggers = 0;
    for (auto& repeat : kit_repeat_[t]) {
      repeat.remaining = 0;
    }
    kit_repeat_pads_[t] = 0;
    runtime_[t].strip_pitch = 0;
    runtime_[t].strip_mod = runtime_[t].strip_mod_current = 0;
    runtime_[t].strip_pitch_active = runtime_[t].strip_mod_active = false;
    runtime_[t].cc_dirty = true;
    runtime_[t].automation_live = false;
    for (auto& lock : runtime_[t].active_locks) {
      lock.enabled = false;
    }
    refresh_parameters(t);
  }
  kit_repeat_tracks_ = 0;
  for (unsigned t = 0; t < 16; ++t) {
    clear_kit_early(t);
    cancel_step_anticipation(t);
  }
  event(EngineEventType::Transport, 0, 0, 1, song_position_);
}

void Engine::command_panic() {
  if (scene_blend_.destination.mask) {
    blend_scene(kScenes, 0, 0, 0);
  }
  for (auto& r : runtime_) {
    r.scene_glide.remaining = 0;
  }
  twin_prepare_track_ = 255;
  if ((freeze_audio_active_ || freeze_capture_state() == 5) && twin_capture_request_) {
    freeze_capture_abort();
  }
  kit_midi_release();
  voice_notice_={};native_budget_.clear();
  for (auto& retry : native_retry_sample_) {
    retry = 0;
  }
  __atomic_store_n(&native_refused_, 0u, __ATOMIC_RELEASE);
  __atomic_store_n(&native_active_, 0u, __ATOMIC_RELEASE);
  for (unsigned i = 0; i < 16; ++i) {
    release_local_midi(i);
  }
  suspended_textures_ = 0xffff;
  external_fx_suspended_ = true;
  repeat_mode_ = 0;
  repeat_latch_ = false;
  repeat_next_gate_ = 0;
  for (auto& pad : repeat_pads_) {
    pad = RepeatPad{};
  }
  for (auto& pad : repeat_midi_) {
    pad = RepeatPad{};
  }
  note_record_armed_ = false;
  __atomic_add_fetch(&midi_epoch_, 1, __ATOMIC_RELEASE);
  command({CommandType::Stop, 0, 0, 0});
  event(EngineEventType::RecordStopped, 0, 0);
  gesture_recording_ = gesture_playing_ = false;
  pending_scene_ = -1;
  pending_stop_ = 0;
  for (unsigned t = 0; t < 16; ++t) {
    layer_failure_[t] = 0;
    pending_pattern_[t] = -1;
    if (textures_) {
      textures_[t].reset(project_->random_seed ^ (t * 0x9e3779b9u));
    }
    if (resonators_) {
      resonators_[t].reset(project_->random_seed ^ (t * 0x9e3779b9u));
    }
    clear_poly(t);
    voices_[t].sampler.stop();
    voices_[t].env = 0;
    voices_[t].instrument = unsigned(Instrument::Empty);
  }
  fill_ = false;
  stutter_ = false;
  stutter_wet_ = 0;
  control_all_ = false;
  control_all_delta_ = 0;
  for (unsigned t = 0; t < 16; ++t) {
    refresh_parameters(t);
  }
  panic_channels_ = 0xffff;
}

void Engine::command_continue(const CommandState& c) {
  audio_pending_ = audio_lane_mask_;
  audio_last_tick_ = 0xffffffffu;
  if (!seek_armed_ && (c.step == 2 || (project_->song.enabled && song_has_snapshots(project_->song)))) {
    event(EngineEventType::Transport, 0, 0);
    return;
  }
  suspended_textures_ = 0;
  external_fx_suspended_ = false;
  seek_armed_ = false;
  counting_ = false;
  event(EngineEventType::CountInState, 0, 0);
  if (!external_clock_ && c.step != 1) {
    midi(0xfb, 0, 0, 1);
  }
  if (!playing_) {
    for (unsigned t = 0; t < 16; ++t) {
      runtime_[t].grid += int64_t(sample_count_ - stopped_at_);
      runtime_[t].due = step_due(t);
    }
  }
  playing_ = true;
  event(EngineEventType::Transport, 0, 2, 0, song_position_);
}

void Engine::command_reset_live() {
  gesture_overlay_.clear();
  if (gesture_recording_ || gesture_playing_) {
    event(EngineEventType::GestureState, 0, 0);
  }
  gesture_recording_ = gesture_playing_ = false;
  project_->morph_enabled = false;
  for (auto& macro : project_->macros) {
    macro.active = false;
  }
  control_all_ = stutter_ = fill_ = false;
  performance_fx_.set(PerformanceFx::Off, 0);
  performance_fx_applied_ = performance_fx_manual_mode_ = performance_fx_auto_mode_ = PerformanceFx::Off;
  performance_fx_quantize_pending_ = 0;
  control_all_delta_ = 0;
  control_refresh_mask_ = 0xffff;
}

} // namespace groove
