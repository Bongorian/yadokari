#include "performance.h"
namespace groove {
auto Performance::pad_role() const -> ui::PadRole {
  using R = ui::PadRole;
  if (modal_active() || transfer_view_.active) return R::Disabled;
  if (keyboard_pinned() && !(controls_[4] & 0x38)) return R::Notes;
  const bool kit = track_const(selected_).instrument == Instrument::DrumKit;
  if (mode_ == UiMode::Song) return R::SongMute; // Song owns pad input before modifiers.
  if (controls_[4] & 0x30) {
    bool kit_target = !audio_page() && audio_lane().kind == TrackKind::Instrument && kit;
    return controls_[4] & 0x10 ? (kit_target ? R::KitSolo : R::Solo) : (kit_target ? R::KitMute : R::Mute);
  }
  if (vowel_page()) return select_held() ? R::TrackSelect : vowel_ready() ? R::Vowels : R::Disabled;
  if (audio_page()) return R::TrackSelect;
  switch (mode_) {
  case UiMode::Step:
    return select_held() && kit ? R::KitSelect : R::Steps;
  case UiMode::Clip:
    return R::Clips;
  case UiMode::Scene:
    return R::Scenes;
  case UiMode::Keyboard:
    return step_chord_editor() ? R::StepChord : R::Notes;
  case UiMode::Chord:
    return R::Chords;
  case UiMode::Library:
    return browser_.preview_instrument == Instrument::DrumKit ? R::Kit : R::Notes;
  case UiMode::Browser:
    return R::Files;
  case UiMode::Project:
    return R::Assets;
  case UiMode::Settings:
    return R::Settings;
  case UiMode::Diagnostics:
    return R::Disabled;
  case UiMode::Sampler:
    return kit ? (select_held() ? R::KitSelect : R::Kit) : R::Slices;
  case UiMode::Mixer:
    return R::Mute;
  case UiMode::Routing:
    return routing_fx_page_ && shifted() ? R::Steps : R::TrackSelect;
  case UiMode::Generate:
    return gen_page_ ? R::Cells : R::Generate;
  case UiMode::Perform:
    if (vocoder_page() && !select_held()) return R::Notes;
    if (recording_page() && select_held() && kit) return R::KitSelect;
    return performance_page_ >= PerformTools ? R::TrackSelect : R::LiveFx;
  case UiMode::Modulation:
    if (modulation_page_ == 1) return R::Cells;
    if (modulation_page_ == 2 && !shifted()) return R::Routes;
    if (modulation_page_ == 3 && shifted()) return R::Scale;
    return R::TrackSelect;
  case UiMode::Effects:
    if (fx_page_ == 4 && kit) return R::Kit;
    break;
  default:
    break;
  }
  if (select_held()) return R::TrackSelect;
  return mode_ == UiMode::Pad && kit ? R::Kit : R::Tracks;
}
auto Performance::pad_feedback_context() const -> uint64_t {
  const auto role = pad_role();
  uint64_t key = uint64_t(generation_) + 1;
  key = key * 37 + unsigned(role);
  if (keyboard_pinned() && role == ui::PadRole::Notes)
    return (key * 37 + pinned_keyboard_) * 37 + project_.clips[pinned_keyboard_].pattern;
  key = key * 37 + unsigned(mode_);
  if (role == ui::PadRole::Kit || role == ui::PadRole::Slices || role == ui::PadRole::Notes ||
      role == ui::PadRole::Chords) {
    key = key * 37 + selected_;
    key = key * 131 + track_const(selected_).root_note;
    key = key * 37 + project_.active_pattern;
  }
  return key;
}
auto Performance::pad_color_object(unsigned n) const -> ui::PadGround {
  using R = ui::PadRole;
  if (keyboard_pinned() && pad_role() == R::Notes) return {ui::track_engine_kind(project_, pinned_keyboard_)};
  if (library_catalog_controls() && browser_.previewing) return {ui::engine_kind(browser_.preview_instrument)};
  switch (pad_role()) {
  case R::Tracks:
  case R::TrackSelect:
  case R::Mute:
  case R::Solo:
  case R::SongMute:
  case R::Routes:
    return {ui::track_engine_kind(project_, n)};
  case R::Steps:
  case R::Notes:
  case R::Chords:
  case R::StepChord:
  case R::Kit:
  case R::KitSelect:
  case R::KitMute:
  case R::KitSolo:
  case R::Slices:
  case R::Clips:
  case R::Scenes:
  case R::Scale:
    return {ui::track_engine_kind(project_, selected_)};
  default:
    return ui::PadPalette::neutral;
  }
}
auto Performance::pad_feedback(unsigned n) const -> ui::LedState {
  using S = ui::LedState;
  using R = ui::PadRole;
  if (n >= 16) return S::Off;
  const auto role = pad_role();
  const auto& t = track_const(selected_);
  S state = S::Idle;
  if (library_catalog_controls() && !keyboard_pinned()) {
    if (!browser_.previewing) return S::Off;
    if (browser_.preview_instrument == Instrument::DrumKit)
      return browser_.preview_kit_mask & (1u << n) ? S::Assigned : S::Off;
    return S::Assigned;
  }
  switch (role) {
  case R::Disabled:
    return S::Off;
  case R::Steps: {
    unsigned step = page_ * 16 + n;
    bool kit = t.instrument == Instrument::DrumKit;
    bool enabled =
        kit ? t.kit.steps[selected_kit_pad_][step].enabled : (t.steps[step].enabled || t.steps[step].lock_only);
    state = enabled ? S::Assigned : S::Idle;
    if (step == selected_step_) state = S::Editing;
    if (playing_ && project_.clips[selected_].playing &&
        project_.active_pattern == project_.clips[selected_].pattern && step == positions_[selected_])
      state = S::Playing;
    break;
  }
  case R::Files: {
    unsigned entry = (browser_.cursor / 16) * 16 + n;
    state = entry < browser_.count ? S::Assigned : S::Off;
    if (entry < browser_.count && entry == browser_.cursor) state = S::Selected;
    break;
  }
  case R::Assets: {
    unsigned asset = (asset_cursor_ / 16) * 16 + n;
    state = project_.assets[asset].path[0] ? S::Assigned : S::Idle;
    if (asset == asset_cursor_) state = S::Selected;
    break;
  }
  case R::Settings:
    if (n < 7)
      state = n == settings_page_ ? S::Selected : S::Assigned;
    else if (n >= 8 && settings_page_ == 3)
      state = held_[mk3::pad_logical(n)] ? S::Triggered : S::Assigned;
    else
      state = S::Off;
    break;
  case R::Cells: {
    unsigned cell = mode_ == UiMode::Generate ? gen_cell_ : automation_cell_ % 16;
    state =
        mode_ == UiMode::Generate || (automation_cell_ / 16) * 16 + n < t.automation[automation_lane_].length
            ? S::Assigned
            : S::Idle;
    if (n == cell) state = S::Selected;
    break;
  }
  case R::Generate:
    state = S::Assigned;
    break;
  case R::Routes:
    state = project_.macros[macro_index_].routes[macro_route_].tracks & (1u << n) ? S::Selected : S::Idle;
    break;
  case R::Scale:
    state = n < 12 && (t.scale_mask & (1u << n)) ? S::Selected : S::Idle;
    break;
  case R::StepChord: {
    int key = keyboard_note(n);
    if (key < 0) {
      state = S::Off;
      break;
    }
    unsigned note = 60 + key - t.root_note;
    const auto& step = t.steps[selected_step_];
    bool on = step.enabled && step.note == note;
    for (auto chord : step.chord) on |= step.enabled && chord == note;
    state = on ? S::Editing : keyboard_pad_state(n);
    break;
  }
  case R::Notes:
  case R::Chords: {
    state = keyboard_pad_state(n);
    break;
  }
  case R::Kit:
  case R::KitSelect:
    state = t.kit.pads[n].sample[0] < kSampleAssets || t.kit.pads[n].sample[1] < kSampleAssets ? S::Assigned
                                                                                               : S::Idle;
    if (n == selected_kit_pad_) state = S::Selected;
    if (t.kit.pads[n].muted || (t.kit.solo_mask && !(t.kit.solo_mask & (1u << n)))) state = S::Muted;
    break;
  case R::Slices: {
    unsigned count = t.sample_edit.slice_count ? t.sample_edit.slice_count : t.sample_slices;
    if (!count) count = 1;
    state = project_.assets[t.sample_slot].path[0] ? S::Assigned : S::Idle;
    if (t.sample_edit.pads[n] % count == t.sample_slice % count) state = S::Selected;
    break;
  }
  case R::Clips:
    state = S::Assigned;
    if (project_.active_pattern == n) state = S::Selected;
    if (project_.clips[selected_].pattern == n && playing_ && project_.clips[selected_].playing)
      state = S::Playing;
    if (pending_[selected_] == int(n) || (pending_stop(selected_) && project_.clips[selected_].pattern == n))
      state = S::Queued;
    break;
  case R::Scenes:
    if (scene_panel()) {
      state = (scene_mask_ & (1u << n))                              ? S::Selected
              : (project_.scene_banks[scene_slot_].mask & (1u << n)) ? S::Assigned
                                                                     : S::Off;
      break;
    }
    state = n == scene_slot_ ? S::Selected : S::Assigned;
    if (project_.active_scene == n && scene_matches_live(n) && playing_) state = S::Playing;
    if (queued_scene_ == int(n)) state = S::Queued;
    break;
  case R::Mute:
    state = audible_muted(n) ? S::Muted : S::Assigned;
    break;
  case R::KitMute:
    state = t.kit.pads[n].muted ? S::Muted : S::Assigned;
    break;
  case R::Solo:
    state = track_solo(project_, n) ? S::Selected : S::Idle;
    break;
  case R::KitSolo:
    state = t.kit.solo_mask & (1u << n) ? S::Selected : S::Idle;
    break;
  case R::SongMute:
    if (song_cursor_ < project_.song.length) {
      const auto& section = project_.song.sections[song_cursor_];
      bool on =
          section.ticks && shifted() ? section.playing_mask & (1u << n) : !(section.mute_mask & (1u << n));
      state = on ? S::Assigned : S::Muted;
    }
    break;
  case R::Vowels:
    state = n == unsigned(ui::clamp01(vowel_value(0)) * 3 + .5f) +
                        4 * unsigned(ui::clamp01(vowel_value(1)) * 3 + .5f)
                ? S::Selected
                : S::Assigned;
    break;
  case R::LiveFx: {
    unsigned effect = performance_page_ == PerformLiveFx ? live_fx_pad_effect(n, performance_fx_bank_) : 0;
    bool morph = n >= (performance_page_ == 4 ? 13u : 12u);
    state = n < 2 || effect || morph ? S::Assigned : S::Off;
    if ((n == 0 && stutter_active_) || (n == 1 && fill_active_)) state = S::PerformanceActive;
    if (effect && visual_.performance_fx_mode == effect)
      state = visual_.performance_fx_pending ? S::Queued : S::PerformanceActive;
    if (effect && performance_fx_mode_ == PerformanceFx(effect) &&
        visual_.performance_fx_mode != unsigned(performance_fx_mode_))
      state = S::Queued;
    if (morph) {
      float target = performance_page_ == 4 ? float(n - 13) / 2 : float(n - 12) / 3;
      if (fabsf(morph_position() - target) < 0.01f) state = S::Selected;
    }
    break;
  }
  case R::Tracks:
  case R::TrackSelect:
    state = (project_.audio[n].kind == TrackKind::Instrument ? track_const(n).instrument != Instrument::Empty
                                                             : true)
                ? S::Assigned
                : S::Idle;
    if (n == selected_) state = S::Selected;
    if (audible_muted(n)) state = S::Muted;
    break;
  }
  ui::LedIntent intent{state, ui::PadPalette::ready};
  const unsigned hardware = mk3::pad_logical(n);
  const bool live =
      role == R::Tracks || role == R::Kit || role == R::Notes || role == R::Chords || role == R::Slices;
  if (live && pad_press_context_[hardware] == pad_feedback_context() &&
      ((held_[hardware] && notes_held_[hardware]) ||
       (settings_.motion == ui::Motion::Full && now_ms_ >= pad_press_ms_[hardware] &&
        now_ms_ - pad_press_ms_[hardware] < ui::PadPalette::trigger_ms)))
    ui::LedStateEngine::overlay(intent, S::Triggered);
  // Note events identify tracks, not individual Kit hits/grains. Never map
  // a track's activity onto an unrelated kit pad, file, slice or cell.
  if (role == R::Tracks && settings_.motion == ui::Motion::Full && trigger_seen_[n] &&
      now_ms_ >= trigger_ms_[n] && now_ms_ - trigger_ms_[n] < ui::PadPalette::trigger_ms)
    ui::LedStateEngine::overlay(intent, S::Triggered);
  if (role == R::Tracks || role == R::TrackSelect) ui::LedStateEngine::overlay(intent, recording_track_led(n));
  if ((role == R::Kit || role == R::KitSelect) && (live_recording_ || recording_request_pending())) {
    const auto target = recording_target();
    if (target.track == selected_ && target.kit_pad == n)
      ui::LedStateEngine::overlay(intent, recording_led_state());
  }
  if ((role == R::Tracks || role == R::TrackSelect) && visual_.voice_notice.issue != VoiceIssue::None &&
      visual_.voice_notice.track == n && recording_track_led(n) == S::Off)
    ui::LedStateEngine::overlay(intent, S::Warning);
  return intent.state;
}
auto Performance::led_frame(ui::LedFrame& out) const -> void {
  for (auto& v : out.buttons) {
    v = 0;
  }
  for (auto& v : out.button_rgb) {
    v = 0;
  }
  for (auto& v : out.pad_rgb) {
    v = 0;
  }
  for (auto& v : out.strip_rgb) {
    v = 0;
  }
  if (transfer_view_.active) {
    for (auto& v : out.pads) v = 0;
    for (auto& v : out.pad_state) v = ui::LedState::Off;
    for (auto& v : out.strip) v = 0;
    for (auto& v : out.strip_level) v = 0;
    out.buttons[19] = uint8_t(unsigned(ui::LedStateEngine::mono(true)) * device_.led / 3);
    out.buttons[17] = out.buttons[19];
    if (!transfer_view_.usb) out.buttons[12 + transfer_view_.transport_key()] = out.buttons[19];
    if (!transfer_view_.started && !transfer_view_.failed) out.buttons[16] = out.buttons[19];
    return;
  }
  for (auto& v : out.strip_level) v = 0;
  const auto& selected = track_const(selected_);
  float beat = visual_.beat;
  for (unsigned hardware = 0; hardware < 16; ++hardware) {
    out.pad_state[hardware] = pad_feedback(mk3::pad_logical(hardware));
    const auto& theme = ui::Theme::by_index(settings_.theme);
    unsigned logical = mk3::pad_logical(hardware);
    out.pads[hardware] = ui::PadPalette::encode(out.pad_state[hardware], now_ms_, settings_.motion, theme,
                                                pad_color_object(logical));
  }
  base_button_leds(out.buttons);
  out.buttons[6] = ui::LedStateEngine::mono(axes_.history.can_back());
  out.buttons[7] = ui::LedStateEngine::mono(axes_.history.can_forward());
  if (playing_)
    out.buttons[41] = ui::LedStateEngine::mono(true, settings_.motion == ui::Motion::Full && beat > 0.18f);
  out.buttons[27] = ui::LedStateEngine::mono(mode_ == UiMode::Perform || stutter_active_ || control_all_);
  out.buttons[22] = ui::LedStateEngine::mono(repeat_mode_ != 0);
  out.buttons[11] = ui::LedStateEngine::mono(mode_ == UiMode::Perform && performance_page_ == 1);
  out.buttons[9] = ui::LedStateEngine::mono(mode_ == UiMode::Settings);
  out.buttons[4] = ui::LedStateEngine::mono(mode_ == UiMode::Library);
  out.buttons[8] = ui::LedStateEngine::mono(mode_ == UiMode::Browser || mode_ == UiMode::Project);
  out.buttons[2] = ui::LedStateEngine::mono(mode_ == UiMode::Song);
  out.buttons[10] = ui::LedStateEngine::mono(mode_ == UiMode::Modulation);
  for (unsigned g = 0; g < 8; ++g) {
    unsigned t = track_bank_ * 8 + g;
    bool group = mode_ == UiMode::Routing && routing_fx_page_;
    out.buttons[29 + g] = ui::LedStateEngine::shortcut(
        ui::Theme::by_index(settings_.theme), group ? false : track_bank_ != 0,
        group ? g == group_cursor_ : t == selected_, !group && audible_muted(t),
        group ? ui::LedState::Off : recording_track_led(t), beat, now_ms_, settings_.motion, device_.led);
  }
  out.buttons[42] = ui::LedStateEngine::mono_state(recording_led_state(), beat, now_ms_, settings_.motion);
  out.buttons[24] = ui::LedStateEngine::mono(lock_point_ || reload_point_);
  out.buttons[45] = ui::LedStateEngine::mono(fixed_velocity_);
  out.buttons[55] = ui::LedStateEngine::mono(controls_[4] & 0x08);
  out.buttons[39] = ui::LedStateEngine::mono(project_.ui.metronome);
  out.buttons[40] = ui::LedStateEngine::mono(follow_display_);
  out.buttons[52] = ui::LedStateEngine::mono(
      !modal_active() && (shifted() ? history_cursor_ < history_size_ : history_cursor_ > 0));
  out.buttons[25] = ui::LedStateEngine::mono(axes_.strip_mode == StripMode::Pitch);
  out.buttons[26] = ui::LedStateEngine::mono(axes_.strip_mode == StripMode::Mod);
  out.buttons[28] = ui::LedStateEngine::mono(axes_.strip_mode == StripMode::Notes);
  out.buttons[37] = ui::LedStateEngine::mono(true, !(controls_[5] & 0x02));
  out.buttons[38] = ui::LedStateEngine::mono((controls_[5] & 0x04) != 0);
  out.buttons[54] = ui::LedStateEngine::mono(true, !(controls_[4] & 0x04));
  out.buttons[20] = ui::LedStateEngine::mono(main_encoder_mode_ == 1);
  out.buttons[21] = ui::LedStateEngine::mono(main_encoder_mode_ == 2);
  out.buttons[23] = ui::LedStateEngine::mono(main_encoder_mode_ == 3);
  out.buttons[58] =
      encoder_direction_available(0x04)
          ? mk3::indexed(ui::LedStateEngine::token_hue(ui::Theme::by_index(settings_.theme).accent,
                                                       ui::Theme::by_index(settings_.theme)),
                         2)
          : 0;
  out.buttons[59] =
      encoder_direction_available(0x20)
          ? mk3::indexed(ui::LedStateEngine::token_hue(ui::Theme::by_index(settings_.theme).accent,
                                                       ui::Theme::by_index(settings_.theme)),
                         2)
          : 0;
  out.buttons[60] =
      encoder_direction_available(0x08)
          ? mk3::indexed(ui::LedStateEngine::token_hue(ui::Theme::by_index(settings_.theme).accent,
                                                       ui::Theme::by_index(settings_.theme)),
                         2)
          : 0;
  out.buttons[61] =
      encoder_direction_available(0x10)
          ? mk3::indexed(ui::LedStateEngine::token_hue(ui::Theme::by_index(settings_.theme).accent,
                                                       ui::Theme::by_index(settings_.theme)),
                         2)
          : 0;
  if (warning())
    out.buttons[43] = ui::LedStateEngine::mono_state(ui::LedState::Warning, beat, now_ms_, settings_.motion);
  if (scene_panel()) {
    if (visual_.blend_scene < kScenes) {
      unsigned cursor = unsigned(ui::clamp01(visual_.blend_amount) * 24 + .5f);
      for (unsigned i = 0; i <= cursor; ++i) out.strip_level[i] = uint8_t(i == cursor ? 3 : 1);
    }
  } else if (mode_ == UiMode::Perform && now_ms_ < strip_interaction_until_ms_) {
    float amount = performance_fx_mode_ != PerformanceFx::Off ? performance_fx_amount_
                   : performance_page_ == 3                   ? float(selected.mutation.amount) / 100
                   : control_all_                             ? control_all_position_
                                                              : morph_position();
    unsigned cursor = unsigned(ui::clamp01(amount) * 24 + 0.5f);
    for (unsigned i = 0; i < 25; ++i) out.strip_level[i] = uint8_t(i == cursor ? 3 : i < cursor ? 1 : 0);
  } else {
    // The 25 physical LEDs are one continuous bar. Extrapolate the 20 Hz
    // audio snapshot to the current UI tick so fast tempos never skip LEDs.
    float phase = 0;
    if (settings_.motion != ui::Motion::Off && playing_ && visual_.playing) {
      uint64_t elapsed = now_ms_ >= visual_received_ms_ ? now_ms_ - visual_received_ms_ : 0;
      if (elapsed > 100) elapsed = 100;
      if (settings_.motion == ui::Motion::Reduced) elapsed = 0;
      phase = visual_.bar_phase + float(elapsed) * float(project_.tempo) / 240000.0f;
      phase -= float(unsigned(phase));
    }
    if (settings_.motion == ui::Motion::Reduced) phase = float(unsigned(phase * 4)) / 4;
    unsigned head = unsigned(phase * 25.0f) % 25;
    out.strip_level[head] = 3;
    if (playing_ && settings_.motion == ui::Motion::Full) {
      out.strip_level[(head + 24) % 25] = 2;
      out.strip_level[(head + 23) % 25] = 1;
      out.strip_level[(head + 22) % 25] = 1;
    }
  }
  for (unsigned i = 0; i < 25; ++i)
    out.strip[i] = settings_.strip == ui::StripProfile::Uncalibrated ? 0
                   : !out.strip_level[i]                             ? 0
                   : settings_.strip == ui::StripProfile::PaletteHypothesis
                       ? mk3::indexed(ui::LedStateEngine::token_hue(ui::Theme::by_index(settings_.theme).mod,
                                                                    ui::Theme::by_index(settings_.theme)),
                                      out.strip_level[i])
                       : ui::LedStateEngine::mono(true, out.strip_level[i] < 3);
  if (mode_ == UiMode::Diagnostics && diagnostic_test_ == 1) {
    const unsigned phase = settings_.motion == ui::Motion::Off ? 0 : unsigned(now_ms_ / 500);
    for (unsigned i = 0; i < 16; ++i) out.pads[i] = mk3::indexed((phase + i) % 16 + 1, 2);
    for (unsigned i = 0; i < 62; ++i) {
      const bool on = (phase + i) % 2 == 0;
      const bool indexed = (i >= 29 && i <= 36) || i >= 58;
      out.buttons[i] = on && indexed ? mk3::indexed(17, device_.led) : ui::LedStateEngine::mono(on);
    }
  }
  if (device_.led < 3) {
    const auto& theme = ui::Theme::by_index(settings_.theme);
    for (unsigned i = 0; i < 16; ++i)
      out.pads[i] = ui::PadPalette::dim(out.pads[i], out.pad_state[i], device_.led, theme);
    for (unsigned i = 0; i < 58; ++i)
      if ((i < 29 || i > 36) && out.buttons[i])
        out.buttons[i] = uint8_t(unsigned(out.buttons[i]) * device_.led / 3);
    for (unsigned i = 58; i < 62; ++i) {
      unsigned level = out.buttons[i] & 3;
      if (level > device_.led) out.buttons[i] = uint8_t((out.buttons[i] & ~3u) | device_.led);
    }
    for (unsigned i = 0; i < 25; ++i) {
      if (out.strip_level[i] > device_.led) out.strip_level[i] = device_.led;
      if (out.strip[i])
        out.strip[i] =
            settings_.strip == ui::StripProfile::PaletteHypothesis
                ? mk3::indexed(ui::LedStateEngine::token_hue(ui::Theme::by_index(settings_.theme).mod,
                                                             ui::Theme::by_index(settings_.theme)),
                               out.strip_level[i])
                : uint8_t(unsigned(out.strip[i]) * device_.led / 3);
    }
  }
  const auto& tokens = ui::Theme::by_index(settings_.theme);
  for (unsigned i = 0; i < 16; ++i) out.pad_rgb[i] = ui::LedStateEngine::preview(out.pads[i], tokens);
  for (unsigned i = 0; i < 62; ++i)
    if (out.buttons[i]) {
      uint32_t color = i == 42                ? tokens.danger
                       : i == 41              ? tokens.motion
                       : i == 43 && warning() ? tokens.warn
                                              : tokens.accent;
      if (i >= 29 && i <= 36) {
        unsigned track = track_bank_ * 8 + i - 29;
        bool group = mode_ == UiMode::Routing && routing_fx_page_;
        color = (!group && audible_muted(track))                         ? tokens.dim
                : (group ? i - 29 == group_cursor_ : track == selected_) ? tokens.accent
                                                                         : tokens.secondary;
        if ((group ? ui::LedState::Off : recording_track_led(track)) != ui::LedState::Off)
          color = tokens.danger;
      }
      out.button_rgb[i] = color;
    }
  for (unsigned i = 0; i < 25; ++i)
    if (out.strip_level[i]) out.strip_rgb[i] = tokens.mod;
}
} // namespace groove
