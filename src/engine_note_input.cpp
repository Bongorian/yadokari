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
void Engine::command_local_pad(const CommandState& c, TrackView& state) {
  {
    unsigned pad = c.parameter == 4 ? unsigned(c.scalar) : c.step;
    if (pad >= 16 || c.value > 127) {
      return;
    }
    release_local_midi(pad);
    bool busy = false;
    for (auto& n : local_midi_[pad]) {
      busy |= n.held;
    }
    if (busy || midi_events_.free_space() < 72) {
      return;
    }
    uint8_t notes[kStepNotes]{};
    unsigned count = 1;
    if (c.parameter == 3 && c.scalar >= 0 && c.scalar <= 127 && c.scalar2 >= 0 && c.scalar2 < kChordShapes &&
        c.scalar3 >= 0 && c.scalar3 <= 3) {
      count = chord_inputs(int(c.scalar), state, notes, unsigned(c.scalar2), unsigned(c.scalar3));
    } else {
      notes[0] = uint8_t(c.parameter == 4 ? 36 + c.step : bounded(int(c.scalar), 0, 127));
    }
    for (unsigned i = 0; i < count; ++i) {
      if (c.parameter == 4) {
        notes[i] = kit_gm_note(state.kit, c.step);
      } else {
        notes[i] = uint8_t(c.parameter == 3 && c.scalar2 > 0 ? bounded(notes[i] + state.transpose, 0, 127)
                                                             : transform_note(notes[i], state));
      }
      if (midi(uint8_t(0x90 | state.midi_channel), notes[i], uint8_t(c.value))) {
        local_midi_[pad][i] = {true, state.midi_channel, notes[i], false};
      }
    }
  }
}

void Engine::command_trigger(const CommandState& c, TrackView& state) {
  if (c.parameter == 4 && state.instrument == Instrument::DrumKit && c.step < 16 && c.scalar >= 0 &&
      c.scalar < 16) {
    Voice* v = trigger(c.track, c.value, -1, nullptr, &state, 0, false, true, -1, c.step);
    kit_midi_[c.track][c.step].hardware = uint8_t(c.scalar);
    if (v) {
      v->received_channel = uint16_t(256 + unsigned(c.scalar));
      v->input_note = c.step;
      if (v->layer_peer) {
        v->layer_peer->received_channel = v->received_channel;
        v->layer_peer->input_note = c.step;
      }
    }
    record_kit_hit(c.track, c.step, c.value);
    return;
  }
  if (c.parameter == 3) {
    if (c.step >= 16 || !(c.scalar >= 0 && c.scalar <= 127)) {
      return;
    }
    if (!(c.scalar2 >= 0 && c.scalar2 < kChordShapes && c.scalar3 >= 0 && c.scalar3 <= 3)) {
      return;
    }
    uint8_t notes[kStepNotes];
    unsigned count = chord_inputs(int(c.scalar), state, notes, unsigned(c.scalar2), unsigned(c.scalar3));
    unsigned audible = chord_voice_limit(state.instrument, state.plaits_model);
    prepare_repeat_input();
    replace_repeat_pad(c.step);
    for (unsigned i = 0; i < count; ++i) {
      record_note(c.track, notes[i], c.value, 256 + c.step, true, c.scalar2 > 0);
      if (state.instrument == Instrument::Chimera ? i + 1 != count : i >= audible) {
        continue;
      }
      Voice* v = trigger(c.track, c.value, notes[i], nullptr, &state, 0, false, true, -1, -1, nullptr, -1,
                         nullptr, nullptr, nullptr, c.scalar2 > 0);
      if (v) {
        for (auto* child = v; child; child = child->layer_peer) {
          child->received_channel = uint16_t(256 + c.step);
          child->oscillator.hold_daisy();
        }
        repeat_pads_[c.step + i * 16] = {true,
                                         c.track,
                                         v->input_note,
                                         uint8_t(c.value),
                                         v->received_channel,
                                         uint8_t(c.pattern < 16 ? c.pattern : runtime_[c.track].pattern),
                                         state.sample_slice};
        repeat_pads_[c.step + i * 16].chromatic = c.scalar2 > 0;
      }
    }
    return;
  }
  if ((c.parameter == 1 || c.parameter == 2) && !(c.scalar >= 0 && c.scalar <= 127)) {
    return;
  }
  if (c.parameter == 2 && c.step >= 16) {
    return;
  }
  if (c.pattern == 254 && !(c.scalar3 >= 0 && c.scalar3 < 64)) {
    return;
  }
  {
    bool held = c.parameter == 1 || c.parameter == 2;
    if (held) {
      prepare_repeat_input();
      if (c.parameter == 2) {
        replace_repeat_pad(c.step);
      }
    }
    Voice* v = trigger(c.track, c.value, held ? int(c.scalar) : -1, nullptr, &state, 0, false, held,
                       c.pattern == 254 ? int(c.scalar3) : -1);
    if (v) {
      for (auto* child = v; child; child = child->layer_peer) {
        if (held) {
          child->oscillator.hold_daisy();
        }
        if (c.parameter == 2) {
          child->received_channel = uint16_t(256 + c.step);
        }
      }
      if (held && c.step < 16) {
        repeat_pads_[c.step] = {true,
                                c.track,
                                v->input_note,
                                uint8_t(c.value),
                                v->received_channel,
                                uint8_t(c.pattern < 16 ? int(c.pattern) : int(runtime_[c.track].pattern)),
                                uint8_t(c.pattern == 254 ? int(c.scalar3) : state.sample_slice)};
      }
      record_note(c.track, v->input_note, c.value, v->received_channel, held);
    }
  }
}

