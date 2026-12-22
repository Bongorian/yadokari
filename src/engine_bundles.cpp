#include "drum_gm.h"
#include "engine.h"
#include "alloc_policy.h"
#include "pcm_output.h"
#include "note_transform.h"
#include "instrument_math.h"
#include <math.h>
namespace groove {
// ---- W2 render-ahead bundles -------------------------------------------
// Factored per-sample renders for the bundle-eligible voices. The canonical
// branches in render_non_sampler_voice perform the identical operations in
// the identical order: the env gate first, an optional parameters() call at
// a refresh sample, one next() call, then the branch's env rule. The bundle
// cross-check verifies this equivalence bit-exactly on real adoptions and
// disables bundles for the boot on any mismatch.
static float bundle_sample(AdditiveVoice& dsp, const float* params, float frequency, bool gate, float& env) {
  if (env < 0.00001f) {
    return 0;
  }
  if (params) {
    dsp.parameters(params);
  }
  float x = dsp.next(frequency, gate);
  env = dsp.active() ? 1 : 0;
  return x;
}
static float bundle_sample(PhaseDistVoice& dsp, const float* params, float frequency, bool gate, float& env) {
  if (env < 0.00001f) {
    return 0;
  }
  if (params) {
    dsp.parameters(params);
  }
  float x = dsp.next(frequency, gate);
  env = dsp.active() ? 1 : 0;
  return x;
}
static float bundle_sample(FormantVoice& dsp, const float* params, float frequency, bool gate, float& env) {
  if (env < 0.00001f) {
    return 0;
  }
  if (params) {
    dsp.parameters(params);
  }
  float x = dsp.next(frequency, gate);
  env = dsp.active() ? 1 : 0;
  return x;
}
static float bundle_sample(WavetableVoice& dsp, const float* params, float frequency, bool gate, float& env) {
  if (env <= 0) {
    return 0;
  }
  if (params) {
    dsp.parameters(params);
  }
  float x = dsp.next(frequency, gate);
  env = dsp.active() ? __builtin_fmaxf(dsp.level(), 0.0001f) : 0;
  return x;
}
static float bundle_sample(VirtualAnalogVoice& dsp, const float* params, float frequency, bool gate,
                           float& env) {
  if (env <= 0) {
    return 0;
  }
  if (params) {
    dsp.parameters(params);
  }
  float x = dsp.next(frequency, gate);
  env = dsp.active() ? __builtin_fmaxf(dsp.level(), .0001f) : 0;
  return x;
}
static const float* bundle_params(const RenderBundleJob& job, unsigned offset) {
  for (unsigned ri = 0; ri < job.refresh_count; ++ri) {
    if (job.refresh_offset[ri] == offset) {
      return job.values;
    }
  }
  return nullptr;
}
static bool bundle_bits(float a, float b) {
  uint32_t x, y;
  __builtin_memcpy(&x, &a, 4);
  __builtin_memcpy(&y, &b, 4);
  return x == y;
}
// Render one sub-block from the canonical state and compare it, and a probe
// sample rendered from both end states, bit-exactly with the worker's.
template <class Dsp>
static bool bundle_cross_check(Dsp& canonical, const Dsp& checkpoint, const RenderBundleJob& job,
                               unsigned offset) {
  float env = offset ? job.env[offset - 1] : job.env0;
  Dsp scratch = canonical;
  for (unsigned o = offset; o < offset + RenderBundleJob::kSubFrames && o < job.frames; ++o) {
    float x = bundle_sample(scratch, bundle_params(job, o), job.frequency, !job.released, env);
    if (!bundle_bits(x, job.out[o]) || !bundle_bits(env, job.env[o])) {
      return false;
    }
  }
  Dsp probe = checkpoint;
  float probe_env = env;
  float probe_x = bundle_sample(probe, nullptr, job.frequency, !job.released, probe_env);
  float scratch_x = bundle_sample(scratch, nullptr, job.frequency, !job.released, env);
  return bundle_bits(scratch_x, probe_x) && bundle_bits(env, probe_env);
}
bool render_bundle_job(RenderBundleJob& job) {
  if (job.fir.direction != TextureFirWork::Direction::None) {
    job.fir.render_to(job.fir.output);
    if (job.fir.direction != TextureFirWork::Direction::Upsample) {
      encode_texture_pcm(job.fir.output, job.input_pcm);
    }
    __atomic_store_n(&job.progress, 1u, __ATOMIC_RELEASE);
    return false;
  }
  const unsigned subs = (job.frames + RenderBundleJob::kSubFrames - 1) / RenderBundleJob::kSubFrames;
  const unsigned sub = job.next_sub;
  if (sub >= subs) {
    return false;
  }
  const unsigned begin = sub * RenderBundleJob::kSubFrames;
  unsigned end = begin + RenderBundleJob::kSubFrames;
  if (end > job.frames) {
    end = job.frames;
  }
  for (unsigned offset = begin; offset < end; ++offset) {
    const float* params = bundle_params(job, offset);
    float x = 0;
    switch (Instrument(job.instrument)) {
    case Instrument::Additive:
      x = bundle_sample(job.live.additive, params, job.frequency, !job.released, job.env_live);
      break;
    case Instrument::PhaseDist:
      x = bundle_sample(job.live.phase_dist, params, job.frequency, !job.released, job.env_live);
      break;
    case Instrument::Formant:
      x = bundle_sample(job.live.formant, params, job.frequency, !job.released, job.env_live);
      break;
    case Instrument::Wavetable:
      x = bundle_sample(job.live.wavetable, params, job.frequency, !job.released, job.env_live);
      break;
    case Instrument::VirtualAnalog:
      x = bundle_sample(job.live.virtual_analog, params, job.frequency, !job.released, job.env_live);
      break;
    default:
      break;
    }
    job.out[offset] = x;
    job.env[offset] = job.env_live;
  }
  switch (Instrument(job.instrument)) {
  case Instrument::Additive:
    new (&job.checkpoint[sub].additive) AdditiveVoice(job.live.additive);
    break;
  case Instrument::PhaseDist:
    new (&job.checkpoint[sub].phase_dist) PhaseDistVoice(job.live.phase_dist);
    break;
  case Instrument::Formant:
    new (&job.checkpoint[sub].formant) FormantVoice(job.live.formant);
    break;
  case Instrument::Wavetable:
    new (&job.checkpoint[sub].wavetable) WavetableVoice(job.live.wavetable);
    break;
  case Instrument::VirtualAnalog:
    new (&job.checkpoint[sub].virtual_analog) VirtualAnalogVoice(job.live.virtual_analog);
    break;
  default:
    break;
  }
  job.next_sub = sub + 1;
  __atomic_store_n(&job.progress, sub + 1, __ATOMIC_RELEASE);
  return sub + 1 < subs;
}
void Engine::build_render_bundles(unsigned frames) {
  if (!bundle_helper_ || bundle_helper_->disabled()) {
    return;
  }
  if (!bundle_tracking_ready_) {
    for (unsigned k = 0; k < 16 + kPolyVoiceCapacity; ++k) {
      bundle_job_[k] = -1;
    }
    bundle_tracking_ready_ = true;
  }
  constexpr unsigned keys = 16 + kPolyVoiceCapacity;
  // Texture uses the same worker for FIR jobs, but never submits a voice
  // bundle. Avoid a second voice sweep when only native DSP is sounding.
  auto eligible = [](unsigned instrument) {
    return instrument == unsigned(Instrument::VirtualAnalog) ||
           instrument == unsigned(Instrument::Additive) || instrument == unsigned(Instrument::PhaseDist) ||
           instrument == unsigned(Instrument::Formant) || instrument == unsigned(Instrument::Wavetable);
  };
  unsigned sounding_va = 0;
  bool has_other = false;
  // Main voices occupy the low 16 bits. A pooled voice relinquishes its
  // unfinished bundle together with its active bit in set_poly_owner().
  uint64_t candidates = 0;
  for (uint64_t mask = (uint64_t(poly_active_) << 16) | 0xffffu; mask; mask &= mask - 1) {
    const unsigned k = unsigned(__builtin_ctzll(mask));
    const auto& voice = k < 16 ? voices_[k] : poly_voices_[k - 16].voice;
    if (voice.env >= .00001f && eligible(voice.instrument)) {
      candidates |= uint64_t(1) << k;
      if (voice.instrument == unsigned(Instrument::VirtualAnalog)) {
        ++sounding_va;
      } else {
        has_other = true;
      }
    }
    int ji = bundle_job_[k];
    if (ji < 0) {
      continue;
    }
    auto& job = bundle_helper_->at(unsigned(ji));
    if (sample_count_ >= job.start_sample + job.frames) {
      bundle_forget(k);
    }
  }
  // Stagger VA submissions. Additive submits immediately and spreads
  // renewals by choosing a shorter first window below.
  if (!sounding_va && !has_other) {
    return;
  }
  const unsigned va_quota =
      frames == RenderBundleJob::kSubFrames
          ? (sounding_va + RenderBundleJob::kSubBlocks - 1) / RenderBundleJob::kSubBlocks
          : keys;
  unsigned published_va = 0;
  auto try_build = [&](unsigned t, Voice& v, unsigned key) {
    if (bundle_job_[key] >= 0) {
      return;
    }
    const unsigned instrument = v.instrument;
    const bool va = instrument == unsigned(Instrument::VirtualAnalog);
    if (va && published_va >= va_quota) {
      return;
    }
    // VA renders the raw voice only; Layer gain/pan/detune and leaf FX stay on the
    // owner after the voice output, so Layer children (composite) may be bundled.
    // Asset slot views may be rebound by the canonical audio owner.
    if (instrument == unsigned(Instrument::Wavetable) && v.wavetable.custom_table()) {
      return;
    }
    // Every pooled voice has leaf storage, including ordinary held notes.
    // The composite and kit flags identify voices using those sound contexts.
    if ((!va && (v.composite || v.kit_pad < 16)) || v.step_pitch.remaining || v.env < 0.00001f) {
      return;
    }
    auto& r = runtime_[t];
    const auto& state = track(t);
    unsigned span = RenderBundleJob::kFrames;
    if (instrument == unsigned(Instrument::Additive) && frames == RenderBundleJob::kSubFrames) {
      // Each voice renews on its own quantum. The first job can be short,
      // then has a full window at its regular phase even after a late worker.
      constexpr unsigned period = RenderBundleJob::kSubBlocks;
      const unsigned phase = unsigned((sample_count_ / RenderBundleJob::kSubFrames) % period);
      const unsigned distance = (key % period + period - phase) % period;
      if (distance) {
        span = distance * RenderBundleJob::kSubFrames;
      }
    }
    // Keep complete checkpoints before the next discontinuity. Dropping
    // a whole window here puts up to eight quanta per voice back on the
    // audio core just before a synchronized attack.
    auto stop_before = [&](uint64_t deadline) {
      if (deadline <= sample_count_) {
        span = 0;
      } else if (deadline - sample_count_ < span) {
        constexpr unsigned block = RenderBundleJob::kSubFrames;
        span = unsigned(deadline - sample_count_) / block * block;
      }
    };
    if (!v.released && v.off_at) stop_before(v.off_at);
    if (r.playing && r.due) stop_before(r.due);
    if (r.retriggers) stop_before(r.retrigger_at);
    if (r.follow_due) stop_before(r.grid > 0 ? uint64_t(r.grid) : 0);
    // The first sub-block usually races the helper. Avoid a one-block
    // publication whose result cannot be reused in the next quantum.
    if (span < 2 * RenderBundleJob::kSubFrames && instrument != unsigned(Instrument::Additive)) {
      return;
    }
    if (!span) return;
    const float* bases = nullptr;
    switch (Instrument(instrument)) {
    case Instrument::Additive:
      bases = (v.sound_locked || state.instrument != Instrument::Additive) ? v.additive_base.values
                                                                           : state.additive.values;
      break;
    case Instrument::PhaseDist:
      bases = (v.sound_locked || state.instrument != Instrument::PhaseDist) ? v.phase_dist_base.values
                                                                            : state.phase_dist.values;
      break;
    case Instrument::Formant:
      bases = (v.sound_locked || state.instrument != Instrument::Formant) ? v.formant_base.values
                                                                          : state.formant.values;
      break;
    case Instrument::Wavetable:
      bases = (v.sound_locked || state.instrument != Instrument::Wavetable) ? v.wavetable_base.values
                                                                            : state.wavetable.values;
      break;
    case Instrument::VirtualAnalog:
      bases = (v.sound_locked || state.instrument != Instrument::VirtualAnalog) ? v.va_base.values
                                                                                : state.virtual_analog.values;
      break;
    default:
      return;
    }
    auto* job = bundle_helper_->claim();
    if (!job) {
      return;
    }
    __builtin_memset(job->values, 0, sizeof job->values);
    if (!resolve_unlayered_engine(*project_, state, t, Instrument(instrument), r.active_locks,
                                  r.automation_live, &gesture_overlay_, r.pattern, control_all_,
                                  control_all_id_, bases, job->values, 0, 0, nullptr, v.route_override())) {
      bundle_helper_->retire(*job);
      return; // resolution is time-varying: canonical only
    }
    if (instrument == unsigned(Instrument::Wavetable) &&
        (v.wt_reserved.oscillators != 1 || job->values[WavetableUnisonCount] != 1 ||
         wavetable_load(job->values).extended != v.wt_reserved.extended)) {
      bundle_helper_->retire(*job);
      return; // canonical audio owner negotiates route changes
    }
    job->key = &v;
    job->voice_key = key;
    job->track = t;
    job->instrument = instrument;
    job->start_sample = sample_count_;
    job->automation_tick = r.automation_tick;
    job->generation = generation_;
    job->epoch = v.voice_epoch;
    job->instance = v.voice_instance;
    job->frequency = v.frequency;
    job->released = v.released;
    job->env0 = v.env;
    job->env_live = v.env;
    job->frames = span;
    job->param_count = 0;
    job->refresh_count = 0;
    const unsigned mask = (instrument == unsigned(Instrument::Wavetable) || va) ? 31u : 63u;
    static_assert(RenderBundleJob::kMaxRefresh >= (RenderBundleJob::kFrames + 31) / 32,
                  "control refresh capacity");
    for (unsigned off = unsigned(-sample_count_) & mask; off < span; off += mask + 1) {
      job->refresh_offset[job->refresh_count++] = uint16_t(off);
    }
    switch (Instrument(instrument)) {
    case Instrument::Additive:
      new (&job->live.additive) AdditiveVoice(v.additive);
      job->param_count = 25;
      break;
    case Instrument::PhaseDist:
      new (&job->live.phase_dist) PhaseDistVoice(v.phase_dist);
      job->param_count = 9;
      break;
    case Instrument::Formant:
      new (&job->live.formant) FormantVoice(v.formant);
      job->param_count = 9;
      break;
    case Instrument::Wavetable:
      new (&job->live.wavetable) WavetableVoice(v.wavetable);
      job->param_count = kWavetableParameterCount;
      break;
    case Instrument::VirtualAnalog:
      new (&job->live.virtual_analog) VirtualAnalogVoice(v.oscillator.dual);
      job->live.virtual_analog.detach_trigger_bank();
      job->param_count = uint8_t(kVirtualAnalogParameterCount);
      break;
    default:
      break;
    }
    bundle_helper_->publish(*job);
    if (va && ++published_va == va_quota) {
      bundle_next_key_ = (key + 1) % keys;
    }
    bundle_job_[key] = int(bundle_helper_->index(*job));
    bundle_sub_from_job_[key] = false;
    bundle_prev_from_job_[key] = false;
  };
  unsigned key = sounding_va ? bundle_next_key_ : 0;
  // Preserve round-robin priority across holes and across the wrap.
  while (candidates) {
    const uint64_t suffix = candidates & (~uint64_t(0) << key);
    key = unsigned(__builtin_ctzll(suffix ? suffix : candidates));
    candidates &= ~(uint64_t(1) << key);
    if (key < 16) {
      try_build(key, voices_[key], key);
    } else {
      auto& p = poly_voices_[key - 16];
      if (p.owner < 16 && !p.pending) {
        try_build(p.owner, p.voice, key);
      }
    }
    if (++key == keys) {
      key = 0;
    }
    if (!has_other && published_va >= va_quota) {
      break;
    }
  }
}
void Engine::bundle_forget(unsigned key) {
  int ji = bundle_job_[key];
  if (ji < 0) {
    return;
  }
  bundle_helper_->retire(bundle_helper_->at(unsigned(ji)));
  bundle_job_[key] = -1;
  bundle_sub_from_job_[key] = false;
  bundle_prev_from_job_[key] = false;
}
bool Engine::bundle_take(unsigned t, Voice& v, unsigned voice_key, float& l, float& r) {
  if (!bundle_tracking_ready_) {
    return false;
  }
  int ji = bundle_job_[voice_key];
  if (ji < 0) {
    return false;
  }
  auto* slot = bundle_helper_;
  auto& job = slot->at(unsigned(ji));
  const uint64_t s = sample_count_;
  if (job.key != &v || job.voice_key != voice_key || s < job.start_sample ||
      s >= job.start_sample + job.frames) {
    bundle_forget(voice_key);
    return false;
  }
  const unsigned offset = unsigned(s - job.start_sample);
  const unsigned sub = offset / RenderBundleJob::kSubFrames;
  const bool same_voice =
      job.instance == v.voice_instance && job.instrument == v.instrument && job.generation == generation_;
  bool just_adopted = false;
  if (offset && (offset % RenderBundleJob::kSubFrames) == 0) {
    bundle_sub_from_job_[voice_key] =
        false; // a new sub-block re-enters the start path (progress + cross-check)
    if (bundle_prev_from_job_[voice_key] && same_voice) {
      const unsigned done = sub - 1;
      switch (Instrument(job.instrument)) {
      case Instrument::Additive:
        v.additive = job.checkpoint[done].additive;
        break;
      case Instrument::PhaseDist:
        v.phase_dist = job.checkpoint[done].phase_dist;
        break;
      case Instrument::Formant:
        v.formant = job.checkpoint[done].formant;
        break;
      case Instrument::Wavetable:
        v.wavetable = job.checkpoint[done].wavetable;
        break;
      case Instrument::VirtualAnalog:
        v.oscillator.dual.adopt(job.checkpoint[done].virtual_analog);
        break;
      default:
        break;
      }
      ++bundle_adopted_subblocks_;
      slot->note_adopted(1, RenderBundleJob::kSubFrames);
      bundle_prev_from_job_[voice_key] = false;
      just_adopted = true;
    }
  }
  if (!same_voice || job.epoch != v.voice_epoch || job.released != v.released ||
      !bundle_bits(job.frequency, v.frequency) || job.automation_tick != runtime_[t].automation_tick) {
    // A control event reached this voice inside the window. If part of the
    // current sub-block was already consumed from the job and the note
    // instance is unchanged, replay that prefix on the canonical state
    // (discarding the duplicate outputs) so it reaches this sample before
    // the canonical branch renders it. A new note instance was
    // re-initialised by its trigger and needs no replay.
    if (bundle_sub_from_job_[voice_key] && same_voice) {
      const unsigned begin = offset - (offset % RenderBundleJob::kSubFrames);
      float env = begin ? job.env[begin - 1] : job.env0;
      for (unsigned o = begin; o < offset; ++o) {
        const float* params = bundle_params(job, o);
        switch (Instrument(job.instrument)) {
        case Instrument::Additive:
          bundle_sample(v.additive, params, job.frequency, !job.released, env);
          break;
        case Instrument::PhaseDist:
          bundle_sample(v.phase_dist, params, job.frequency, !job.released, env);
          break;
        case Instrument::Formant:
          bundle_sample(v.formant, params, job.frequency, !job.released, env);
          break;
        case Instrument::Wavetable:
          bundle_sample(v.wavetable, params, job.frequency, !job.released, env);
          break;
        case Instrument::VirtualAnalog:
          bundle_sample(v.oscillator.dual, params, job.frequency, !job.released, env);
          break;
        default:
          break;
        }
      }
      v.env = env;
      slot->note_replayed(offset - begin);
    }
    slot->note_invalidated();
    bundle_forget(voice_key);
    return false;
  }
  if (!bundle_sub_from_job_[voice_key]) {
    // Once canonical rendering starts for a sub-block, it owns the whole sub-block.
    if (offset % RenderBundleJob::kSubFrames) {
      return false;
    }
    if (slot->progress(job) <= sub) {
      slot->note_late();
      return false;
    }
    if (offset == 0 || (just_adopted && (bundle_adopted_subblocks_ % 256) == 0)) {
      bool ok = false;
      switch (Instrument(job.instrument)) {
      case Instrument::Additive:
        ok = bundle_cross_check(v.additive, job.checkpoint[sub].additive, job, offset);
        break;
      case Instrument::PhaseDist:
        ok = bundle_cross_check(v.phase_dist, job.checkpoint[sub].phase_dist, job, offset);
        break;
      case Instrument::Formant:
        ok = bundle_cross_check(v.formant, job.checkpoint[sub].formant, job, offset);
        break;
      case Instrument::Wavetable:
        ok = bundle_cross_check(v.wavetable, job.checkpoint[sub].wavetable, job, offset);
        break;
      case Instrument::VirtualAnalog:
        ok = bundle_cross_check(v.oscillator.dual, job.checkpoint[sub].virtual_analog, job, offset);
        break;
      default:
        break;
      }
      slot->note_checked();
      if (!ok) {
        slot->note_mismatch();
        slot->disable();
        bundle_forget(voice_key);
        return false;
      }
    }
    bundle_sub_from_job_[voice_key] = true;
  }
  l = r = job.out[offset];
  v.env = job.env[offset];
  if ((offset + 1) % RenderBundleJob::kSubFrames == 0 || offset + 1 >= job.frames) {
    bundle_prev_from_job_[voice_key] = true;
  }
  if (offset + 1 >= job.frames) {
    const unsigned last = job.frames / RenderBundleJob::kSubFrames - 1;
    switch (Instrument(job.instrument)) {
    case Instrument::Additive:
      v.additive = job.checkpoint[last].additive;
      break;
    case Instrument::PhaseDist:
      v.phase_dist = job.checkpoint[last].phase_dist;
      break;
    case Instrument::Formant:
      v.formant = job.checkpoint[last].formant;
      break;
    case Instrument::Wavetable:
      v.wavetable = job.checkpoint[last].wavetable;
      break;
    case Instrument::VirtualAnalog:
      v.oscillator.dual.adopt(job.checkpoint[last].virtual_analog);
      break;
    default:
      break;
    }
    ++bundle_adopted_subblocks_;
    slot->note_adopted(1, RenderBundleJob::kSubFrames);
    bundle_forget(voice_key);
  }
  return true;
}

} // namespace groove
