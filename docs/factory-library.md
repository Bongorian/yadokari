# Factory sounds and produced content

The current format is MGXC13. The factory library contains **178 presets and 24 kits (202 originals)**. The roster and identities are maintained in `assets/factory-library/manifest.json` and `assets/factory-library/identities.json`.

The restorable roster includes the original Presets and Kits under FACTORY/PRESETS/LIBRARY and FACTORY/KITS/LIBRARY. The release image separately supplies the 129 shared assets on DATA. The pool starts empty. The default demo location is FACTORY/DEMOS/Startup.mgxs.

## Demo songs

Press **PLAY** to hear the arrangement. All eight songs loop through eight scenes. The first four use eight synth tracks over 32 bars. Mute track 6 to hear the answering phrase on track 7. The other four use six tracks over 28 bars. Play the sampled kit on track 1 or edit each pad’s pattern in the kit sequencer.

| File in `FACTORY/DEMOS` | BPM | Arrangement |
|---|---:|---|
| [Startup.mgxs](../assets/demo-projects/Startup.mgxs) (Jetstream) | 144 | Four-on-the-floor kick, accented Acid bass, FM hook and a snare build into scene 7 |
| [Slipway.mgxs](../assets/demo-projects/Slipway.mgxs) | 172 | Broken beats, FM bass and a half-time break in scene 4 |
| [Paper-Kite.mgxs](../assets/demo-projects/Paper-Kite.mgxs) | 96 | Swung drums, FM voicings and a Resonator melody |
| [Moon-Pool.mgxs](../assets/demo-projects/Moon-Pool.mgxs) | 122 | Dub chords, dotted-eighth delay and a 3+3+2 melody |
| [Redline.mgxs](../assets/demo-projects/Redline.mgxs) | 196 | Gabber. Circuit kick with a pitched, folded sample underneath, PHASE DIST bass, Plaits Swarm chords and FM 6 alarm |
| [Foundry.mgxs](../assets/demo-projects/Foundry.mgxs) | 151 | Hard techno. Dust kit and WAVETABLE pulse, a 15-step WEST COAST figure against a 16-step bar, metallic Plaits strikes and TEXTURE |
| [Callsign.mgxs](../assets/demo-projects/Callsign.mgxs) | 132 | Two-step. Swung Dust kit, FM 6 bass, ADDITIVE organ, CHIMERA with tongue and jaw locks, and a VOSIM reply |
| [Drift.mgxs](../assets/demo-projects/Drift.mgxs) | 82 | Tuned Wood kit, ADDITIVE pedal tone, RESONATOR and Plaits strings with a pitched granular return |

In **Redline**, mute track 2 to separate the attack of the kick from its distorted tail. In **Callsign**, alternate tracks 4 and 5 to hear each side of the conversation. In **Foundry** and **Drift**, track 6 processes the post-fader output of track 1. Keep track 1 active and mute track 6 to compare the dry kit with the granular mix.

The [scores](../src/factory/demo_songs.h) use built-in engines and factory WAVs from `FACTORY/DRUMS`. Both SD assembly and the firmware generate the same eight Song files. The first boot of an updated catalog restores the originals. Save edits in PROJECTS. The last successfully opened or saved song takes precedence over Jetstream.

## Production and import

The entry points are the [machine schema](reference/engine-schema.json), the assignments in `assets/factory-library/identities.json`, and `pending_factory_import`. New items go into PRESETS / KITS in the same folder; new material goes into ASSETS with its CRC and relative hint set. The identity of an original Preset/Kit is maintained and kept separate from the Track names of songs.

The `mgxs-converter`'s `make environment` newly generates reference sounds, kits, and songs in the new format and checks VERIFY, the canonical round trip, and material CRCs. Reference User GUIDs are not diverted to the Factory. Produced items are generated only with the current codec; headers of old files are not rewritten. On a partial import, only the items actually imported are removed from pending.

## Retained material and provenance

- The 129 assets of the [asset manifest](../assets/factory-library/manifest.json) are retained for compatibility. Two VCSL Modern 1 snares are stored as finished PCM masters under `assets/factory-library/ASSETS/SAMPLES` so changes in decoder output preserve the released bytes and preset CRCs. The locked upstream sources and the CC0 notice remain in the factory provenance.
- The provenance and licenses of the original WAVs and the like are kept in the [pinned sources of the public assets](../tools/content/factory_sources.lock.json) and `assets/factory/library.json`. Third-party licenses/notices are not deleted.
- The 6 WAVs in `assets/factory-synth-drums/DRUMS` are offline renders from the current VA/FM. The original recipes are in [synth_drum_recipes.h](../src/synth_drum_recipes.h). 7 old containers are explicitly marked in the manifest as awaiting re-creation.
- The pool has 256 slots, in which users register the definitions their songs need. There is no automatic filling to line up the Factory.

The Factory on DATA is a restorable cache; user save destinations are PRESETS / KITS / PROJECTS. Cleanup from now on is limited to under FACTORY. Current/future containers and compatible material are retained.

## Packaging and scope of checks

Without re-encoding the originals, derivatives are generated by `factory_library_pack.py --write` → `factory_library_bank.py --write` → `make factory-catalog` → `factory_boot_manifest.py --write --revision 20`. `make factory-library-pack-check` verifies the two-stage reversible compression and SHA256. Restoration runs on the boot/file-service side; no expansion or file I/O is added to render processing.
