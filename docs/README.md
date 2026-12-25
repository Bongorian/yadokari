# Documentation

[First boot](device-start.md) · [User manual](user-manual.md) · [日本語マニュアル](user-manual.ja.md) · [Known limitations](known-limitations.md)

## Screen guide

| Goal | Control | Display |
|---|---|---|
| Compare eight clips | PAD MODE | [Clip rhythm](manual/pad.png) |
| Edit pitch and timing | STEP | [Note roll](manual/step-attributes.png) |
| Check held notes | CHORDS | [Keyboard](manual/chords-held.png) |
| Shape a voice | SYNTH → ENGINE → PHYSICAL | [CHIMERA](user-manual.md#play-the-chimera-vocal-tract) |
| Process audio with vowel pads | PERFORM → SHIFT + Top8 → Top4 | [TALK](user-manual.md#talk-and-the-vowel-pads) |
| Read effect settings | FX | [Delay and reverb](manual/effects-page-0.png) · [Compressor](manual/compressor.png) |
| Find a page | Hold SHIFT + PAGE RIGHT, push 4-D | [Page Map](manual/page-map.png) |
| Edit a chord | STEP → Top6 | [Chord editor](manual/step-chord-edit.png) |
| Select a sound | BROWSER | [Presets](manual/presets.png) |
| Arrange a song | ARRANGER | [Song sections](manual/song-sections.png) |
| Blend saved sounds | SCENE → SHIFT + Top6 | [Scene Morph](manual/scene-morph.png) |
| Check headroom | MIXER → Top2 or Top3 | [Peaks](manual/peaks.png) · [Master](manual/master.png) |
| Match the displays and pads | SETTINGS → DISPLAY → THEME | [Colours](led-behavior.md) · [LED preview](manual/settings-lights.png) |

For a searchable gallery, open [screens.html](manual/screens.html) in a browser from a local checkout. On GitHub, use the [image directory](manual/) or the links above. The images come from the same renderer as the device. The [panel guide](manual/panel.svg) shows the physical button positions.

## Using it

- [Getting started on the device](device-start.md) — first boot,
  the card layout, and where things live.
- [Firmware updates](firmware-updates.md) — choose a download and update an existing card.
- [Known limitations](known-limitations.md) — board support, voice limits and performance.
- [Hardware](hardware.md) — the Pi 4 / MK3 connection, power and
  the development link.
- [Building](../BUILDING.md) — build the firmware and the SD
  image, on Linux or in the dev container.
- [Pi 4 development setup](pi4-development-setup.md) — developing
  against the real hardware.
- [The dream build](internal-build.md) — the optional
  Pi-inside-the-MK3 build (🚧 under construction).

## Sound and content

- [Factory library](factory-library.md) — what ships built in
  and how it is generated.
- [Data and content layout](data-content.md) — factory vs user
  shelves, and the drop-in door.
- [Preset system](preset-system.md) — how presets, kits and
  layers are identified and stored (.mgxp / .mgxk).
- [Project format](project-format.md) — the .mgxs song format.
- [Synth extensions](synth-extensions.md) — engine parameters
  beyond the common core.
- [TWIN](twin.md) — sampling a heavy track into a playable twin
  for live switching.

## System design

- [Architecture](architecture.md) — the big picture: cores,
  tasks, audio path, storage.
- [Allocation policy](allocation-policy.md) — voices, CPU and
  memory budgets.
- [Feature overview](feature-matrix.md) — the full capability
  list, per area.
- [Update threat model](update-threat-model.md) — what the
  update signing does and does not protect against.

## Interface

- [UI design system](ui-design-system.md) — the screen grammar:
  layout, type, colour and motion.
- [UI pages](ui-pages.md) — the page inventory.
- [LED behaviour](led-behavior.md) — what the lights mean.
- [Step attributes](step-attributes.md) — per-step data.
- [Track-kind colour](track-kind-colour.md) — the single
  colour-derivation rule for tracks.
- [Audio tracks](audio-tracks.md) — recording and playback
  tracks.
- [Boot splash](splash-yadokari.md) — the YADOKARI splash and
  the runtime version overlay.

## Reference data

- [Reference directory](reference/) — the canonical theme
  definitions (themes.json), the engine schema, and the USB
  file-transfer protocol.

## And finally

- [The story so far](story.md) — how a private experiment became
  this repository, told as one side story. 🐚
