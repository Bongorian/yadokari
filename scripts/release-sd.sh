#!/usr/bin/env bash
# Package a fresh regular image for each board from completed signed-update builds.
set -euo pipefail
root=$(cd "$(dirname "$0")/.." && pwd)
export FIRMWARE_VERSION=${FIRMWARE_VERSION:-10700}
if [[ ! $FIRMWARE_VERSION =~ ^[1-9][0-9]{0,9}$ ]] || (( FIRMWARE_VERSION > 4294967295 )); then
 echo "Expected a positive 32-bit firmware version" >&2
 exit 2
fi
release="$((FIRMWARE_VERSION / 10000)).$((FIRMWARE_VERSION / 100 % 100)).$((FIRMWARE_VERSION % 100))"
out=${1:?Usage: release-sd.sh NEW_OUTPUT_DIRECTORY [both|pi4|pi5]}
if (( $# > 2 )); then echo "Unexpected release arguments" >&2; exit 2; fi
case ${2-both} in
 pi5) boards=(pi5) ;;
 pi4) boards=(pi4) ;;
 both) boards=(pi4 pi5) ;;
 *) echo "Expected both, pi4 or pi5" >&2; exit 2 ;;
esac
for dependency in ffmpeg zip; do
 if ! command -v "$dependency" >/dev/null; then
  echo "Release assembly requires $dependency (see BUILDING.md)" >&2
  exit 1
 fi
done
if ! python3 -c 'import numpy; import scipy.io'; then
 echo "Release assembly requires NumPy and SciPy (see BUILDING.md)" >&2
 exit 1
fi
mkdir -p "$(dirname "$out")"
mkdir "$out"
out=$(cd "$out" && pwd)
staging=$(mktemp -d "$out/.stage-XXXXXX")
trap 'rm -r -- "$staging"' EXIT
mkdir "$staging/shared" "$staging/kernels"
for board in "${boards[@]}"; do
 if [[ $board == pi5 ]]; then script=build-firmware-pi5.sh; kernel=kernel_2712.img; else script=build-firmware.sh; kernel=kernel8-rpi4.img; fi
 "$root/scripts/$script"
 cp "$root/firmware/$kernel" "$staging/kernels/$board-app.img"
 cp "$root/firmware/recovery/$kernel" "$staging/kernels/$board-recovery.img"
done
CIRCLEHOME="${CIRCLEHOME:-$root/.deps/circle-pi5}" BOOT_OUTPUT_DIR="$staging/shared" "$root/scripts/prepare-sd.sh"
make -C "$root" update-simulator
for board in "${boards[@]}"; do
 name="yadokari-$release-$board"
 python3 "$root/tools/update/provision.py" "$out/$name.img" --board "$board" \
  --factory "$staging/kernels/$board-app.img" --recovery "$staging/kernels/$board-recovery.img" \
  --version "$FIRMWARE_VERSION" --boot-files "$staging/shared" --data-mib "${DATA_MIB:-1024}"
 (cd "$out" && zip -q "$name.img.zip" "$name.img" && sha256sum "$name.img.zip" >> SHA256SUMS)
done
