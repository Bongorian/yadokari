# Known limitations

Honest, release-time facts about what YADOKARI does not do (yet).
No test records live in this repository — this page is the whole
story, kept current per release.

## Pad LED preview

The MK3 receives indexed colours at three brightness levels. The LIGHTS
preview and the documentation swatches approximate those values. The
controller and display can differ in hue and apparent brightness.

## Scene Morph

- Snapshots cover instrument base values. Audio lanes, samples, routing,
  master effects and automation data stay with the project. Engine-local
  parameters interpolate only when the source and destination engines match.
- AUTO follows manual Scene launches. Timed runs use four beats per bar
  at the tempo when the run starts. The duration stays fixed during the run.

## Connectivity

- **Experimental Wi-Fi is for Pi 4 Model B file transfer only.**
  The native CYW43455 station driver needs separately provisioned board
  files, WPA2 Personal (AES), firmware supplicant support and DHCP.
  Sustained transfer rates vary with the network. Other boards,
  including Pi 5, use Ethernet or USB. There is no open access point.
  Firmware updates and recovery do not use this driver. Switching
  between Ethernet and Wi-Fi requires a reboot. Closing STATION powers
  off the radio. You can reopen it on the same LAN without rebooting.
  An interrupted upload must be sent again. The transfer window stays
  at ten minutes, including time spent reconnecting.
  HTTP is plaintext even when the wireless link uses WPA2. Use a trusted
  LAN. The derived key on the DATA volume grants network access. FAT
  cannot enforce Unix permission bits. Keep the card and backups private.

- **Network MIDI is Ethernet-only, without SysEx.** RTP-MIDI
  takes up to four hosts at once and ignores SysEx in both
  directions. Received channel messages act at the start of the
  next audio block after their due time (clock and transport act
  on their exact sample). Output follows the MK3 MIDI OUT queue,
  so it pauses while that output waits to retry. Once NETWORK MIDI
  has started Ethernet it stays up until restart.
  To use STATION, turn NETWORK MIDI off and restart. The session name
  is always `YADOKARI`; with two units on one network, add each by
  IP. Notes from a host that never answers YADOKARI's clock probe
  (CK) are released only when its session times out after 60
  seconds of silence, and such a host is not rechecked after a long
  pause of the main loop.
- **Network MIDI reconnects only to a remembered address.**
  YADOKARI invites a host again at the address and control port it
  last connected from; a host whose address changed (a new DHCP
  lease) has to connect again from the computer. A host that ended
  the session itself, or refused an invitation, is not invited
  until it connects again, so a computer that says goodbye when it
  shuts down is not invited after it starts. During FILE TRANSFER
  and updates received network MIDI is not played, and while a
  large file is checked the sessions are not served at all; they
  are checked afterwards and invited again if they were lost. A
  Disconnect pressed on the computer during that check counts as
  such a loss, so the session has to be disconnected again after it.
  A Mac whose connection policy is *Directory entries* drops the
  session during a long check and then refuses YADOKARI's
  invitations for at least 7 minutes, so the session comes back by
  itself only with *Anyone*; otherwise connect again from the Mac.

## Display

- A full-page change can span several 30 Hz display periods on Pi 5. In two runs of the current dual-LCD workload the largest gap between completed updates was 83.5–85.2 ms during a page change. Other projects, page sequences and USB conditions can have different timings.

## Updates and signing

- **Receivers without a board check.** The application and Recovery on a 1.7.0 or earlier card cannot enforce the signed Pi 4 / Pi 5 target. Always match the package to the physical board, including the first upgrade. Updating the application leaves Recovery and the other slot unchanged. To update Recovery, back up DATA and use a fresh board-specific SD image that includes the board check. See the [update guide](firmware-updates.md).

