#include "performance.h"
namespace groove {
auto Performance::edit(Command after, Command before) -> bool {
  if (after.pattern >= kPatterns)
    after.pattern = project_.audio[after.track].kind == TrackKind::Instrument ? project_.active_pattern : 0;
  if (before.pattern >= kPatterns) before.pattern = after.pattern;
  Instrument next = track_const(after.track).instrument;
  if (after.type == CommandType::SetInstrument)
    next = Instrument(after.value);
  else if (after.type == CommandType::SetSample)
    next = after.step == unsigned(Instrument::Wavetable)  ? Instrument::Wavetable
           : after.step == unsigned(Instrument::Granular) ? Instrument::Granular
                                                          : Instrument::Sampler;
  else if (after.type == CommandType::RestoreSampleAssignment)
    next = Instrument(after.step);
  else if (after.type == CommandType::ApplySound)
    next = after.sound().instrument;
  TrackHistory* old_state = nullptr;
  TrackHistory* new_state = nullptr;
  if (next != track_const(after.track).instrument) {
    old_state = alloc_new<TrackHistory>(track_views_.at(after.pattern, after.track));
    new_state = old_state ? alloc_new<TrackHistory>(*old_state) : nullptr;
    if (!old_state || !new_state) {
      delete old_state;
      delete new_state;
      return memory_refused();
    }
    capture_track_morph(old_state->morph, project_, after.track);
  }
  if (!send(after)) {
    delete old_state;
    delete new_state;
    return false;
  }
  mirror(after);
  if (old_state) {
    new_state->assign(track_views_.at(after.pattern, after.track));
    capture_track_morph(new_state->morph, project_, after.track);
    Command history{CommandType::ApplyPattern, after.track, 0, after.pattern};
    history.parameter = uint16_t(1u << after.track);
    history.frames = after.type == CommandType::SetSample ? 1 : 0;
    push_history(history, history, nullptr, nullptr, old_state, new_state);
  } else
    push_history(before, after);
  return true;
}
auto Performance::dispose(History& h) -> void {
  delete h.mix;
  h.mix = nullptr;
  if (h.block) {
    h.block->release();
    h.block = nullptr;
  }
  delete h.pattern_before;
  delete h.pattern_after;
  delete h.track_before;
  delete h.track_after;
  h.track_before = h.track_after = nullptr;
  h.pattern_before = h.pattern_after = nullptr;
  h.before = Command{};
  h.after = Command{};
}
auto Performance::install_single_track(unsigned pattern, unsigned t, const TrackState& state,
                                       bool rebound) -> void {
  auto target = track_views_.at(pattern, t);
  if (target.instrument != state.instrument || target.sample_slot != state.sample_slot || rebound)
    ++assignment_revision_[t];
  bool changed = target.instrument != state.instrument;
  target = state;
  if (changed) reset_track_morph(project_, t);
  clear_record_ids(pattern, uint16_t(1u << t));
}
auto Performance::remember_rotation(unsigned pattern, unsigned track, uint32_t from, uint32_t to,
                                    unsigned length, int direction) -> void {
  rotation_revisions_[rotation_cursor_] = {
      from, to, uint16_t(length), uint8_t(pattern), uint8_t(track), int8_t(direction)};
  rotation_cursor_ = (rotation_cursor_ + 1) % 128;
  for (auto& r : record_ids_)
    if (r.id && r.pattern == pattern && r.track == track) {
      if (r.step >= length) {
        r.id = 0;
        notify(UiNotice::RecordLost);
      } else
        r.step = uint8_t(direction > 0 ? (r.step + 1) % length : (r.step + length - 1) % length);
    }
}
auto Performance::mirror(const Command& c) -> void {
  if (c.type == CommandType::SetStep || c.type == CommandType::SetStepNote ||
      c.type == CommandType::SetStepChord || c.type == CommandType::SetGate ||
      c.type == CommandType::SetRecordedStep)
    forget_record(c.pattern, c.track, c.step);
  auto t = track_views_.at(c.pattern, c.track);
  const Instrument old_instrument = t.instrument;
  const uint8_t old_slot = t.sample_slot;
  switch (c.type) {
  case CommandType::SetSample:
    if (c.parameter == 1) project_.assets[c.value].metadata = c.metadata;
    if (c.step == unsigned(Instrument::Wavetable)) {
      t.wavetable.values[WavetableTable] = float(kWavetableFirstAsset + c.value);
      break;
    }
    t.sample_slot = uint8_t(c.value);
    {
      auto next = c.step == unsigned(Instrument::Granular) ? Instrument::Granular : Instrument::Sampler;
      if (t.instrument != next) {
        t.mod_routes.count = 0;
        t.definition_cookie = 0;
        t.preset_name[0] = 0;
        t.preset_identity = {};
        t.preset_slot = kNoPreset;
        t.preset_fx = {};
        t.output_trim = 1;
      }
      t.instrument = next;
    }
    break;
  case CommandType::RestoreSampleAssignment:
    t.sample_slot = uint8_t(c.value);
    t.instrument = Instrument(c.step);
    if (c.track == selected_ && c.pattern == project_.active_pattern) instrument_view_ = 0;
    break;
  case CommandType::SetAutomation:
    t.automation[c.step] = c.automation;
    break;
  case CommandType::SetNrpnConfig:
    t.nrpn[c.step].number = c.parameter;
    t.nrpn[c.step].enabled = c.value != 0;
    t.nrpn[c.step].registered = c.scalar == 1;
    break;
  case CommandType::SetMacroValue:
    project_.macros[c.step].value = c.scalar;
    project_.macros[c.step].active = c.value != 0;
    break;
  case CommandType::SetMacroRoute:
    project_.macros[c.step].routes[c.value] = c.route;
    break;
  case CommandType::SetSongFlag:
    if (c.step) {
      project_.song.enabled = c.value != 0;
      if (!c.value) arrangement_ui_active_ = false;
    } else
      project_.song.loop = c.value != 0;
    break;
  case CommandType::SetChain:
    project_.chain = c.chain;
    break;
  case CommandType::SetScene:
    if (c.step == 1)
      project_.scene_banks[c.value].set(c.track, c.parameter != 0, c.scene_tone);
    else if (!c.step)
      project_.scenes[c.value] = c.scene;
    break;
  case CommandType::SetSong:
    project_.song = c.song_state;
    if (song_cursor_ >= song_display_count())
      song_cursor_ = uint8_t(song_display_count() ? song_display_count() - 1 : 0);
    if (!c.song_state.enabled) arrangement_ui_active_ = false;
    break;
  case CommandType::SetSongSection:
    project_.song.sections[c.value] = c.song_section;
    break;
  case CommandType::SetSoundOverride:
    t.sound_override = c.value;
    break;
  case CommandType::SetSound:
    install_pool_definition(project_, c.value, c.sound());
    break;
  case CommandType::RegisterPreset:
    project_.sounds[c.value] = c.sound();
    t.preset_identity = c.sound().identity;
    t.preset_slot = c.value;
    t.preset_fx = c.sound().fx;
    t.output_trim = c.sound().output_trim;
    copy_track_field(t.preset_name, c.sound().preset_name);
    twin_registered(project_, c.track, c.value);
    break;
  case CommandType::ApplySound:
    mount_sound(t, c.sound());
    t.preset_slot = preset_slot_for(project_, c.sound().identity);
    instrument_view_ = 0;
    break;
  case CommandType::SetMidiProgram:
    t.midi_program = uint8_t(c.value);
    break;
  case CommandType::SetMidiInputRoute:
    project_.midi_input_route[c.step] = uint8_t(c.value);
    break;
  case CommandType::SetMidiChannel:
    t.midi_channel = uint8_t(c.value);
    break;
  case CommandType::SetTranspose:
    t.transpose = int8_t(c.scalar);
    break;
  case CommandType::SetVelocityScale:
    t.velocity_scale = c.scalar;
    break;
  case CommandType::SetScale:
    t.scale_mask = c.value;
    t.scale_root = c.step;
    break;
  case CommandType::SetExternalClock:
    project_.midi_clock_slave = c.value != 0;
    break;
  case CommandType::SetTempo:
    project_.tempo = c.value;
    break;
  case CommandType::SetSwing:
    project_.patterns[c.pattern].swing = uint8_t(c.value);
    break;
  case CommandType::SetNoteInputQuantize:
    project_.ui.note_quantized = c.value != 0;
    break;
  case CommandType::SetNoteReplace:
    project_.ui.note_replace = c.value != 0;
    break;
  case CommandType::SetClickSettings:
    project_.ui.metronome = c.value & 1;
    project_.ui.count_in = c.value & 2;
    project_.ui.click_main = c.value & 4;
    break;
  case CommandType::SetStepNote:
    t.steps[c.step].note = uint8_t(c.value);
    break;
  case CommandType::SetRecordedStep:
    t.steps[c.step] = c.recorded_step;
    break;
  case CommandType::SetStepChord:
    t.steps[c.step].chord[c.parameter] = uint8_t(c.value);
    break;
  case CommandType::SetGrooveSnapshot:
    t.groove = c.groove;
    break;
  case CommandType::SetAdvanced:
    set_advanced(t, AdvancedGroup(c.parameter), c.value, int(c.scalar), c.step);
    break;
  case CommandType::SetClipFollow:
    t.clip_follow = c.clip_follow;
    break;
  case CommandType::SetFollow:
    project_.chain.mode = FollowMode(c.value);
    project_.chain.probability = c.step;
    break;
  case CommandType::SetSpeed:
    t.speed_num = uint8_t(c.value);
    t.speed_den = c.step;
    break;
  case CommandType::SetStepAttributes:
    t.steps[c.step].attributes = uint8_t(c.value);
    break;
  case CommandType::SetStep:
    t.steps[c.step].enabled = c.value != 0;
    break;
  case CommandType::SetKitPad:
    if (c.step < 16) {
      const auto prior = t.kit.pads[c.step];
      t.kit.pads[c.step] = c.kit_pad;
      if (prior.sample[0] != c.kit_pad.sample[0] || prior.sample[1] != c.kit_pad.sample[1])
        ++assignment_revision_[c.track];
      if (c.parameter == 1 && c.value < kSampleAssets) project_.assets[c.value].metadata = c.metadata;
    }
    break;
  case CommandType::SetKitStep:
    if (c.parameter < 16) t.kit.steps[c.parameter][c.step] = c.kit_step;
    break;
  case CommandType::SetKitSolo:
    t.kit.solo_mask = c.value;
    break;
  case CommandType::SetSampleRegion:
    t.sample_slice = c.step;
    t.sample_slices = uint8_t(c.value);
    t.sample_loop = c.parameter & 1;
    t.sample_reverse = c.parameter & 2;
    if (t.sample_loop)
      t.sample_edit.mode = SampleMode::Loop;
    else if (t.sample_edit.mode == SampleMode::Loop)
      t.sample_edit.mode = SampleMode::OneShot;
    break;
  case CommandType::SetSoundLock:
    t.steps[c.step].sound = c.value;
    break;
  case CommandType::SetGate:
    t.steps[c.step].gate = c.value;
    break;
  case CommandType::SetCycle:
    t.steps[c.step].cycle_every = uint8_t(c.value);
    t.steps[c.step].cycle_phase = uint8_t(c.parameter);
    t.steps[c.step].condition =
        c.scalar >= 1 && c.scalar <= 6 ? TrigCondition(unsigned(c.scalar) - 1) : TrigCondition::Cycle;
    break;
  case CommandType::SetProbability:
    t.steps[c.step].probability = uint8_t(c.value);
    break;
  case CommandType::SetVelocity:
    t.steps[c.step].velocity = uint8_t(c.value);
    break;
  case CommandType::SetRatchet:
    t.steps[c.step].ratchet = uint8_t(c.value);
    break;
  case CommandType::SetMicrotiming:
    t.steps[c.step].microtiming = int16_t(c.scalar);
    break;
  case CommandType::SetCondition:
    t.steps[c.step].condition = TrigCondition(c.value);
    break;
  case CommandType::SetDirection:
    t.direction = PlaybackDirection(c.value);
    break;
  case CommandType::SetMute:
    if (arrangement_ui_active_ && (c.parameter != 1 || c.pattern == project_.clips[c.track].pattern))
      set_track_mixer_flag(arrangement_ui_mute_, c.track, c.value != 0);
    if (c.parameter == 1) {
      if (c.pattern < kPatterns)
        set_track_mixer_flag(project_.patterns[c.pattern].mute_mask, c.track, c.value != 0);
    } else
      set_track_mixer_flag(project_.muted_tracks, c.track, c.value != 0);
    break;
  case CommandType::SetSolo:
    if (arrangement_ui_active_) set_track_mixer_flag(arrangement_ui_solo_, c.track, c.value != 0);
    set_track_mixer_flag(project_.solo_tracks, c.track, c.value != 0);
    break;
  case CommandType::SetInstrument:
    if (t.instrument != Instrument(c.value)) {
      t.mod_routes.count = 0;
      t.definition_cookie = 0;
      t.preset_name[0] = 0;
      t.preset_identity = {};
      t.preset_slot = kNoPreset;
      t.preset_fx = {};
      t.output_trim = 1;
    }
    t.instrument = Instrument(c.value);
    if (c.track == selected_ && c.pattern == project_.active_pattern) instrument_view_ = 0;
    break;
  case CommandType::SetLength:
    t.length = c.value;
    break;
  case CommandType::SetNote:
    t.root_note = uint8_t(c.value);
    break;
  case CommandType::SetEngineParameter:
    edit_engine_parameter(project_, t, c.track, c.parameter, c.scalar, c.step, c.scalar2, c.scalar3);
    break;
  case CommandType::SetAssetPlayback:
    if (c.value < kSampleAssets) {
      project_.assets[c.value].metadata.root = c.metadata.root;
      project_.assets[c.value].metadata.bpm = c.metadata.bpm;
    }
    break;
  case CommandType::SetAssetFavorite:
    if (c.value < kSampleAssets) {
      if (project_.assets[c.value].metadata.favorite != (c.step != 0)) ++favorite_revision_;
      project_.assets[c.value].metadata.favorite = c.step != 0;
    }
    break;
  case CommandType::SetSampleEdit:
    t.sample_edit = c.sample_edit;
    t.sample_loop = c.sample_edit.mode == SampleMode::Loop;
    if (c.parameter == 1) {
      t.sample_slice = c.step;
      t.sample_slices = uint8_t(c.value);
    }
    break;
  case CommandType::SetRouting:
    project_.routing = c.routing;
    break;
  case CommandType::SetTrackBus:
    t.output_bus = uint8_t(c.value);
    break;
  case CommandType::SetTrackSendMode:
    t.send_prefader = uint8_t(c.value);
    break;
  case CommandType::SetSampleSlot:
    t.sample_slot = uint8_t(c.value);
    break;
  case CommandType::SetCreative:
    t.creative = c.creative;
    break;
  case CommandType::SetMutation:
    t.mutation = {c.frames, uint8_t(c.value), c.parameter != 0};
    break;
  case CommandType::SetTrackArp:
    t.arp_mode = uint8_t(c.value);
    t.arp_rate = c.step;
    t.arp_octaves = uint8_t(c.parameter);
    break;
  case CommandType::SetChordConfig:
    project_.ui.chord_shape = uint8_t(c.value);
    project_.ui.chord_inversion = uint8_t(c.parameter);
    break;
  case CommandType::SetRepeatConfig:
    project_.ui.arp_direction = c.step;
    project_.ui.arp_octaves = uint8_t(c.parameter);
    project_.ui.repeat_gate = uint8_t(c.value);
    break;
  case CommandType::SetTuning:
    project_.tuning[c.step] = c.scalar;
    break;

  case CommandType::SetParameter:
    set_parameter_base(project_, t, c.parameter, c.scalar);
    if (c.parameter >= 128 && c.parameter < 256 && c.value == 2)
      t.midi_cc_used[(c.parameter - 128) / 8] &= uint8_t(~(1u << ((c.parameter - 128) % 8)));
    if (c.parameter >= 260 && c.parameter <= 261 && c.value == 2)
      t.expression_used &= uint8_t(~(1u << (c.parameter - 260)));
    if (c.step == 1 ||
        (c.step == 0 && project_.morph_enabled &&
         (((c.parameter >= 64 && c.parameter <= 76) || (c.parameter >= 384 && c.parameter < 474)) ||
          c.pattern == project_.clips[c.track].pattern))) {
      unsigned mt =
          ((c.parameter >= 64 && c.parameter <= 76) || (c.parameter >= 384 && c.parameter < 474)) ? 0 : c.track;
      set_morph_endpoint(project_.morph_a[mt], t, c.parameter, c.step ? c.scalar2 : c.scalar);
      set_morph_endpoint(project_.morph_b[mt], t, c.parameter, c.step ? c.scalar3 : c.scalar);
    }
    break;
  case CommandType::SetStepLock:
    t.steps[c.step].locks[c.value] = {c.parameter, c.scalar, true};
    break;
  case CommandType::ClearStepLock:
    t.steps[c.step].locks[c.value].enabled = false;
    break;
  default:
    break;
  }
  if (t.instrument != old_instrument) reset_track_morph(project_, c.track);
  if (c.restore_morph && c.morph_payload()) restore_track_morph(project_, c.track, *c.morph_payload());
  // Rebinding the same slot is still an explicit assignment. A pending take
  // must not overwrite it just because its numerical slot stayed unchanged.
  if (c.type == CommandType::SetSample || c.type == CommandType::RestoreSampleAssignment ||
      t.instrument != old_instrument || t.sample_slot != old_slot)
    ++assignment_revision_[c.track];
}
} // namespace groove
