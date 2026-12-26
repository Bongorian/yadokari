#include "performance.h"
namespace groove {
auto Performance::pad(uint8_t hardware, uint8_t tag, uint16_t pressure) -> bool {
  if (transfer_view_.active) return false;
  const bool was_held = hardware < 16 && held_[hardware];
  bool ok = pad_input(hardware, tag, pressure);
  if (hardware < 16) {
    if (ok && !was_held && tag == 0x10) {
      pad_press_context_[hardware] = notes_held_[hardware] ? pad_feedback_context() : 0;
      pad_press_ms_[hardware] = now_ms_;
    }
  }
  return ok;
}
auto Performance::vowel_ready() const -> bool {
  return vowel_voice() || vocoder_ready();
}
auto Performance::vowel_target(unsigned field) const -> uint16_t {
  if (field == 3 && !vowel_voice()) return uint16_t(97 + vocoder_slot_ * 4);
  if (field > 2) return 0;
  if (vowel_voice()) {
    const bool animal = chimera_model(track_const(selected_).chimera) >= 3;
    return engine_target(Instrument::Chimera, field == 2 ? (animal ? ChimeraBreath : ChimeraPressure) : field);
  }
  return field == 2 ? 261 : uint16_t(95 + vocoder_slot_ * 4 + field);
}
auto Performance::vowel_value(unsigned field) const -> float {
  const auto id = vowel_target(field);
  const auto step = playing_ ? position(selected_) : selected_step_;
  float value = editing_parameter(id);
  if (step < kSteps && (playing_ || lock_path()))
    for (const auto& lock : track_const(selected_).steps[step].locks)
      if (lock.enabled && lock.id == id) value = lock.value;
  return value;
}
auto Performance::vowel_pad(unsigned pad, unsigned pressure, bool move) -> bool {
  if (!vowel_ready()) return false;
  const unsigned step = note_recording_ && playing_ ? position(selected_) : selected_step_;
  const bool record = lock_path() || (note_recording_ && playing_);
  if (step >= kSteps || engine_.command_space() < 3 ||
      (note_recording_ && playing_ && project_.clips[selected_].pattern != project_.active_pattern))
    return false;
  float force = float(pressure) / 4095;
  const auto* range = target_descriptor(vowel_target(2));
  if (!range) return false;
  float intensity = range->minimum + force * (range->maximum - range->minimum);
  float values[] = {float(pad % 4) / 3, float(pad / 4) / 3,
                    vowel_voice() ? intensity : float(unsigned(intensity + .5f))};
  unsigned first = move ? 0 : 2;
  if (record) {
    unsigned needed = 0, free = 0;
    const auto& locks = track_const(selected_).steps[step].locks;
    for (const auto& lock : locks) free += !lock.enabled;
    for (unsigned i = first; i < 3; ++i) {
      bool found = false;
      for (const auto& lock : locks) found |= lock.enabled && lock.id == vowel_target(i);
      needed += !found;
    }
    if (needed > free) {
      notify(UiNotice::LocksFull);
      return false;
    }
  }
  EditGroup group(*this);
  for (unsigned i = first; i < 3; ++i) {
    const uint16_t id = vowel_target(i);
    if (!(record ? set_lock(step, id, values[i], kLocks, playing_) : set_parameter(id, values[i])))
      return group.finish(false);
  }
  return group.finish(true);
}
auto Performance::pad_input(uint8_t hardware, uint8_t tag, uint16_t pressure) -> bool {
  if (hardware >= 16 || pressure > 4095) return false;
  if (modal_active() && tag != 0x20 && tag != 0x30) return true;
  bool release = tag == 0x20 || tag == 0x30;
  raw_pressures_[hardware] = pressure;
  bool duplicate = tag == 0x10 && held_[hardware];
  if (release) {
    pressures_[hardware] = 0;
    held_[hardware] = false;
  } else if (tag == 0x10) {
    pressures_[hardware] = pressure;
    held_[hardware] = true;
  } else if ((tag == 0 || tag == 0x40) && held_[hardware])
    pressures_[hardware] = pressure;
  if (duplicate) return true;
  if (release && hardware == held_step_hardware_) held_step_hardware_ = 255;
  unsigned p = mk3::pad_logical(hardware);
  if ((tag == 0x40 || tag == 0) && held_[hardware] && notes_held_[hardware]) {
    const unsigned t = held_tracks_[hardware];
    const uint8_t value = uint8_t(pressure * 127u / 4095);
    if (pressure_source_[t] == hardware + 1 && pressure_sent_[t] == value) return true;
    Command c{CommandType::MidiInput, uint8_t(t), held_notes_[hardware], 0xa0};
    c.scalar = value;
    c.parameter = held_kind_[hardware] == 3 ? uint16_t(0x300 | hardware) : 0x100;
    if (!send(c)) return false;
    pressure_source_[t] = hardware + 1;
    pressure_sent_[t] = value;
    dirty_ = true;
    return true;
  }
  dirty_ = true;
  if (mode_ == UiMode::Settings && settings_page_ == 3 && p >= 8 && !notes_held_[hardware] &&
      pad_role() == ui::PadRole::Settings) {
    if (tag == 0x10) {
      test_pad_ = uint8_t(p);
      test_strike_ = pressure;
      test_pressure_ = 0;
    } else if (test_pad_ == p)
      test_pressure_ = release ? 0 : uint8_t(pressure * 127u / 4095);
    return true;
  }
  if (release && notes_held_[hardware]) {
    pressure_source_[held_tracks_[hardware]] = 0;
    Command c{CommandType::NoteOff, held_tracks_[hardware], hardware, held_notes_[hardware]};
    c.parameter = held_kind_[hardware];
    bool ok = send(c);
    if (ok)
      notes_held_[hardware] = false;
    else
      pending_release_[hardware] = true;
    return ok;
  }
  if (release && hardware == held_stutter_pad_) {
    held_stutter_pad_ = 255;
    bool ok = stutter(false);
    if (!ok) release_stutter_ = true;
    return ok;
  }
  if (release && hardware == held_fill_pad_) {
    held_fill_pad_ = 255;
    bool ok = set_fill(false);
    if (!ok) release_fill_ = true;
    return ok;
  }
  if (release && hardware == held_performance_pad_) {
    held_performance_pad_ = 255;
    if (!performance_fx_latched_) {
      release_performance_fx_ = true;
      retry_releases();
    }
    return true;
  }
  if (keyboard_pinned() && !(controls_[4] & 0x38) && !release) {
    if (tag != 0x10) return true;
    int note = keyboard_note(p);
    return note >= 0 && trigger_held_pad(hardware, pinned_keyboard_, unsigned(note), pressure, 2);
  }
  if (vowel_page() && !notes_held_[hardware] && !(controls_[4] & 0x30)) {
    if (select_held() && tag == 0x10) return select_track(p);
    if (!select_held() && (tag == 0x10 || (!release && held_[hardware])))
      return vowel_pad(p, pressure, tag == 0x10);
    return true;
  }
  if (audio_page() && tag == 0x10 && !(controls_[4] & 0x30)) return select_track(p);
  if (mode_ == UiMode::Song && tag == 0x10) {
    if (!project_.song.length || song_cursor_ >= project_.song.length) return false;
    auto sec = project_.song.sections[song_cursor_];
    if (sec.ticks && shifted()) {
      sec.playing_mask ^= uint16_t(1u << p);
      sec.restart_mask |= uint16_t(1u << p);
    } else
      sec.mute_mask ^= uint16_t(1u << p);
    return song_section_send(song_cursor_, sec);
  }
  if (mode_ == UiMode::Perform && performance_page_ < PerformTools && tag == 0x10 && !(controls_[4] & 0x30)) {
    if (performance_page_ == 4 && live_fx_pad_effect(p, performance_fx_bank_)) {
      PerformanceFx effect = PerformanceFx(live_fx_pad_effect(p, performance_fx_bank_));
      if (shifted() && performance_fx_mode_ == effect && performance_fx_latched_) {
        release_performance_fx_ = true;
        retry_releases();
        return true;
      }
      if (!set_performance_fx(effect, performance_fx_amount_, shifted())) return false;
      held_performance_pad_ = shifted() ? 255 : hardware;
      return true;
    }
    if (p >= 2 && (p <= 11 || (performance_page_ == 4 && p == 12))) return true;
    if (p >= 12) return morph(performance_page_ == 4 ? float(p - 13) / 2 : float(p - 12) / 3);
    if (p == 0) {
      if (release_stutter_ || !stutter(true)) return false;
      held_stutter_pad_ = hardware;
      return true;
    }
    if (p == 1) {
      if (release_fill_ || !set_fill(true)) return false;
      held_fill_pad_ = hardware;
      return true;
    }
  }
  if (tag != 0x10) return true;
  if (controls_[4] & 0x30) {
    if (!audio_page() && audio_lane().kind == TrackKind::Instrument &&
        track_const(selected_).instrument == Instrument::DrumKit) {
      select_kit_pad(p);
      if (controls_[4] & 0x10) {
        Command after{CommandType::SetKitSolo, selected_, 0,
                      uint16_t(track_const(selected_).kit.solo_mask ^ (1u << p))},
            before = after;
        before.value = track_const(selected_).kit.solo_mask;
        return edit(after, before);
      }
      auto pad = track_const(selected_).kit.pads[p];
      pad.muted = !pad.muted;
      return set_kit_pad(p, pad);
    }
    bool solo = (controls_[4] & 0x10) != 0;
    return mute_or_solo(p, solo, !solo && shifted());
  }
  if (mode_ == UiMode::Step && select_held() && track_const(selected_).instrument == Instrument::DrumKit)
    return select_kit_pad(p);
  if (mode_ == UiMode::Sampler && select_held() && track_const(selected_).instrument == Instrument::DrumKit) {
    if (shifted() && sampler_page_ == 2) return swap_kit_pad_sounds(selected_kit_pad_, p);
    return select_kit_pad(p);
  }
  switch (mode_) {
  case UiMode::Project:
    asset_cursor_ = uint8_t((asset_cursor_ / 16) * 16 + p);
    return true;
  case UiMode::Settings:
    if (p >= 7) return false;
    settings_page_ = uint8_t(p);
    settings_cursor_ = 0;
    dirty_ = true;
    return true;
  case UiMode::Chord: {
    int note = keyboard_note(p);
    if (note < 0) return false;
    bool ok = trigger_held_pad(hardware, selected_, note, pressure, 3);
    if (ok && !live_poly_capable(track(selected_).instrument)) notify(UiNotice::ChordLiveMono);
    return ok;
  }
  case UiMode::Keyboard: {
    int note = keyboard_note(p);
    if (note < 0) return false;
    if (step_chord_editor()) return toggle_step_chord(unsigned(60 + note - int(track(selected_).root_note)));
    return trigger_held_pad(hardware, selected_, unsigned(note), pressure, 2);
  }
  case UiMode::Library:
    if (library_catalog_controls()) {
      if (!browser_.previewing) return true;
      return browser_.preview_instrument == Instrument::DrumKit
                 ? trigger_kit_pad(hardware, p, pressure)
                 : trigger_held_pad(hardware, selected_, uint8_t(bounded(48 + int(p), 0, 127)), pressure, 2);
    }
    return false;
  case UiMode::Browser:
    return move_browser(int((browser_.cursor / 16) * 16 + p) - int(browser_.cursor));
  case UiMode::Perform:
    if (vocoder_page()) {
      if (select_held()) return select_track(p);
      const int note = keyboard_note(p);
      return note >= 0 && trigger_held_pad(hardware, selected_, unsigned(note), pressure, 2);
    }
    if (recording_page() && select_held() && track_const(selected_).instrument == Instrument::DrumKit)
      return select_kit_pad(p);
    return performance_page_ >= PerformTools && select_track(p);
  case UiMode::Routing:
    if (routing_fx_page_ && shifted()) {
      selected_step_ = uint8_t(page_ * 16 + p);
      return true;
    }
    return select_track(p);
  case UiMode::Effects:
    if (fx_page_ == 4 && track_const(selected_).instrument == Instrument::DrumKit)
      return trigger_kit_pad(hardware, p, pressure);
    if (controls_[4] & 0x08) return select_track(p);
    return trigger_held_pad(hardware, p, track(p).root_note, pressure, 2);
  case UiMode::Diagnostics:
    return true;
  case UiMode::Sampler:
    if (track_const(selected_).instrument == Instrument::DrumKit) return trigger_kit_pad(hardware, p, pressure);
    if (pending_release_[hardware]) {
      held_[hardware] = false;
      return false;
    }
    if (!set_sample_region((track(selected_).sample_edit.pads[p] %
                            (track(selected_).sample_edit.slice_count ? track(selected_).sample_edit.slice_count
                                                                      : track(selected_).sample_slices)),
                           (track(selected_).sample_edit.slice_count ? track(selected_).sample_edit.slice_count
                                                                     : track(selected_).sample_slices),
                           track(selected_).sample_loop, track(selected_).sample_reverse)) {
      held_[hardware] = false;
      return false;
    }
    return trigger_held_pad(
        hardware, selected_,
        track(selected_).sample_edit.zone_count
            ? track(selected_)
                  .sample_edit
                  .zones[track(selected_).sample_edit.pads[p] % track(selected_).sample_edit.zone_count]
                  .root
            : track(selected_).root_note,
        pressure, 2, int(track(selected_).sample_edit.pads[p]));
  case UiMode::Step:
    if (tracker_view_) follow_display_ = false;
    if (tag == 0x10) held_step_hardware_ = hardware;
    selected_step_ = uint8_t(page_ * 16 + p);
    if (shifted() || (controls_[4] & 0x08)) return true;
    if (track_const(selected_).instrument == Instrument::DrumKit) {
      auto step = track_const(selected_).kit.steps[selected_kit_pad_][selected_step_];
      step.enabled = (controls_[5] & 0x04) ? 0 : !step.enabled;
      return set_kit_step(selected_kit_pad_, selected_step_, step);
    }
    return set_step(selected_step_,
                    (controls_[5] & 0x04) ? false : !track(selected_).steps[selected_step_].enabled);
  case UiMode::Clip:
    if (controls_[4] & 0x08) return select_pattern(p);
    return shifted() ? stop_clip(selected_, launch_quantized_) : launch_clip(selected_, p, launch_quantized_);
  case UiMode::Scene:
    if (scene_panel()) {
      scene_mask_ ^= uint16_t(1u << p);
      dirty_ = true;
      return true;
    }
    scene_slot_ = uint8_t(p);
    if (select_held()) return store_scene(p);
    if (shifted()) return append_chain(p);
    if (playing_ && launch_quantized_ && queued_scene_ == int(p)) {
      if (!send({CommandType::LaunchScene, 0, 2, uint16_t(p)})) return false;
      clear_launches();
      return true;
    }
    return launch_scene(p, launch_quantized_);
  case UiMode::Mixer:
    return mute_or_solo(p, false);
  case UiMode::Modulation:
    if (modulation_page_ == 2 && !shifted()) {
      auto route = project_.macros[macro_index_].routes[macro_route_];
      uint16_t mask = uint16_t(route.tracks ^ (1u << p));
      if (!mask) {
        notify(UiNotice::Failed);
        return false;
      }
      route.tracks = mask;
      return macro_route(macro_index_, macro_route_, route);
    }
    if (modulation_page_ == 1) {
      automation_cell_ = uint8_t((automation_cell_ / 16) * 16 + p);
      dirty_ = true;
      return true;
    }
    if (modulation_page_ == 3 && shifted()) {
      if (p >= 12) return false;
      const auto& t = track_const(selected_);
      uint16_t mask = uint16_t(t.scale_mask ^ (1u << p));
      if (!mask) {
        notify(UiNotice::ScaleRequired);
        return false;
      }
      Command after{CommandType::SetScale, selected_, t.scale_root, mask}, before = after;
      before.value = t.scale_mask;
      return edit(after, before);
    }
    return select_track(p);
  case UiMode::Generate:
    if (gen_page_) {
      gen_cell_ = uint8_t(p);
      selected_step_ = uint8_t(page_ * 16 + p);
      return true;
    }
    return euclidean(p + 1);
  default:
    if (controls_[4] & 0x08) return select_track(p);
    if (mode_ == UiMode::Pad && track_const(selected_).instrument == Instrument::DrumKit)
      return trigger_kit_pad(hardware, p, pressure);
    return trigger_held_pad(hardware, p, track(p).root_note, pressure, 2);
  }
}
auto Performance::trigger_kit_pad(uint8_t hardware, unsigned pad, uint16_t pressure) -> bool {
  if (pad >= 16 || pending_release_[hardware]) return false;
  selected_kit_pad_ = uint8_t(pad);
  refresh_steps();
  dirty_ = true;
  if (shifted()) return true;
  Command c{CommandType::Trigger, selected_, uint8_t(pad), uint16_t(strike_velocity(pressure))};
  c.parameter = 4;
  c.scalar = float(hardware);
  if (!send(c)) return false;
  held_notes_[hardware] = uint8_t(pad);
  held_tracks_[hardware] = selected_;
  pressure_source_[selected_] = 0;
  held_kind_[hardware] = 4;
  notes_held_[hardware] = true;
  return true;
}
// Resolve the same input, inversion and transposition as the trigger.
static Performance::PadPitches pad_pitches(const ConstTrackView& t,int input,bool chord,
                                            unsigned shape,unsigned inversion){
  Performance::PadPitches pitches;
  if(input<0)return pitches;
  uint8_t notes[kStepNotes]{uint8_t(input)};
  const unsigned count=chord?chord_inputs(input,t,notes,shape,inversion):1;
  const unsigned limit=chord_voice_limit(t.instrument,t.plaits_model);
  for(unsigned i=0;i<count;++i){
    if(chord && t.instrument!=Instrument::ExternalMidi &&
       (t.instrument==Instrument::Chimera?i+1!=count:i>=limit))continue;
    pitches.notes[pitches.count++]=chord && shape?uint8_t(bounded(notes[i]+t.transpose,0,127)):transform_note(notes[i],t);
  }
  return pitches;
}

auto Performance::key_pitches(unsigned pad)const -> PadPitches {
  if(pad>=16)return {};
  const auto hardware=mk3::pad_logical(pad);
  if(key_held(hardware))return pressed_pitches_[hardware];
  const auto track=keyboard_track();
  const auto t=track_views_.at(keyboard_pinned()?project_.clips[track].pattern:project_.active_pattern,track);
  return pad_pitches(t,keyboard_note(pad),mode_==UiMode::Chord && !keyboard_pinned(),chord_shape(),chord_inversion());
}

auto Performance::trigger_held_pad(uint8_t hardware, unsigned target, unsigned note, uint16_t pressure,
                                   uint8_t kind, int slice) -> bool {
  if (pending_release_[hardware]) {
    held_[hardware] = false;
    return false;
  }
  Command c{CommandType::Trigger, uint8_t(target), hardware, uint16_t(strike_velocity(pressure))};
  if (keyboard_pinned() && kind == 2) c.pattern = project_.clips[target].pattern;
  c.parameter = kind;
  c.scalar = float(note);
  c.scalar2 = kind == 3 ? float(project_.ui.chord_shape) : 0;
  c.scalar3 = kind == 3 ? float(project_.ui.chord_inversion) : 0;
  if (slice >= 0) {
    c.pattern = 254;
    c.scalar3 = float(slice);
  }
  if (!send(c)) {
    held_[hardware] = false;
    return false;
  }
  // A held pad keeps its note-on voicing until release, even if the
  // player edits the octave, scale, chord or pin during the note.
  const auto pattern=c.pattern<kPatterns?c.pattern:project_.active_pattern;
  pressed_pitches_[hardware]=pad_pitches(track_views_.at(pattern,target),int(note),kind==3,
                                        unsigned(c.scalar2),unsigned(c.scalar3));
  held_notes_[hardware] = uint8_t(note);
  held_tracks_[hardware] = uint8_t(target);
  pressure_source_[target] = 0;
  held_kind_[hardware] = kind;
  notes_held_[hardware] = true;
  return true;
}
auto Performance::retry_releases() -> void {
  if (strip_release_pending_ && !release_strip()) return;
  if (repeat_release_pending_) {
    if (!note_repeat(0, repeat_rate_)) return;
    repeat_release_pending_ = false;
  }
  if (release_stutter_) {
    if (!stutter(false)) return;
    release_stutter_ = false;
  }
  if (release_fill_) {
    if (!set_fill(false)) return;
    release_fill_ = false;
  }
  if (release_performance_fx_) {
    if (!set_performance_fx(PerformanceFx::Off, performance_fx_amount_, false)) return;
    release_performance_fx_ = false;
  }
  if (release_control_all_) {
    Command c{CommandType::SetControlAll, 0, 0, 0};
    if (!send(c)) return;
    release_control_all_ = false;
  }
  for (unsigned i = 0; i < 16; ++i)
    if (pending_release_[i]) {
      Command c{CommandType::NoteOff, held_tracks_[i], uint8_t(i), held_notes_[i]};
      c.parameter = held_kind_[i];
      if (send(c)) {
        pending_release_[i] = false;
        notes_held_[i] = false;
      }
    }
}
} // namespace groove