- **One baked-in update key, no rotation.** Official images trust
  the maintainer's release key; self-built images trust your own.
  The two do not cross-update, and moving between them means
  re-flashing the SD card (your songs and settings live on the
  card's data partition workflow — see the update guide).
  A lost or compromised key likewise means re-flashing; there is
  no remote key-revocation mechanism.
- **Distribution is a provision-built A/B image.** Releases ship
  as one board-specific image (BOOT / A / B / DATA partitions);
  the single-partition ZIP of earlier releases is retired. Moving
  from a single-partition card means flashing the new image —
  back up your songs first. The provisioned DATA volume starts
  small and Recovery expands it to the end of the card on first
  boot; an interrupted expansion resumes in Recovery.
- **Host SD image recovery.** `tools/update/recover.py` preserves the full DATA partition and asks the FAT32 provisioner to create an identically sized one. DATA must occupy a whole number of MiB in the range 64–32768 MiB (32 GiB). An expanded DATA partition can exceed this range or end between MiB boundaries. Back up the entire original SD card before attempting [image recovery](firmware-updates.md).

- **Remote diagnostics are opt-in by marker.** On a prepared
  (A/B) card, USB file sessions, remote diagnostics and update commands require the
  DATA/REMOTE.ON marker; official images bundle the marker by
  default so open-source users can develop against the release
  build. Delete the marker and reboot to opt out. USB STATUS remains available when the gadget enumerates.

## Content and formats

- **TALK and older readers.** MGXC13 identifies the file family. The 1.6.0 reader accepts insert types through 22. A song using TALK types 23–35 can fail to open on that version, including when the slot is bypassed. Keep a separate backup of the entire DATA volume before upgrading. If returning to an older installation, restore that backup. Keep newer edits separately for use on a compatible installation.

- **SoundFont content.** The factory image includes FluidR3 GM for its factory presets. Other banks are user-supplied. Large-bank load time depends on the card and board.
- **Current formats only.** Project/preset/kit files use the
  current format family (.mgxs/.mgxk/.mgxp). Files written for
  earlier, pre-release format revisions are not migrated; the
  device reports a clear format error instead.

## Performance ceiling

- The engine is real-time software on a Pi 4 (a Pi 5 raises
  the polyphony budget by a measured factor of about 3x;
  the ceiling is still there). The heaviest
  combinations — large layered patches with full effects at high
  polyphony — can reach the CPU ceiling; FREEZE (bounce a track
  to audio) and TWIN (sample a heavy track in advance) exist
  precisely for that.

- At 48 kHz, Pi 5 admits one CHIMERA tract with up to four TALK inserts.
  UNISON settings above one are refused as a whole. Track and group inserts,
  sounding kit pads and Layer parts share the TALK reservation, including
  a slot fading out of TALK. At the limit a new standalone note can replace
  the existing standalone voice. Enabling additional TALK on a held note can
  retire CHIMERA and its Layer siblings. With a sounding CHIMERA and four
  TALK carriers, a multi-track scene restart can exceed the 500 µs audio
  worker deadline. Pi 4B revision 1.5 with 8 GB and the official 1.8 GHz clock
  admits any one of the seven models with UNISON 1 and up to four TALK slots.
  A clock or power limit withdraws this reservation, including a sounding
  Layer. The 500 µs worker deadline can still be exceeded, particularly
  when moving human articulators or playing ALLIGATOR. Additional tracks
  and effects compete for the same block time. Other Pi 4 profiles
  offer editing and TALK-only processing.

- Dense TEXTURE and multi-track RESONATOR projects can exceed the 500 µs
  render deadline on Pi 4 even when each track has a DSP reservation.
  Simultaneous drum hits with track and group inserts can also run late
  on the beat. With eight kits and automated sends in a 16-track song,
  a single block can exceed 1 ms even when the average load is low.
  Allow extra headroom for RESONATOR during simultaneous recording and
  playback.
  The USB render-ahead queue can absorb an isolated late block. A sustained
  burst that drains the queue can interrupt the output.

- WAVETABLE uses additional DSP when WARP AMT or PM AMT is nonzero.
  The legacy path costs 2 units per oscillator and the extended path costs 11.
  The Pi 4 track allows four oscillators in total, including at most two extended
  oscillators. The board profile scales both limits. WAVETABLE tracks and Layer
  leaves share a 48-unit Pi 4 budget. When an edit, modulation route, lock or morph needs more
  capacity than is available, the held voice continues on its admitted path
  and retries on a later control tick. Release crossfades retain their reservation.
  The extended reservation is 65.68 µs per 24 frames, derived from a 42.03 µs
  Pi 4 estimate with two 25% margins. The registry rounds up to 68.75 µs
  (11 units). The 2-unit dry price also applies to continuous table morphs.
  Their cost depends on the assigned modulation and active oscillator count.
  Pi 4 releases resumed in 1.0.23. Its extended oscillator limit is derived
  from Pi 5 measurements and awaits mixed-load verification on Pi 4.

- High-register WAVETABLE patches with warp or PM use a band-limited sum of
  carrier harmonics and PM sidebands. Existing projects retain their settings;
  their upper-register timbre can change. With warp and PM both at zero,
  one oscillator uses the original table reader.

## Hardware scope

- Raspberry Pi 4 (4 GB RAM or more) is the recommended and
  reference environment; Raspberry Pi 5 (4 GB RAM or more)
  is also supported (see "Pi 5" below). The MASCHINE MK3
  must be stock and
  unmodified (that is the point), and is used over USB exactly as
  a computer would use it.

## Pi 5

- **Supported from 0.9.1, next to the recommended Pi 4.**
  Projects use the same file format on both boards. The Pi 5
  has higher polyphony and Layer budgets. A Layer note that
  fits on a Pi 5 can be refused during playback on a Pi 4.
  See [hardware profiles](hardware-profiles.md).
- **USB-C CDC is on by default on Pi 5**: the control/update
  channel enumerates with no opt-in file, for STATUS. (On Pi 4 the channel enumerates when
  the REMOTE.ON marker is present — official images bundle
  it — or from the update screen. Remote diagnostics on
  either board additionally require the prepared A/B layout
  and the marker; see "Updates and signing".)
- **A 16 GB Pi 5 currently gets no CPU-heap arena** (the
  Circle memory map covers at most 8 GiB of DRAM); it runs
  with the pre-arena memory layout.
