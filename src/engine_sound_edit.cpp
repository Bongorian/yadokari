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
void Engine::command_set_instrument(const CommandState& c, TrackView& state) {
  if (c.value < unsigned(Instrument::Unknown) && engine_rate_supported(Instrument(c.value), rate_) &&
      (c.value != unsigned(Instrument::Resonator) || resonators_) &&
      (c.value != unsigned(Instrument::Texture) || textures_)) {
    Instrument previous = state.instrument;
    if (previous != Instrument(c.value)) {
      release_native(c.track);
    }
    if (previous != Instrument(c.value)) {
      retire_sampler_source(c.track);
      state.mod_routes.count = 0;
      state.definition_cookie = 0;
      state.preset_name[0] = 0;
      state.preset_identity = {};
      state.preset_slot = kNoPreset;
      state.preset_fx = {};
      state.output_trim = 1;
    }
    state.instrument = Instrument(c.value);
    {
      // Editing one track must never unmute the other tracks after Panic.
      if (previous != state.instrument && state.instrument == Instrument::Texture) {
        suspended_textures_ &= uint16_t(~(1u << c.track));
      }
      if (state.instrument == Instrument::Empty) {
        note_off(c.track);
        clear_poly(c.track);
        voices_[c.track].sampler.stop();
        voices_[c.track].env = 0;
        voices_[c.track].instrument = unsigned(Instrument::Empty);
        runtime_[c.track].retriggers = 0;
      }
      if (resonators_ && (previous == Instrument::Resonator || state.instrument == Instrument::Resonator)) {
        resonators_[c.track].reset(project_->random_seed ^ (c.track * 0x9e3779b9u));
      }
      if (textures_ && (previous == Instrument::Texture || state.instrument == Instrument::Texture)) {
        textures_[c.track].reset(project_->random_seed ^ (c.track * 0x9e3779b9u));
      }
      if (voices_[c.track].instrument == unsigned(Instrument::Texture) ||
          voices_[c.track].instrument == unsigned(Instrument::Resonator)) {
        voices_[c.track].instrument = unsigned(Instrument::Empty);
        voices_[c.track].env = 0;
        voices_[c.track].sound_locked = false;
      }
      if (state.instrument != Instrument::DrumKit) {
        kit_repeat_pads_[c.track] = 0;
        kit_repeat_tracks_ &= uint16_t(~(1u << c.track));
        clear_kit_early(c.track);
      }
    }
  }
}

void Engine::command_set_sample(const CommandState& c, TrackView& state) {
  if (c.value < kSampleAssets) {
    if (c.step == unsigned(Instrument::Wavetable) && state.instrument == Instrument::Wavetable &&
        read_wavetable_asset(c.sample).frames) {
      bind_sample(c.value, c.sample);
      if (c.parameter == 1) {
        project_->assets[c.value].metadata = c.metadata;
      }
      state.wavetable.values[WavetableTable] = float(kWavetableFirstAsset + c.value);
      return;
    }
    // Rebinding material is not replacement of the attached Sampler instance.
    // Existing voices retain their WavView/rate/root and follow its live speed.
    if (state.instrument != Instrument::Sampler) {
      retire_sampler_source(c.track);
      voices_[c.track].sampler.stop();
    }
    bind_sample(c.value, c.sample);
    if (c.parameter == 1) {
      project_->assets[c.value].metadata = c.metadata;
    }
    state.sample_slot = uint8_t(c.value);
    {
      auto next = c.step == unsigned(Instrument::Granular) ? Instrument::Granular : Instrument::Sampler;
      if (state.instrument != next) {
        state.mod_routes.count = 0;
        state.definition_cookie = 0;
        state.preset_name[0] = 0;
        state.preset_identity = {};
        state.preset_slot = kNoPreset;
        state.preset_fx = {};
        state.output_trim = 1;
      }
      state.instrument = next;
    }
  }
}

void Engine::command_set_kit_pad(const CommandState& c, TrackView& state) {
  if (c.step < 16 && state.instrument == Instrument::DrumKit && valid_sample_edit(c.kit_pad.edit)) {
    auto& pad = state.kit.pads[c.step];
    KitPadState prior = pad;
    pad = c.kit_pad;
    bool valid = (pad.sample[0] < kSampleAssets || pad.sample[0] == 255) &&
                 (pad.sample[1] < kSampleAssets || pad.sample[1] == 255) && pad.layer_mode <= 3 &&
                 pad.velocity_split <= 127 && pad.level >= 0 && pad.level <= 1 && pad.pan >= -1 &&
                 pad.pan <= 1 && pad.filter >= 0 && pad.filter <= 1 && pad.delay_send >= 0 &&
                 pad.delay_send <= 1 && pad.reverb_send >= 0 && pad.reverb_send <= 1 &&
                 pad.insert_fx[0] >= 0 && pad.insert_fx[0] < kFxCount &&
                 pad.insert_fx[0] == float(unsigned(pad.insert_fx[0])) && pad.insert_fx[1] >= 0 &&
                 pad.insert_fx[1] <= 1 && pad.insert_fx[2] >= 0 && pad.insert_fx[2] <= 1 &&
                 pad.insert_fx[3] >= 0 && pad.insert_fx[3] <= 1;
    if (!valid) {
      pad = prior;
      return;
    }
    if (c.parameter == 1 && c.value < kSampleAssets) {
      bind_sample(c.value, c.sample);
      project_->assets[c.value].metadata = c.metadata;
    }
    refresh_parameters(c.track);
    if (pad.muted && !prior.muted) {
      kit_early_[c.track][c.step].remaining = 0;
      kit_early_pads_[c.track] &= uint16_t(~(1u << c.step));
      if (!kit_early_pads_[c.track]) {
        kit_early_tracks_ &= uint16_t(~(1u << c.track));
      }
      kit_repeat_[c.track][c.step].remaining = 0;
      kit_repeat_pads_[c.track] &= uint16_t(~(1u << c.step));
      if (!kit_repeat_pads_[c.track]) {
        kit_repeat_tracks_ &= uint16_t(~(1u << c.track));
      }
      for (auto& voice : poly_voices_) {
        if (voice.owner == c.track && voice.voice.kit_pad == c.step) {
          release_poly(voice, true);
        }
      }
    }
  }
}

