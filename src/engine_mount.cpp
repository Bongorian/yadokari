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
void Engine::command_apply_snapshot() {
  chimera_last_stopped_ = 255;
  twin_prepare_track_ = 255;
  twin_pending_ = 0;
  for (unsigned t = 0; t < 16; ++t) {
    twin_fade_[t] = 0;
    twin_last_l_[t] = twin_last_r_[t] = 0;
  }
  lfo_transport_beat_ = lfo_transport_fraction_ = 0;
  for (auto& r : runtime_) {
    r.tempo_lfo.initialized = false;
  }
  kit_midi_release();
  for (unsigned i = 0; i < 16; ++i) {
    release_local_midi(i);
  }
  multitimbral_ = false;
  seek_armed_ = false;
  repeat_mode_ = 0;
  repeat_latch_ = false;
  repeat_next_gate_ = 0;
  for (auto& pad : repeat_pads_) {
    pad = RepeatPad{};
  }
  for (auto& pad : repeat_midi_) {
    pad = RepeatPad{};
  }
  counting_ = false;
  click_remaining_ = 0;
  {
    unsigned state = __atomic_load_n(&live_record_state_, __ATOMIC_ACQUIRE);
    if (state == 2 || state == 4 || state == 5) {
      __atomic_store_n(&live_record_state_, 3, __ATOMIC_RELEASE);
    }
  }
  preview_.stop();
  __atomic_store_n(&preview_state_, preview_ticket_ << 1, __ATOMIC_RELEASE);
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
  gesture_overlay_.clear();
  gesture_recording_ = gesture_playing_ = false;
  note_record_armed_ = false;
  finish_recorded_all(false);
  if (__atomic_load_n(&snapshot_pending_, __ATOMIC_ACQUIRE)) {
    RenderResetScope audit_scope(render_audit_, RenderAudit::SnapshotReset);
    speaker_ = nullptr;
    speech_duck_ = 1;
    speaker_track_ = kTracks;
    for (auto& pose : talk_pose_) {
      pose = {};
    }
    chimera_speech_.apply_project();
    preview_.stop();
    compressor_.reset();
    if (staging_->routing.capture_bus != project_->routing.capture_bus) {
      captures_[capture_active_].reset();
    }
    if (playing_) {
      clock_event(ClockEventType::Stop);
    }
    playing_ = false;
    restart_pending_ = false;
    first_ = false;
    stopped_at_ = sample_count_;
    clock_phase_ = bar_phase_ = song_phase_ = 0;
    song_position_ = 0;
    fill_ = stutter_ = false;
    stutter_wet_ = 0;
    generation_ = snapshot_generation_;
    clear_retro();
    scene_take_.reset();
    song_snapshot_ = false;
    arrangement_tick_ = arrangement_tick_phase_ = 0;
    arrangement_dirty_ = false;
    arrangement_restarts_ = 0;
    __atomic_store_n(&project_event_loss_, 0, __ATOMIC_RELEASE);
    expression_resend_mask_ = 0;
    auto* previous = project_;
    project_ = staging_;
    output_gains_.set(project_->routing,0);
    staging_ = previous;
    track_views_.bind(*project_);
    reset_clip_follow_seeds();
    external_clock_ = project_->midi_clock_slave;
    external_clock_estimator_.reset();
    external_tempo_pending_ = false;
    bpm_ = project_->tempo;
    tempo_q16_ = uint32_t(bpm_) << 16;
    slave_last_applied_q16_ = tempo_q16_;
    slave_integrator_q32_ = 0;
    slave_base_valid_ = false;
    slave_have_tick_ = false;
    slave_anchored_ = false;
    slave_locked_ = false;
    random_ = project_->random_seed;
    meta_random_ = random_;
    if (plaits_) {
      for (unsigned t = 0; t < 16; ++t) {
        plaits_[t].seed(random_ ^ (0x9e3779b9u * t));
      }
    }
    if (poly_plaits_) {
      plaits_reset_seed_ = random_;
      plaits_reset_pending_ = uint16_t((1u << kSharedVoiceCapacity) - 1);
    }
    control_all_ = false;
    control_all_delta_ = 0;
    // The generation switch discards partial frames. Discard their
    // unpublished peaks and waveform history at the same boundary.
    scene_blend_.destination.mask = 0;
    scene_blend_.slot = kScenes;
    scene_blend_.duration = 0;
    gesture_overlay_.scene = nullptr;
    scene_bars_ = 0;
    stereo_energy_ = {};
    for (float& peak : visual_peak_) {
      peak = 0;
    }
    for (float& peak : input_peaks_) {
      peak = 0;
    }
    visual_master_peak_ = visual_input_peak_ = visual_cue_peak_ = visual_delay_input_ = 0;
    visual_limit_main_ = visual_limit_cue_ = 0;
    visual_invalid_audio_ = false;
    __builtin_memset(visual_wave_, 0, sizeof visual_wave_);
    __builtin_memset(visual_master_wave_, 0, sizeof visual_master_wave_);
    // A new project must not inherit signal or carrier selections from
    // the previous one. Bypass fades belong to edits within one project.
    {
      RenderResetScope audit_scope(render_audit_, RenderAudit::DelayReset);
      delay_.reset();
    }
    {
      RenderResetScope audit_scope(render_audit_, RenderAudit::ReverbReset);
      reverb_.reset();
    }
    delay_env_ = reverb_env_ = 0;
    delay_sleep_ = reverb_sleep_ = true;
    // Start smoothing from the same values as a cold Engine.
    // Even identical targets must ramp again from the cold state.
    group_morph_.plain = group_morph_.valid = false;
    constexpr GroupBus defaults{};
    for (unsigned g = 0; g < 8; ++g) {
      group_gain_[g] = defaults.gain;
      for (auto& ramp : group_insert_smoothing_[g]) {
        ramp.wake();
      }
      auto& group = group_fx_current_[g];
      for (unsigned i = 0; i < 8; ++i) {
        group[i] = defaults.insert_fx[i];
      }
      group[8] = group[9] = group[10] = 0;
    }
    reset_audio_lanes();
    pending_scene_ = -1;
    pending_stop_ = 0;
    if (staged_assets_) {
      for (unsigned i = 0; i < kSampleAssets; ++i) {
        bind_sample(i, staged_samples_[i]);
      }
    }
    voice_notice_={};native_budget_.clear();
    for (auto& retry : native_retry_sample_) {
      retry = 0;
    }
    __atomic_store_n(&native_refused_, 0u, __ATOMIC_RELEASE);
    __atomic_store_n(&native_active_, 0u, __ATOMIC_RELEASE);
    suspended_textures_ = 0;
    external_fx_suspended_ = false;
    for (auto& bank : texture_buses_) {
      for (auto& bus : bank) {
        bus = {};
      }
    }
    texture_read_bank_ = 0;
    // Balance native 48-frame calls across consecutive 24-frame callbacks.
    // Rank active processors rather than using track parity (sparse kits).
    unsigned active_inserts = 0;
    unsigned texture_rank = 0;
    const bool spread = __builtin_popcount(staged_texture_mask_) >= 4;
    for (unsigned t = 0; t < 16; ++t) {
      auto& strip = runtime_[t];
      declick_[t] = {};
      strip.scene_glide.remaining = 0;
      strip.filter_l = strip.filter_r = 0;
      {
        RenderResetScope audit_scope(render_audit_, RenderAudit::TrackReset);
        for (auto& slot : track_inserts_[t]) {
          slot.reset();
        }
      }
      layer_failure_[t] = 0;
      track_compressors_[t].reset();
      runtime_[t].compressor_active = false;
      creative_[t].reset();
      if (textures_) {
        const uint32_t seed = project_->random_seed ^ (t * 0x9e3779b9u);
        if (staged_texture_mask_ & (1u << t)) {
          textures_[t].accept_layout(seed, spread ? texture_rank++ : 0);
        } else {
          textures_[t].reset(seed);
        }
      }
      if (resonators_) {
        resonators_[t].reset(project_->random_seed ^ (t * 0x9e3779b9u));
      }
      follower_[t] = follower_next_[t] = follower_amount_[t] = 0;
      note_off(t);
      clear_poly(t);
      runtime_[t].pressure_from_pad = false;
      voices_[t].sampler.stop();
      voices_[t].env = 0;
      voices_[t].instrument = unsigned(Instrument::Empty);
      voices_[t].sound_locked = false;
      pending_pattern_[t] = -1;
      // A program change can reset the receiving synth even on the same
      // channel. Prime all controller families again for the new snapshot.
      // A channel reused without expression must receive the neutral
      // values once if this strip previously drove bend or pressure.
      const auto& destination = track(t);
      if (destination.instrument != Instrument::ExternalMidi ||
          destination.midi_channel != strip.expression_channel) {
        strip.expression_held_bend = strip.expression_held_pressure = false;
      }
      strip.cc_primed = false;
      strip.cc_channel = strip.program_channel = strip.nrpn_channel = strip.expression_channel = 255;
      for (auto& held : strip.cc_held) {
        held = false;
      }
      strip.pattern = (audio_lane_mask_ & (1u << t)) ? 0 : project_->clips[t].pattern;
      runtime_[t].playing = project_->clips[t].playing;
      const auto& sound = track_views_.at(strip.pattern, t);
      if (sound.frozen_asset >= kSampleAssets) {
        for (unsigned slot = 0; slot < 2; ++slot) {
          if (!(project_->tracks[t].insert_disabled & (1u << slot)) && sound.insert_fx[slot * 4] > 0)
            ++active_inserts;
        }
      }
      reset_track(t, true);
      // A repeated mount can leave both targets byte-identical and both
      // ramps asleep. Restart them whenever we restore cold-start values.
      for (auto& ramp : strip.insert_smoothing) ramp.wake();
      for (unsigned i = 0; i < 8; ++i) {
        strip.insert_current[i] = defaults.insert_fx[i];
      }
    }
    if (audio_render_slot_) {
      audio_render_slot_->project_inserts(active_inserts);
      audio_render_slot_->snapshot_reserve(false);
    }
    __atomic_store_n(&snapshot_pending_, 0, __ATOMIC_RELEASE);
  }
}

