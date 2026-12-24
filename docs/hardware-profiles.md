# Hardware profiles and per-board performance scaling

The firmware decodes the board revision once at boot
(`groove::hardware::set_active_profile`, src/hardware_profile.h) and every
budget decision afterwards reads the active profile. The baseline is the
Raspberry Pi 4 with 4 GB: every guarantee is defined there, its scale
factor is 1000 permille (identity), and its behaviour is unchanged from
the pre-profile build. Larger boards scale budget-side values only; cost
unit prices stay common on all boards.

## What scales (Pi 5, factor 2984 permille, measured on device)

- Shared voice budgets, shared slots and per-instrument voice limits in
  `Engine::plan_shared` (shared storage capacity is 16; the Pi 4
  effective slot count stays at the declared 4).
- Native TEXTURE and RESONATOR voices share an average admission budget.
  On an 8 GB Pi 4B revision 1.5 running at its official 1.8 GHz clock with
  adequate power, this increases from 300 to 350 cost units. A clock or
  power limit restores the baseline for new admissions. Held voices can
  still reduce their cost. The burst limit stays at 1200 to protect the
  192-frame render-ahead buffer. The audio block deadline remains 500 µs.
  On this qualified profile, the initial limit for RESONATOR sympathetic
  strings and full-rate stereo TEXTURE granular is 12 tracks each. A bank
  using just one of these configurations can admit one more track after
  each 256-block observation with a mean of at most 317 µs, no block at or
  above 475 µs and at least 54 queued frames throughout. A new admission
  consumes that measurement. Mixed banks keep the standard limit. A spike
  cancels unused capacity without cutting held notes. The burst ceiling
  allows at most 15 sympathetic or 16 stereo granular tracks. Full-rate
  mono granular retains its 16-track limit.
- Layer admission cost gates (layer_track / layer_total) and the shared
  slot/budget gates inside layer admission.

## Known constraint: layer admission asymmetry

Layer admission scales with the board factor (decision A, 2026-11-15).
A layer project admitted on a Pi 5 may therefore be refused on a Pi 4.
This asymmetry is accepted and documented here -- the same class as the
shared-budget scaling -- rather than pinning admission to the baseline
floor. Projects that stay within the Pi 4 baseline budgets behave
identically on every board.

## Memory

- Pi 4 / 8 GB maps 5056 MiB for CPU-only allocations. The contiguous virtual heap starts at 4 GiB. Its first 4096 MiB maps physical RAM at 4–8 GiB and its last 960 MiB maps RAM at 0xC0000000–0xFBFFFFFF. Boot verifies one address per 64 KiB page before the allocator publishes the heap. Pi 4 / 4 GB uses its 960 MiB arena below the peripheral window. USB and SD use the original DMA-accessible heaps.
- Pi 5 allocates its CPU arena from the top of DRAM. Its capacity is 2 GiB on 8 GB boards and 960 MiB on 4 GB boards.
- The SoundFont cache takes its budget from the active hardware profile at load time. Pi 4 / 8 GB permits 2048 MiB of resident SoundFont allocations, with individual allocations including metadata capped at 512 MiB. Large decoded buffers use the CPU arena. Pi 5 / 8 GB permits 1536 MiB. The baseline budget is 512 MiB.
- On the Pi 4B 8 GB revision 1.5, the application governor defaults to a 70 °C SoC temperature limit. An explicit `socmaxtemp` on the kernel command line takes precedence. The governor also respects the maximum reported by the boot firmware. The serial diagnostic `DSPTHERMAL` repeats a 16-track VA/TALK load twelve times and restores the current project. The boot log records the configured temperature limit and transitions out of the qualified clock range.
- Fresh boot images request the supported turbo profile with `arm_boost=1` on Pi 4. The Raspberry Pi boot firmware selects the maximum supported by the board revision. An application-only signed update retains the card’s boot configuration.

## Not yet verified

- A real SoundFont larger than 512 MiB has not been load-tested; the
  on-device diagnostic generator produces only a 32 MiB file. The
  1536 MiB budget is code-verified at both allocation sites and the
  SoundFont DSPTEST case runs, but the >512 MiB load itself is unrun.
