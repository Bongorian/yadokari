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
void Engine::command_midi_input(const CommandState& c, TrackView& state) {
  {
    if (!(c.scalar >= 0 && c.scalar < 128)) {
      return;
    }
    uint8_t status = uint8_t(c.value), data = uint8_t(c.scalar);
    uint16_t input_identity = (c.parameter & 0x800) ? 272 : uint16_t((c.parameter & 15) * 16 + (status & 15));
    if (multitimbral_ && status >= 0xf0) {
      return;
    }
    if (multitimbral_ && (status & 0xf0) == 0xb0 && (c.step == 0 || c.step == 32) && c.parameter < 16) {
      module_bank_[c.parameter][status & 15][c.step == 32 ? 1 : 0] = data;
      return;
    }
    if (multitimbral_ && (status & 0xf0) == 0xc0 && c.parameter < 16) {
      const auto& bank = module_bank_[c.parameter][status & 15];
      unsigned slot = (unsigned(bank[0]) * 128 + bank[1]) * 128 + c.step;
      unsigned reason = 0;
      if (project_->audio[c.track].kind != TrackKind::Instrument) {
        reason = 5;
      } else if (slot >= kPresetSlots) {
        reason = 1;
      } else if (project_->sounds[slot].instrument == Instrument::Empty) {
        reason = 2;
      } else if (project_->sounds[slot].instrument == Instrument::Unknown) {
        reason = 3;
      } else if (!events_.free_space() || !attached_payload_ || !attached_payload_->free_space() ||
                 !mount_override(c.track, slot)) {
        reason = 4;
      }
      if (!reason) {
        note_off(c.track);
        refresh_parameters(c.track);
        module_slot_[c.track] = uint16_t(slot);
      }
      module_reason_[c.track] = uint8_t(reason);
      return;
    }
    // Received transport is applied locally, never echoed back to its source.
    if (status == 0xfa) {
      command({CommandType::Start, 0, 1, 0});
      external_clock_estimator_.reset();
      if (external_clock_) {
        slave_anchored_ = false;
        slave_base_valid_ = false;
        slave_have_tick_ = false;
      }
    } else if (status == 0xfc) {
      command({CommandType::Stop, 0, 1, 0});
    } else if (status == 0xfb) {
      command({CommandType::Continue, 0, 1, 0});
      if (external_clock_) {
        slave_anchor(false);
      }
    } else if (status == 0xf2 && external_clock_) {
      if (seek_song(unsigned(c.step) | (unsigned(data) << 7), false)) {
        slave_anchor(false);
      }
    } else if (status == 0xf8 && external_clock_) {
      slave_clock_tick();
    } else if ((status & 0xf0) == 0x90 && data) {
      int kit_pad = state.instrument == Instrument::DrumKit ? kit_gm_pad(state.kit, c.step) : -1;
      if (state.instrument == Instrument::DrumKit && kit_pad < 0) {
        return;
      }
      prepare_repeat_input();
      incoming_midi_ = true;
      Voice* v = trigger(c.track, data, state.instrument == Instrument::DrumKit ? 36 + kit_pad : c.step,
                         nullptr, &state, 0, false, true, -1, kit_pad);
      incoming_midi_ = false;
      if (v) {
        for (auto* child = v; child; child = child->layer_peer) {
          child->received_channel = input_identity;
          if (kit_pad >= 0) {
            child->input_note = c.step;
          }
          child->oscillator.hold_daisy();
        }
        RepeatPad* slot = nullptr;
        for (auto& held : repeat_midi_) {
          if (held.held && held.track == c.track && held.note == c.step && held.channel == input_identity) {
            slot = &held;
            break;
          }
        }
        if (!slot) {
          for (auto& held : repeat_midi_) {
            if (!held.held) {
              slot = &held;
              break;
            }
          }
        }
        if (slot) {
          *slot = {true,
                   c.track,
                   c.step,
                   data,
                   input_identity,
                   uint8_t(c.pattern < 16 ? c.pattern : runtime_[c.track].pattern),
                   state.sample_slice};
          slot->kit_pad = kit_pad >= 0 ? uint8_t(kit_pad) : 255;
          slot->native_drum = !(c.parameter & 0x800);
        } else {
          __atomic_add_fetch(&repeat_dropped_, 1, __ATOMIC_RELAXED);
        }
        if (state.instrument != Instrument::DrumKit) {
          record_note(c.track, c.step, data, input_identity, true, false, !(c.parameter & 0x800));
        }
      }
      if (state.instrument == Instrument::DrumKit) {
        record_kit_hit(c.track, unsigned(kit_pad), data);
      }
    } else if ((status & 0xf0) == 0x80 || ((status & 0xf0) == 0x90 && !data)) {
      bool retained = false;
      for (auto& held : repeat_midi_) {
        if (held.held && held.track == c.track && held.note == c.step && held.channel == input_identity) {
          if (repeat_mode_ && repeat_latch_ && input_identity != 272) {
            held.down = false;
            retained = true;
          } else {
            finish_repeat_pad(held);
            held.held = false;
          }
        }
      }
      refresh_repeat_gate();
      if (!retained) {
        finish_recorded_note(c.track, c.step, input_identity);
        release_note(c.track, c.step, input_identity);
      }
    } else if ((status & 0xf0) == 0xb0) {
      if (c.step == 120 || c.step == 123) {
        if (state.instrument == Instrument::ExternalMidi && !(c.parameter & 0x400)) {
          midi(uint8_t(0xb0 | state.midi_channel), c.step, data);
        }
        for (auto& held : repeat_midi_) {
          if (held.held && held.track == c.track && held.channel == input_identity) {
            finish_repeat_pad(held);
            held.held = false;
          }
        }
        refresh_repeat_gate();
        finish_recorded_channel(c.track, input_identity);
        release_midi_channel(c.track, input_identity, c.step == 120);
        return;
      }
      uint16_t id = state.instrument == Instrument::ExternalMidi ? uint16_t(128 + c.step)
                    : c.step == 7                                ? 1
                    : c.step == 10                               ? 2
                    : c.step == 74                               ? 3
                                                                 : 0;
      if (id) {
        float value = id >= 128 ? float(data) : id == 2 ? float(data) / 63.5f - 1 : float(data) / 127;
        CommandState edit{CommandType::SetParameter, c.track, 0, 0};
        edit.pattern = c.pattern;
        edit.parameter = id;
        edit.scalar = value;
        command(edit);
        event(EngineEventType::ParameterChanged, c.track,
              c.pattern < 16 ? c.pattern : runtime_[c.track].pattern, 0, id, value);
      }
    } else if ((status & 0xf0) == 0xc0) {
      if (state.instrument == Instrument::ExternalMidi) {
        state.midi_program = c.step;
        event(EngineEventType::ProgramChanged, c.track,
              c.pattern < 16 ? c.pattern : runtime_[c.track].pattern, 0, c.step);
        refresh_cc(c.track);
      } else {
        int local = engine_model_parameter(state.instrument);
        if (local >= 0 && set_engine_parameter(state, unsigned(local), float(c.step))) {
          event(EngineEventType::EngineParameterChanged, c.track,
                c.pattern < 16 ? c.pattern : runtime_[c.track].pattern, 0, uint16_t(local), float(c.step));
        }
      }
    } else if ((status & 0xf0) == 0xe0) {
      unsigned raw = unsigned(c.step) | (unsigned(data) << 7);
      set_track_parameter(state, 260, float(raw));
      if (project_->morph_enabled) {
        project_->morph_a[c.track].values[morph_index(260)] =
            project_->morph_b[c.track].values[morph_index(260)] = float(raw);
      }
      event(EngineEventType::ParameterChanged, c.track,
            c.pattern < 16 ? c.pattern : runtime_[c.track].pattern, 0, 260, float(raw));
      refresh_parameters(c.track);
    } else if ((status & 0xf0) == 0xd0 || (status & 0xf0) == 0xa0) {
      bool pressure_match = (status & 0xf0) == 0xd0 || voices_[c.track].input_note == c.step;
      for (const auto& p : poly_voices_) {
        if (p.owner == c.track &&
            (p.voice.input_note == c.step ||
             ((c.parameter & 0x200) && p.voice.received_channel == uint16_t(256 + (c.parameter & 15))))) {
          pressure_match = true;
        }
      }
      if (pressure_match) {
        runtime_[c.track].pressure_from_pad = (c.parameter & 0x100) != 0;
        uint8_t pressure = (status & 0xf0) == 0xd0 ? c.step : data;
        set_track_parameter(state, 261, float(pressure));
        if (project_->morph_enabled) {
          project_->morph_a[c.track].values[morph_index(261)] =
              project_->morph_b[c.track].values[morph_index(261)] = float(pressure);
        }
        if (state.instrument == Instrument::ExternalMidi && (status & 0xf0) == 0xa0) {
          auto& r = runtime_[c.track];
          auto resolved = resolve_parameter(
              *project_, state, c.track, 261, r.active_locks, unsigned(r.automation_cell), control_all_,
              control_all_id_, control_all_delta_, nullptr, r.automation_live, &gesture_overlay_, r.pattern);
          bool sent = false;
          if (c.parameter & 0x200) {
            uint16_t identity = uint16_t(256 + (c.parameter & 15));
            for (const auto& voice : poly_voices_) {
              if (voice.owner == c.track && !voice.sequenced && !voice.voice.released &&
                  voice.voice.received_channel == identity) {
                sent = midi(uint8_t(0xa0 | voice.voice.channel), voice.voice.note, uint8_t(resolved.value)) ||
                       sent;
              }
            }
          } else {
            sent = midi(uint8_t(0xa0 | state.midi_channel), transform_note(c.step, state),
                        uint8_t(resolved.value));
          }
          if (sent) {
            r.expression_channel = state.midi_channel;
            r.expression_sent_pressure = uint8_t(resolved.value);
          }
        }
        event(EngineEventType::ParameterChanged, c.track,
              c.pattern < 16 ? c.pattern : runtime_[c.track].pattern, 0, 261, float(pressure));
        refresh_parameters(c.track);
      }
    }
  }
}

} // namespace groove