void Engine::command_apply_pattern(const CommandState& c) {
  if (c.value < 16 && __atomic_load_n(&pattern_pending_, __ATOMIC_ACQUIRE) == 1) {
    if (pattern_staging_->groove_only) {
      install_pattern(*project_, c.value, *pattern_staging_, c.parameter ? c.parameter : 0xffff);
      for (unsigned t = 0; t < kTracks; ++t) {
        if (!c.parameter || (c.parameter & (1u << t))) {
          clear_kit_early(t);
          update_timing(t);
        }
      }
      __atomic_store_n(&pattern_pending_, 0, __ATOMIC_RELEASE);
      return;
    }
    if (pattern_assets_) {
      for (unsigned i = 0; i < kSampleAssets; ++i) {
        bind_sample(i, pattern_samples_[i]);
        project_->assets[i].metadata = pattern_sample_metadata_[i];
      }
    }
    if (c.frames && c.frames <= kSampleAssets) {
      unsigned slot = c.frames - 1;
      bind_sample(slot, c.sample);
      project_->assets[slot].metadata = c.metadata;
    }
    for (unsigned t = 0; t < 16; ++t) {
      if ((!c.parameter || (c.parameter & (1u << t))) && pattern_staging_->include_settings) {
        const auto& old = track(t);
        const auto& next = pattern_staging_->tracks[t];
        if (!pattern_staging_->install.annotations &&
            (old.instrument != next.instrument || old.sample_slot != next.sample_slot ||
             old.sample_loop != next.sample_loop || old.sample_reverse != next.sample_reverse ||
             old.sample_slice != next.sample_slice || old.sample_slices != next.sample_slices ||
             !same_sample_edit(old.sample_edit, next.sample_edit))) {
          retire_sampler_source(t);
        }
      }
    }
    for (unsigned i = 0; i < pattern_staging_->install.clones.count; ++i) {
      const auto& clone = pattern_staging_->install.clones.rows[i];
      bind_sample(clone.to, samples_[clone.from]);
    }
    install_pattern(*project_, c.value, *pattern_staging_, c.parameter ? c.parameter : 0xffff);
    if (pattern_staging_->install.lane_change) {
      for (unsigned t = 0; t < 16; ++t) {
        if (!c.parameter || (c.parameter & (1u << t))) {
          uint16_t bit = uint16_t(1u << t);
          if (project_->audio[t].kind == TrackKind::Instrument) {
            audio_lane_mask_ &= uint16_t(~bit);
          } else {
            audio_lane_mask_ |= bit;
          }
          note_off(t);
          clear_poly(t);
          voices_[t].sampler.stop();
          voices_[t].env = 0;
          audio_clip_[t] = -1;
          runtime_[t].pattern =
              project_->audio[t].kind == TrackKind::Instrument ? project_->clips[t].pattern : 0;
          audio_pending_ |= bit;
        }
      }
    }
    for (unsigned t = 0; t < 16; ++t) {
      if (!c.parameter || (c.parameter & (1u << t))) {
        pattern_revisions_->audio[c.value][t] = c.pattern_revision;
        if (c.step != 1) {
          layer_failure_[t] = 0;
        }
        if (runtime_[t].pattern == c.value) {
          if (c.step == 1) {
            clear_kit_early(t);
            runtime_[t].position %= track(t).length;
            update_timing(t);
          } else {
            note_off(t);
            reset_track(t, false);
          }
        } else if (pattern_staging_->include_settings) {
          refresh_parameters(t);
        }
      }
    }
    __atomic_store_n(&pattern_pending_, 0, __ATOMIC_RELEASE);
  }
}