void Engine::command_note_off(const CommandState& c, TrackView& state) {
  if (c.step < 16) {
    release_local_midi(c.step);
    kit_midi_release(c.step);
  }
  if (c.parameter == 4 && c.step < 16 && c.value < 16) {
    for (auto& voice : poly_voices_) {
      if (voice.owner == c.track && voice.voice.kit_pad == c.value &&
          voice.voice.received_channel == uint16_t(256 + c.step)) {
        release_poly(voice);
      }
    }
    return;
  }
  if (c.parameter == 3 && c.step < 16) {
    uint16_t channel = uint16_t(256 + c.step);
    bool retained = false;
    for (unsigned i = 0; i < kStepNotes; ++i) {
      auto& held = repeat_pads_[c.step + i * 16];
      if (held.held && held.track == c.track && held.channel == channel) {
        if (repeat_mode_ && repeat_latch_) {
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
      finish_recorded_channel(c.track, channel);
      release_midi_channel(c.track, channel, false);
    }
    if (runtime_[c.track].pressure_from_pad) {
      bool any = false;
      for (const auto& voice : poly_voices_) {
        if (voice.owner == c.track && !voice.sequenced && !voice.voice.released &&
            voice.voice.received_channel >= 256) {
          any = true;
        }
      }
      const auto& main = voices_[c.track];
      if (main.received_channel >= 256 && main.received_channel != channel && !main.released) {
        any = true;
      }
      if (!any) {
        runtime_[c.track].pressure_from_pad = false;
        if (state.pressure) {
          set_track_parameter(state, 261, 0);
          if (project_->morph_enabled) {
            project_->morph_a[c.track].values[morph_index(261)] =
                project_->morph_b[c.track].values[morph_index(261)] = 0;
          }
          event(EngineEventType::ParameterChanged, c.track,
                c.pattern < 16 ? c.pattern : runtime_[c.track].pattern, 0, 261, 0);
          refresh_parameters(c.track);
        }
      }
    }
    return;
  }
  if (c.parameter == 1 || (c.parameter == 2 && c.step < 16)) {
    unsigned channel = c.parameter == 2 ? 256 + c.step : 65535;
    if (c.step < 16) {
      auto& held = repeat_pads_[c.step];
      if (held.held && held.track == c.track && held.note == c.value && held.channel == channel) {
        if (repeat_mode_ && repeat_latch_) {
          held.down = false;
          return;
        }
        finish_repeat_pad(held);
        held.held = false;
      }
    }
    refresh_repeat_gate();
    finish_recorded_note(c.track, c.value, channel);
    release_note(c.track, uint8_t(c.value), uint16_t(channel));
    if (channel >= 256 && runtime_[c.track].pressure_from_pad) {
      bool any = false;
      for (const auto& held : repeat_pads_) {
        if (held.held && held.track == c.track) {
          any = true;
        }
      }
      if (!any) {
        runtime_[c.track].pressure_from_pad = false;
        if (state.pressure) {
          set_track_parameter(state, 261, 0);
          if (project_->morph_enabled) {
            project_->morph_a[c.track].values[morph_index(261)] =
                project_->morph_b[c.track].values[morph_index(261)] = 0;
          }
          event(EngineEventType::ParameterChanged, c.track,
                c.pattern < 16 ? c.pattern : runtime_[c.track].pattern, 0, 261, 0);
          refresh_parameters(c.track);
        }
      }
    }
  } else if (c.parameter == 0) {
    for (auto& pad : repeat_pads_) {
      if (pad.held && pad.track == c.track) {
        finish_repeat_pad(pad);
        pad.held = false;
      }
    }
    for (auto& pad : repeat_midi_) {
      if (pad.held && pad.track == c.track) {
        finish_repeat_pad(pad);
        pad.held = false;
      }
    }
    refresh_repeat_gate();
    for (auto& held : recorded_held_) {
      if (held.id && held.track == c.track) {
        finish_recorded_note(c.track, held.note, held.channel);
      }
    }
    note_off(c.track);
  }
}

} // namespace groove
