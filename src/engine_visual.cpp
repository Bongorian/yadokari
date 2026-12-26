#include "drum_gm.h"
#include "engine.h"
#include "audio_render_slot.h"
#include "alloc_policy.h"
#include "pcm_output.h"
#include "note_transform.h"
#include "instrument_math.h"
#include <math.h>
namespace groove {
// A captured ring starts at the same cursor as the live buffer. Copy the
// two contiguous spans instead of wrapping each sample separately.
template <unsigned N> static void copy_visual_ring(float (&out)[N], const float (&ring)[N], unsigned cursor) {
  const unsigned start = cursor % N;
  __builtin_memcpy(out, ring + start, (N - start) * sizeof(float));
  if (start) {
    __builtin_memcpy(out + N - start, ring, start * sizeof(float));
  }
}

static void copy_tap_chunk(VisualPcmFrame& taps, const float (&rings)[3][512], unsigned t) {
  for (unsigned tap = 0; tap < 3; ++tap) {
    const unsigned start = unsigned(taps.sample + t * 32) & 511;
    const unsigned first = start <= 480 ? 32 : 512 - start;
    auto* dest = taps.pcm[tap] + t * 32;
    __builtin_memcpy(dest, rings[tap] + start, first * sizeof(float));
    if (first < 32) __builtin_memcpy(dest + first, rings[tap], (32 - first) * sizeof(float));
  }
}

// A row displays the seven sampler values and the origins of strip
// controls 1..8. Unrelated macro destinations (e.g. group effects) do
// not require walking every resolver layer for each of these 15 fields.
static bool visual_morph_only(const ProjectState& project,const ConstTrackView& state,
                              unsigned t,const ParameterLock* locks,bool automation,
                              const GestureOverlay& gesture,bool control_all){
  if(control_all || gesture.count || (gesture.scene && gesture.scene->includes(t)) ||
     state.mod_routes.count)return false;
  auto displayed=[](ParameterTarget id){
    return (id>=1 && id<=8) || (engine_target(id) && target_engine(id)==Instrument::Sampler);
  };
  for(unsigned i=0;i<kLocks;++i)if(locks[i].enabled && displayed(locks[i].id))return false;
  if(automation)for(const auto& lane:state.automation)
    if(lane.enabled && displayed(lane.parameter))return false;
  for(unsigned m=0;m<8;++m)if(project.macros[m].active || gesture.macro_active[m])
    for(const auto& route:project.macros[m].routes)
      if(route.enabled && (route.tracks&(1u<<t)) && displayed(route.parameter))return false;
  return true;
}

void Engine::publish_visual_sample(uint64_t clock_period) {
  auto audit_visual_clock = render_audit_.clock();
  unsigned audit_visual_at = audit_visual_clock ? audit_visual_clock() : 0;
  auto visual_clock = dsp_profile_.control_clock();
  unsigned visual_started = visual_clock ? visual_clock() : 0;
  auto finish = [&] {
    if (visual_clock) dsp_profile_.visual_work(visual_clock() - visual_started);
    if (audit_visual_clock) render_audit_.visual(audit_visual_clock() - audit_visual_at);
  };
  // Spread visual preparation across samples so a 125 us USB audio callback
  // never has to build all 16 tracks in one burst. A project replacement
  // invalidates any in-progress snapshot before it can reach the UI.
  if (visual_build_ && visual_build_->generation != generation_) {
    visual_build_ = nullptr;
  }
  // Build directly in the unpublished producer slot. Cancelling a
  // partial frame leaves the write cursor untouched for the next build.
  if (!visual_build_ && sample_count_ >= visual_next_) {
    visual_build_ = visual_frames_.push_begin();
    if (!visual_build_) {
      visual_next_ = sample_count_ + rate_ / 1000;
    } else {
      visual_next_ = sample_count_ + rate_ / 20;
      auto& frame = *visual_build_;
      // Pin each target to one row even if the UI changes focus mid-build.
      for (unsigned n = 0; n < 8; ++n) {
        frame.controls_target[n] = __atomic_load_n(&visual_control_request_[n], __ATOMIC_RELAXED);
      }
      frame.blend_scene = uint8_t(scene_blend_.slot);
      frame.blend_amount = scene_blend_.position;
      frame.blend_running = scene_blend_.duration != 0;
      frame.stereo = stereo_energy_;
      stereo_energy_ = {};
      frame.chimera = {};
      frame.talk_follow = 0;
      frame.preview_ticket = preview_ticket_;
      frame.preview_position = preview_.normalized_position();
      frame.preview_active = preview_.active();
      frame.delay_input = visual_delay_input_;
      visual_delay_input_ = 0;
      frame.sample = sample_count_;
      frame.native_active=uint16_t(native_active_mask());
      frame.native_refused=uint16_t(native_refused_mask());
      frame.voice_notice = sample_count_-voice_notice_at_<rate_+rate_/2 ? voice_notice_ : VoiceNotice{};
      frame.taps.sample = sample_count_;
      frame.taps.generation = generation_;
      frame.taps.track = visual_tap_track_;
      frame.taps.source = visual_tap_source_;
      frame.taps.rate = rate_;
      frame.limiter_main = visual_limit_main_;
      frame.limiter_cue = visual_limit_cue_;
      frame.invalid_audio = visual_invalid_audio_;
      frame.generation = generation_;
      frame.rate = rate_;
      for (unsigned e = 0; e < 13; ++e) {
        frame.effects[e] = effects_current_[e];
        frame.effects_origin[e] = effects_origin_[e];
      }
      frame.compressor_reduction = compressor_.reduction();
      frame.compressor_input = compressor_.detector();
      frame.performance_fx_phase = performance_fx_.visual_phase();
      frame.performance_fx_actual_mode = uint8_t(performance_fx_.visual_mode());
      frame.gesture_phase = float(gesture_phase_) / (uint64_t(rate_) * 60 * project_->gesture.ticks);
      frame.gesture_morph = gesture_overlay_.morph_active;
      frame.morph_position =
          gesture_overlay_.morph_active ? gesture_overlay_.morph : project_->morph_position;
      for (unsigned m = 0; m < 8; ++m) {
        frame.macro_active[m] = gesture_overlay_.macro_active[m];
        frame.macro_value[m] =
            gesture_overlay_.macro_active[m] ? gesture_overlay_.macros[m] : project_->macros[m].value;
      }
      frame.playing = playing_;
      frame.performance_fx_pending = performance_fx_quantize_pending_ != 0;
      frame.performance_fx_next = performance_fx_quantize_pending_ ? uint8_t(performance_fx_pending_mode_) : 0;
      frame.performance_fx_grid = performance_fx_quantize_pending_;
      frame.performance_fx_progress = 0;
      // Use the same clocks as beat_boundary and boundary in render_ports.
      if (performance_fx_quantize_pending_ == 1)
        frame.performance_fx_progress = (float(song_position_ & 3) + float(song_phase_) / float(clock_period)) * .25f;
      else if (performance_fx_quantize_pending_ == 2)
        frame.performance_fx_progress = float(bar_phase_) / float(clock_period * 16);
      frame.performance_fx_mode = uint8_t(performance_fx_applied_);
      frame.performance_fx_amount = performance_fx_manual_mode_ == PerformanceFx::Off
                                        ? performance_fx_auto_amount_
                                        : performance_fx_manual_amount_;
      frame.song_position = song_position_;
      frame.input_peak = visual_input_peak_;
      for (unsigned n = 0; n < 2; ++n) {
        frame.input_lr[n] = input_peaks_[n];
        input_peaks_[n] = 0;
      }
      copy_visual_ring(frame.tuner_samples, tuner_ring_, tuner_write_);
      frame.cue_peak = visual_cue_peak_;
      visual_input_peak_ = visual_cue_peak_ = 0;
      frame.master_peak = visual_master_peak_;
      visual_master_peak_ = 0;
      copy_visual_ring(frame.master_wave, visual_master_wave_, unsigned(sample_count_));
      copy_visual_ring(frame.record_wave, record_wave_, record_write_);
      frame.record_write = record_write_;
      frame.record_columns = record_columns_total_;
      {
        unsigned rs = __atomic_load_n(&live_record_state_, __ATOMIC_RELAXED);
        frame.record_active = rs == 2 || rs == 5;
        frame.song_section = song_section_;
        frame.song_bar = song_bars_;
        frame.song_bars = song_section_bars_;
        frame.song_tick = song_elapsed_ticks_;
        frame.song_ticks = song_duration_ticks_;
        frame.song_snapshot = song_snapshot_;
        frame.song_muted = song_mute_mask_;
        frame.song_solo = snapshot_solo_;
        frame.song_active = playing_ && !scene_take_.active() && project_->song.enabled &&
                            project_->song.length && !song_finished_;
      }
      frame.beat = float(bar_phase_ % (clock_period * 4)) / float(clock_period * 4);
      frame.bar_phase = float(bar_phase_ % (clock_period * 16)) / float(clock_period * 16);
      visual_build_track_ = 0;
      present_chimera(frame);
    }
  }
  if (visual_build_) {
    auto& frame = *visual_build_;
    const bool pi4 = hardware::active_profile.board == hardware::Board::Pi4B;
    const bool stagger = pi4 && frame.playing;
    // The first 32 samples expire as soon as the ring advances. Copy
    // chunk zero with the header and stay one chunk ahead of the rows.
    // Use the transport state at frame start even if STOP arrives mid-frame.
    constexpr unsigned quantum = AudioRenderSlot::block;
    static_assert(quantum <= 32, "tap reader must keep ahead of the writer");
    const bool header = sample_count_ == frame.sample;
    const unsigned chunk = visual_build_track_ + unsigned(stagger && !header);
    if (chunk < kTracks) copy_tap_chunk(frame.taps, visual_taps_, chunk);
    visual_row_due_ = sample_count_ + (stagger ? quantum : pi4 ? 16u : 1u);
    if (stagger && header) return finish();
    unsigned t = visual_build_track_++;
    frame.multitimbral = multitimbral_;
    frame.module_reason[t] = module_reason_[t];
    frame.module_slot[t] = module_slot_[t];
    // One read-only view for all sample, strip and encoder lookups.
    const ConstTrackView state(track(t));
    frame.attached_instrument[t] = uint8_t(state.instrument);
    frame.layer_failure[t] = layer_failure_[t];
    {
      auto& r = runtime_[t];
      for (unsigned i = 0; i < 7; ++i) frame.track_compressor[t][i] = r.compressor_current[i];
      frame.track_compressor_reduction[t] = track_compressors_[t].reduction();
      frame.track_compressor_input[t] = track_compressors_[t].detector();
      const bool plain = unmodulated_track(t);
      ModRuntime mod = plain ? ModRuntime{} : mod_runtime(t);
      const bool simple = plain || visual_morph_only(*project_, state, t, r.active_locks,
                                                     r.automation_live, gesture_overlay_, control_all_);
      const bool morph = project_->morph_enabled || gesture_overlay_.morph_active;
      Voice* display_voice = &voices_[t];
      if (live_poly_capable(state.instrument)) {
        uint64_t newest = 0;
        bool found = false;
        for (unsigned mask = poly_track_mask_[t]; mask; mask &= mask - 1) {
          auto& poly = poly_voices_[unsigned(__builtin_ctz(mask))];
          if (poly.owner == t &&
              ((poly.voice.instrument == unsigned(Instrument::Sampler) && poly.voice.sampler.active()) ||
               (poly.voice.instrument != unsigned(Instrument::Sampler) && poly.voice.env >= 0.00001f)) &&
              (!found || poly.age >= newest)) {
            display_voice = &poly.voice;
            newest = poly.age;
            found = true;
          }
        }
      }
      auto& v = *display_voice;
      for (unsigned i = 0; i < 7; ++i) {
        const auto target = engine_target(Instrument::Sampler, i);
        const float base =
            v.sound_locked ? v.locked_sample_parameters[i] : state.sample_edit.*sample_parameter_member(i);
        if (simple) {
          ParameterValue value{base, 0};
          if (morph) apply_target_morph(value, *project_, state, t, target, &gesture_overlay_);
          frame.sample_values[t][i] = clamp_target(target, value.value);
          continue;
        }
        frame.sample_values[t][i] = resolve_target_value(*project_, state, t, target, base, r.active_locks,
                                         unsigned(r.automation_cell), control_all_, control_all_id_,
                                         control_all_delta_, r.automation_live, &gesture_overlay_, r.pattern,
                                         nullptr, &mod)
                        .value;
      }
      for (unsigned i = 0; i < 8; ++i) {
        frame.track_insert[t][i] = track_inserts_[t][i / 4].idle() ? r.insert_target[i] : r.insert_current[i];
      }
      // Publish the same XY target as the track insert, including a
      // routed human voice. Leave the stored knobs and locks untouched.
      if (talk_pose_[t].until > sample_count_) {
        auto* fx = frame.track_insert[t];
        for (unsigned slot = 0; slot < 8; slot += 4) {
          if (!is_talk(unsigned(fx[slot]))) continue;
          frame.talk_follow |= uint16_t(1u << t);
          fx[slot + 1] = talk_pose_[t].xy[0];
          fx[slot + 2] = talk_pose_[t].xy[1];
        }
      }
      frame.reverb_send[t] = r.current[kReverbSmoother];
      for (unsigned n = 0; n < 6; ++n) {
        frame.node_activity[t][n] = t == visual_tap_track_ ? visual_nodes_[n] : 0;
        if (t == visual_tap_track_) {
          visual_nodes_[n] = 0;
        }
      }
      frame.peak[t] = visual_peak_[t];
      visual_peak_[t] = 0;
      frame.envelope[t] = v.env;
      publish_voice_visual(frame, t, v);
      v.wavetable.visual_controls(frame.wavetable_controls[t]);
      v.additive.spectrum(frame.harmonics[t]);
      frame.wavetable_position[t] = v.wavetable.position();
      frame.wavetable_phase[t] = v.wavetable.scan_phase();
      for (unsigned slot = 0; slot < 2; ++slot) {
        track_inserts_[t][slot].vocoder_levels(frame.vocoder_bands[t][slot]);
        frame.insert_activity[t][slot] = track_inserts_[t][slot].activity();
        if (t < 8) {
          group_inserts_[t][slot].vocoder_levels(frame.group_vocoder_bands[t][slot]);
          frame.group_insert_activity[t][slot] = group_inserts_[t][slot].activity();
        }
      }
      frame.pitch_bend[t] = r.expression_bend;
      frame.expression_pressure[t] = uint8_t(r.pressure_target * 127 + 0.5f);
      frame.expression_pattern[t] = r.pattern;
      frame.pressure_depth[t] = r.pressure_depth;
      frame.lfo_phase[t] = r.lfo_phase;
      frame.lfo_synced[t] = r.tempo_lfo.active;
      frame.lfo_division[t] = r.tempo_lfo.division;
      frame.sample_position[t] = v.sample_origin + v.sampler.normalized_position() * v.sample_extent;
      frame.sample_slot[t] = v.sample_slot;
      frame.sample_active[t] = v.sampler.active();
      for (unsigned lane = 0; lane < 6; ++lane) {
        frame.lanes[t][lane] = creative_[t].lanes[lane];
      }
      frame.creative_position[t] = creative_[t].position;
      frame.creative_second[t] = creative_[t].second_position;
      frame.gene_size[t] = creative_[t].grain;
      for (unsigned b = 0; b < 16; ++b) {
        frame.spectrum[t][b] = creative_[t].spectrum[b];
      }
      frame.texture_frozen[t] = textures_ && textures_[t].frozen();
      frame.note[t] = v.note;
      frame.instrument[t] = v.instrument;
      frame.pattern[t] = v.source_pattern;
      frame.model[t] = v.model;
      for (unsigned p = 0; p < 5; ++p) {
        frame.parameters[t][p] = v.parameters[p];
      }
      for (unsigned p = 0; p < 8; ++p) {
        frame.track_parameters[t][p] = r.current[p];
        frame.sources[t][p] =
            simple ? uint8_t(morph && morph_index(uint16_t(p + 1)) < kCommonMorphParameters ? unsigned(FromMorph) : 0u)
                  : uint8_t(resolve_parameter(*project_, state, t, uint16_t(p + 1), r.active_locks,
                                              unsigned(r.automation_cell), control_all_, control_all_id_,
                                              control_all_delta_, nullptr, r.automation_live,
                                              &gesture_overlay_, r.pattern, nullptr, nullptr, &mod)
                                .sources);
      }
      for (unsigned i = 0; i < 8; ++i) {
        const uint32_t key = frame.controls_target[i];
        if ((key >> 16) == t) {
          uint16_t target = uint16_t(key);
          if (target >= 384 && target < 472) {
            unsigned g = target < 448   ? group_fx_group(target)
                         : target < 464 ? (target - 448) / 2
                                        : target - 464;
            unsigned field = target < 448   ? group_fx_field(target)
                             : target < 464 ? 8 + (target - 448) % 2
                                            : 10;
            frame.controls_value[i] = group_fx_target_[g][field];
            frame.controls_origin[i] = group_origin_[target - 384];
          } else if (target == 472 || target == 473) {
            const bool manual = performance_fx_manual_mode_ != PerformanceFx::Off;
            frame.controls_origin[i] =
                playing_ && !manual ? performance_fx_origin_[target - 472] : ControlOrigin{};
            frame.controls_value[i] = target == 472 ? float(performance_fx_applied_)
                                      : manual      ? performance_fx_manual_amount_
                                      : playing_    ? performance_fx_auto_amount_
                                                    : parameter_base(*project_, state, target);
          } else if (plain && target) {
            const auto id = bind_parameter_target(state.instrument, target);
            const auto base = parameter_base(*project_, state, target);
            frame.controls_value[i] = !valid_target_address(id) ? clamp_parameter(target, base)
                                    : unavailable_target(id) ? base : clamp_target(id, base);
            frame.controls_origin[i] = {0, r.last_step, uint8_t(t)};
          } else {
            auto resolved =
                target ? resolve_parameter(*project_, state, t, target, r.active_locks,
                                           unsigned(r.automation_cell), control_all_, control_all_id_,
                                           control_all_delta_, nullptr, r.automation_live, &gesture_overlay_,
                                           r.pattern, nullptr, nullptr, &mod)
                       : ParameterValue{};
            frame.controls_value[i] = resolved.value;
            frame.controls_origin[i] = {uint8_t(resolved.sources), r.last_step, uint8_t(t)};
          }
        }
      }
      copy_visual_ring(frame.waveform[t], visual_wave_[t], unsigned(sample_count_));
    }
    if (visual_build_track_ == 16) {
      visual_frames_.push_commit();
      visual_limit_main_ = visual_limit_cue_ = 0;
      visual_invalid_audio_ = false;
      visual_build_ = nullptr;
    }
    finish();
  }
}

} // namespace groove