void Engine::command_set_audio_lane(const CommandState& c) {
  {
    if (!valid_audio_lane(c.audio_lane)) {
      return;
    }
    unsigned count = 0;
    for (unsigned t = 0; t < 16; ++t) {
      if (t != c.track && project_->audio[t].kind != TrackKind::Instrument) {
        ++count;
      }
    }
    if (c.audio_lane.kind != TrackKind::Instrument && count >= kAudioLanes) {
      return;
    }
    const auto old = project_->audio[c.track];
    bool restart = old.kind != c.audio_lane.kind || old.enabled != c.audio_lane.enabled;
    for (unsigned n = 0; n < kAudioClips; ++n) {
      const auto& a = old.clips[n];
      const auto& b = c.audio_lane.clips[n];
      restart |= a.asset != b.asset || a.tick != b.tick || a.first != b.first || a.frames != b.frames;
    }
    if ((restart || c.value < kSampleAssets) && old.enabled && c.audio_lane.enabled &&
        old.kind == TrackKind::Audio && c.audio_lane.kind == TrackKind::Audio &&
        audio_last_tick_ != 0xffffffffu) {
      // An edit to a future placement must not seek the sounding WAV with the
      // current BPM: the original audio cursor has already crossed tempo changes.
      int before = audio_clip_at(old, audio_last_tick_),
          after = audio_clip_at(c.audio_lane, audio_last_tick_);
      if (before < 0 && after < 0) {
        restart = false;
      }
      if (before >= 0 && after >= 0) {
        const auto& a = old.clips[before];
        const auto& b = c.audio_lane.clips[after];
        restart = a.asset != b.asset || a.tick != b.tick || a.first != b.first || a.frames != b.frames ||
                  c.value == a.asset;
        if (!restart && audio_clip_[c.track] == before) {
          audio_clip_[c.track] = int8_t(after);
        }
      }
    }
    if (c.value < kSampleAssets) {
      bind_sample(c.value, c.sample);
      project_->assets[c.value].metadata = c.metadata;
    }
    project_->audio[c.track] = c.audio_lane;
    uint16_t bit = uint16_t(1u << c.track);
    if (c.audio_lane.kind == TrackKind::Instrument) {
      audio_lane_mask_ &= uint16_t(~bit);
    } else {
      audio_lane_mask_ |= bit;
    }
    if (old.kind != c.audio_lane.kind) {
      runtime_[c.track].pattern =
          c.audio_lane.kind == TrackKind::Instrument ? project_->clips[c.track].pattern : 0;
      reset_track(c.track, true);
    }
    if (restart) {
      if (!(playing_ && old.kind == TrackKind::Looper && c.audio_lane.kind == TrackKind::Looper)) {
        note_off(c.track);
        clear_poly(c.track);
        voices_[c.track].sampler.stop();
        voices_[c.track].env = 0;
        audio_clip_[c.track] = -1;
      }
      audio_pending_ |= bit;
    }
    refresh_parameters(c.track);
  }
}

void Engine::command_apply_block_edit(const CommandState& c) {
  if (__atomic_load_n(&pattern_pending_, __ATOMIC_ACQUIRE) == 2) {
    pending_block_->apply(*project_, c.step != 0);
    pending_block_->changed_ranges([&](unsigned pattern, uint16_t mask) {
      for (unsigned t = 0; t < kTracks; ++t) {
        if (mask & (1u << t)) {
          pattern_revisions_->audio[pattern][t] = c.pattern_revision;
          if (runtime_[t].pattern == pattern) {
            clear_kit_early(t);
            runtime_[t].position %= track(t).length;
            update_timing(t);
          }
        }
      }
    });
    __atomic_store_n(&pattern_pending_, 0, __ATOMIC_RELEASE);
  }
}

} // namespace groove
