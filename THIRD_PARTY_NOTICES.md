# Third-party notices

YADOKARI is licensed under the GNU General Public License v3.0
(see [LICENSE](LICENSE)). It builds on the following open-source
components. Full license texts live with each component under
`third_party/` or in its upstream repository.

## Firmware foundation

- **Circle** — Rene Stange — GPL-3.0
  https://github.com/rsta2/circle
  Bare-metal C++ framework for Raspberry Pi. Fetched at a pinned commit
  by `scripts/build-firmware.sh` and patched by the series in
  `scripts/patch-circle-*.py`. Circle is the foundation the whole
  firmware stands on — and the reason this work is GPL-3.0.

  The platform patch retains the upstream authors and commit IDs for
  Circle #782, #789, #791 and #792.

- **Pi 4B station mode** uses original host code in
  `firmware/pi4_sdio.h`, `firmware/cyw43455.h` and `src/wlan_wire.h`.
  Neither the Circle WLAN addon nor hostap is built or linked.
  Radio firmware, calibration data and regulatory tables are separate
  local inputs. They are not bundled with YADOKARI. Check the terms of
  your installed files, including the [Cypress terms in Raspberry Pi's
  firmware package](https://github.com/RPi-Distro/firmware-nonfree/blob/c9d3ae6584ab79d19a4f94ccf701e888f9f87a53/debian/copyright#L1959).
  The local helper reads `brcmfmac43455-sdio.bin`, `brcmfmac43455-sdio.clm_blob`
  and `brcmfmac43455-sdio.raspberrypi,4-model-b.txt` from
  `/lib/firmware/brcm` or `--firmware-dir`. It also accepts .zst files
  with the zstd command installed. Never distribute a provisioned card.

- **encdr** — RufusIbiza — GPL-3.0
  https://github.com/RufusIbiza/Encdr
  Open research into the MASCHINE MK3's USB protocol. Not vendored:
  YADOKARI's display framing, LED encoding and control reports were
  implemented from our own hardware study, guided by encdr's published
  findings. This project would have taken far longer without it.

## Network MIDI

- **RTP-MIDI** — [RFC 6295](https://www.rfc-editor.org/rfc/rfc6295)
  The session protocol and recovery journal are written from the RFC
  and the AppleMIDI session conventions. No code from other
  implementations is included. The packet layouts were cross-checked
  against the [Wireshark](https://gitlab.com/wireshark/wireshark)
  AppleMIDI dissector (GPL-2.0-or-later),
  [rtpmidid](https://github.com/davidmoreno/rtpmidid) (GPL-3.0 /
  LGPL-2.1), [Arduino-AppleMIDI-Library](https://github.com/lathoub/Arduino-AppleMIDI-Library)
  (CC BY-SA 4.0), [pymidi](https://github.com/mik3y/pymidi) (MIT) and
  [node-rtpmidi](https://github.com/jdachtera/node-rtpmidi) (MIT).

## Sound engines and DSP

- **Chimera** — Jameson Hodge — MIT
  [Human voice synthesis](https://github.com/jamesondh/chimera-vocal-synth/tree/3bd3047ca7490a6f21facbc29e4ace923bad1a2c/crates/chimera)
  and the [Bestiary models and syrinx table](https://github.com/jamesondh/chimera-vocal-synth/tree/eeb0c1940d2d52f5f5effdecf3507fe79157f389/crates/chimera/src)
  are adapted for bare-metal playback and the YADOKARI screen.
  The [upstream license](third_party/chimera/LICENSE) accompanies the DSP sources.
  The build also links [libm 0.2.16](https://crates.io/crates/libm/0.2.16)
  under its [license](third_party/chimera/LICENSE-libm).
- **Mutable Instruments eurorack modules** — Émilie Gillet — MIT
  Plaits, Clouds and Rings sources, pinned in `third_party/mutable/`
  (see its PROVENANCE file for exact commits).
- **DaisySP** — Electro-Smith — MIT
  DSP library; the modules in use are audited per-module in
  `third_party/daisysp/` (see its PROVENANCE file). Where they
  surface in the instrument: the two Daisy drum families are built
  from its drum modules (Analog Bass Drum / Analog Snare Drum /
  Hi Hat, and Synthetic Bass Drum / Synthetic Snare Drum, plus its
  SVF) — original DaisySP designs, not recreations of any Roland
  circuit; the West Coast voice's FOLD is its Wavefolder (also
  available as a track insert); the 2-operator FM engine is its
  Fm2 (distinct from the 6-operator DX7 core above); and track
  DRIVE is its Overdrive.
- **msfa** (from the Dexed tree) — Apache-2.0
  DX7-compatible FM core. Only the msfa engine files are included;
  the Dexed application itself is not part of this project.
- **TinySoundFont** — Bernhard Schelling — MIT
  Single-header SoundFont 2 player. No sound banks are bundled
  with YADOKARI.

## Support libraries

- **Monocypher** 4.0.3 — BSD-2-Clause
  Ed25519 verification of update packages.
- **FatFs** R0.16 — ChaN — FatFs license (permissive)
  Firmware uses Circle's copy; a host-side copy lives in
  `third_party/fatfs-host/`.
- **AKWF-FREE** waveform set — CC0-1.0
  128 single-cycle waveforms used by the wavetable engine. Waveforms
  only; no code.

## Fonts

- **Barlow Semi Condensed** — Jeremy Tribby — SIL OFL-1.1
  The user-interface font.

## Factory content sample sources

The built-in kits were recorded and assembled for this project from
CC0 / public-domain sources — see `assets/factory/NOTICE.txt` and
`assets/factory/factory_sources.lock.json` for the full list:
tidalcycles TR-808 recordings (CC0), octalmusic octal-samples (CC0),
oramics CR-78 / LM-2 / TR-505 (public domain), sgossner VCSL (CC0),
VSCO-2-CE (CC0).

## Host-side tools only (not in the firmware)

- **SDL2** — the PC simulator ("virtual MK3").
- **OpenSSL** command-line tool — signs update packages on the
  maintainer's machine. No private key material is ever committed;
  see the "Update signing" section of the README.

## PFFFT

The Spectral Freeze real FFT uses the single-precision PFFFT sources at commit
`d2015ec`. The source distribution includes the Pommier, Ayguen, Mambro and
UCAR copyright and redistribution notices. [Upstream](https://github.com/marton78/pffft) · [License](third_party/pffft/LICENSE.txt)

## Open303

The ACID filter uses the TB-303 mode of Robin Schmidt’s TeeBeeFilter, adapted for a fixed two-times internal rate and single-precision processing. The upstream revision is 52f8614966cde2c1fd9d76369cf9d07e766262ed. [Upstream source](https://github.com/maddanio/open303/tree/52f8614966cde2c1fd9d76369cf9d07e766262ed) · [MIT license](third_party/open303/LICENSE)
