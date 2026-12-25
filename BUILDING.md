# Building YADOKARI

**Most people should not build anything.** Download the SD-card
image from [Releases](https://github.com/Bongorian/yadokari/releases), flash it, done — see the
README's Quick start.

Building is for developers. Everything below reproduces the exact
environment CI uses: Ubuntu 24.04, GCC 13.3, and a pinned Arm GNU
toolchain (versions are locked in
`tools/content/catalog_environment.lock.json` and the dev
container definition).

## Linux (native)

```sh
sudo apt install <packages from the lock file / container definition>
rustup toolchain install 1.100.0 --profile minimal --target aarch64-unknown-none
make test               # host test suite (no hardware needed)
make simulator          # PC virtual MK3 (needs SDL2)
scripts/build-firmware.sh   # firmware: fetches Circle at a pinned
                            # commit and applies the patch series
# Build board-specific BOOT/A/B/DATA images in a new directory.
# Set UPDATE_PUBLIC_KEY to the trusted raw 32-byte public key.
UPDATE_PUBLIC_KEY=/path/to/public.bin scripts/release-sd.sh build/release-1.7.0 both
```

The host suite checks moving wavetable controls against both reference
oscillators. Run `make wavetable-motion-gate` for that check alone. The
release script names each archive `yadokari-<version>-<board>.img.zip`.
For a custom build, set `FIRMWARE_VERSION` to the packed version
(`major × 10000 + minor × 100 + patch`, with minor and patch each below 100).
Use the same value for the application, recovery and signed package.

The release builder verifies each factory asset against the locked SHA-256 in
`assets/factory-library/manifest.json`. Install the matching FluidR3 GM
SoundFont at `/usr/share/sounds/sf2/FluidR3_GM.sf2`, or set
`FACTORY_SOUNDFONT` to its path. The build also needs Python 3.11 or newer with NumPy and SciPy,
FFmpeg, and the `zip` utility. `DATA_MIB` controls the initial DATA capacity.
`scripts/prepare-sd.sh` assembles the shared files and runs the full
factory preset and kit mount gate in an empty `BOOT_OUTPUT_DIR`.

## Shared platform patches and CI

Both board builds apply the ordered [common Circle patches](scripts/apply-circle-common.sh). Board memory settings and Pi 5 controller changes remain in their board scripts. Circle cache keys include the common script and all patch inputs.

CI partitions the prerequisites of `test-all` across four ARM64 runners. Each runner checks one wavetable bank and runs up to six make jobs inside the pinned container. A local `make test` runs the four banks in sequence because each bank already uses four OpenMP threads. Run a single partition locally with the same locked toolchain using

```sh
scripts/ci-test.sh CXX=g++-13 TEST_JOBS=6 "TEST_TARGETS=$(python3 scripts/ci-shard.py 0 4)"
```

Use indices 0 through 3 or run `make test` for the entire suite.

## Mac

Use the dev container — it is the same definition CI builds with,
so what passes here is what passes there:

```sh
# Docker Desktop (or another OCI runtime) required
docker build -f docker/Dockerfile -t yadokari-dev .
docker run --rm -it -v "$PWD":/src -w /src yadokari-dev bash
# inside the container: the Linux commands above
```

(VS Code users: `.devcontainer/` describes the same environment.)

Apple Silicon works natively (the locked environment is arm64).
Intel Macs cannot run the full build: the factory-content
environment is locked to native arm64, and the environment gate
fails by design under emulation. On an Intel Mac, use the release
SD image, or build on an arm64 machine.

## Windows

Best effort: **WSL2** with Ubuntu 24.04, then follow the Linux
steps; or the Docker route above under Docker Desktop. Native
Windows builds are not supported — the toolchain and image
assembly assume a Linux environment, and the container *is* that
environment.

## Update signing

Builds embed **your own** Ed25519 public key for update
verification (`UPDATE_PUBLIC_KEY`); there is no key material in
this repository. Official release images are signed with the
maintainer's release key, so a self-built unit and an official
image do not cross-update — switching means re-flashing the SD
card. See the README's "Update signing" section.

## Manuals and screen captures

Run `python3 tools/build-manual.py` with markdown-it-py installed to build
the offline Japanese manual at `build/manual/user-manual.html`. It uses the
checked-in gallery. For a fresh capture install Pillow and run from the
repository root in the normal build environment.

```sh
ulimit -s 262144
python3 tools/ui/themes.py
make -f Makefile -f tools/manual.mk build/manual-render build/ui-visual-capture build/test-insights-rework
python3 tools/publish-manual-index.py
build/test-insights-rework build/led-preview.json
python3 tools/led-legend.py build/led-preview.json
MGX_VISUAL_EVIDENCE_ROOT="$(mktemp -d)" python3 tools/ui-motion-pack.py
python3 tools/build-manual.py --publish-assets
make docs-check
```

The gallery contains the OCEAN screens and one PAD view per other theme.
For a local comparison of every screen, run
`MGX_SCREEN_REUSE_RENDER=1 python3 tools/ui-screen-pack.py` immediately
after capture and open `build/theme-comparison/screens.html`.