void Engine::command_set_parameter(const CommandState& c, TrackView& state) {
  if (c.step == 1 && (!valid_parameter(c.parameter, c.scalar2) || !valid_parameter(c.parameter, c.scalar3))) {
    return;
  }
  if (set_parameter_base(*project_, state, c.parameter, c.scalar)) {
    if (c.parameter >= 128 && c.parameter < 256 && c.value == 2) {
      state.midi_cc_used[(c.parameter - 128) / 8] &= uint8_t(~(1u << ((c.parameter - 128) % 8)));
    }
    if (c.parameter >= 260 && c.parameter <= 261 && c.value == 2) {
      state.expression_used &= uint8_t(~(1u << (c.parameter - 260)));
    }
    if (c.parameter >= 128 && c.parameter < 256) {
      runtime_[c.track].cc_held[c.parameter - 128] = true;
      runtime_[c.track].cc_sent[c.parameter - 128] = 255;
    }
    if (c.step == 1 || (c.step == 0 && project_->morph_enabled)) {
      unsigned owner = morph_project_parameter(c.parameter) ? 0 : c.track;
      set_morph_endpoint(project_->morph_a[owner], state, c.parameter, c.step ? c.scalar2 : c.scalar);
      set_morph_endpoint(project_->morph_b[owner], state, c.parameter, c.step ? c.scalar3 : c.scalar);
    }
    { refresh_parameters(c.track); }
    refresh_effects();
  }
}

void Engine::command_apply_sound(const CommandState& c, TrackView& state, const SoundState& command_sound) {
  layer_failure_[c.track] = 0;
  if (valid_sound(command_sound) && command_sound.instrument != Instrument::Unknown) {
    retire_sampler_source(c.track);
    mount_sound(state, command_sound);
    state.preset_slot = preset_slot_for(*project_, command_sound.identity);
    refresh_parameters(c.track);
  }
}

void Engine::command_set_sound(const CommandState& c, const SoundState& command_sound) {
  if (c.value < kPresetSlots && valid_sound(command_sound)) {
    install_pool_definition(*project_, c.value, command_sound);
  }
}

void Engine::command_register_preset(const CommandState& c, TrackView& state,
                                     const SoundState& command_sound) {
  if (c.value < kPresetSlots && valid_sound(command_sound) && command_sound.identity.assigned()) {
    project_->sounds[c.value] = command_sound;
    state.preset_identity = command_sound.identity;
    state.preset_slot = c.value;
    state.preset_fx = command_sound.fx;
    state.output_trim = command_sound.output_trim;
    copy_track_field(state.preset_name, command_sound.preset_name);
    twin_registered(*project_, c.track, c.value);
  }
}

void Engine::command_toggle_twin(const CommandState& c) {
  sound_payload_plan_dirty_ = true;
  if (project_->twins[c.track].prepared()) {
    if (playing_) {
      twin_pending_ |= uint16_t(1u << c.track);
    } else {
      apply_twin_switch(c.track);
    }
  }
}

void Engine::command_install_twin() {
  {
    auto* p = __atomic_load_n(&twin_install_, __ATOMIC_ACQUIRE);
    if (!p) {
      return;
    }
    bool ok = !__atomic_load_n(&p->cancel, __ATOMIC_ACQUIRE) && p->generation == generation_ &&
              p->revision == cc_generation_ && p->track < 16 && p->asset < kSampleAssets &&
              p->twin.prepared() && twin_capture_allowed(p->track);
    if (ok) {
      project_->sounds[p->twin.source] = p->source;
      project_->sounds[p->twin.sampled] = p->sampled;
      project_->assets[p->asset] = p->material;
      bind_sample(p->asset, p->view);
      project_->twins[p->track] = p->twin;
      ++sound_payload_epoch_;
      sound_payload_plan_dirty_ = true;
    }
    __atomic_store_n(&p->status, ok ? 1u : 2u, __ATOMIC_RELEASE);
  }
}

} // namespace groove
