#!/bin/bash
# Builds the Vetra OS image with pi-gen (Raspberry Pi's official image builder).
# Needs: build/dist and build/dist-packages.txt from tools/build-dist.sh, and Docker.
# Output: build/pi-gen/deploy/*.img.xz
set -euo pipefail
cd "$(dirname "$0")/.."
PIGEN_REF="${PIGEN_REF:-2026-11-30-raspios-trixie-arm64}"   # pi-gen release tag (arm64 branch)
WORK=build/pi-gen

[ -d build/dist ] || { echo "run tools/build-dist.sh first" >&2; exit 1; }
if [ ! -d "$WORK/.git" ]; then
    git clone --depth 1 --branch "$PIGEN_REF" https://github.com/RPi-Distro/pi-gen.git "$WORK"
fi

cp os/pi-gen/config "$WORK/config"
echo "IMG_DATE=$(date +%Y-%m-%d)" >> "$WORK/config"
# pi-gen requires a password for the first user. Nobody logs in (no SSH, no visible console),
# so it is random per build and never stored anywhere.
echo "FIRST_USER_PASS='$(openssl rand -hex 24)'" >> "$WORK/config"
rm -rf "$WORK/stage-vetra"
cp -a os/pi-gen/stage-vetra "$WORK/stage-vetra"
mkdir -p "$WORK/stage-vetra/01-vetra/files"
cp -a build/dist "$WORK/stage-vetra/01-vetra/files/dist"
cp -a os/rootfs "$WORK/stage-vetra/01-vetra/files/rootfs"
cp build/dist-packages.txt "$WORK/stage-vetra/01-vetra/files/dist-packages.txt"
# Only the final stage produces an image (stage2 would otherwise export a plain Raspberry Pi OS Lite).
rm -f "$WORK/stage2/EXPORT_IMAGE" "$WORK/stage2/EXPORT_NOOBS"
touch "$WORK/stage2/SKIP_IMAGES"

cd "$WORK"
if [ "${PIGEN_DOCKER:-1}" = 1 ]; then
    # A failed earlier run leaves pi-gen's work container behind, which blocks a fresh build.
    [ "${CONTINUE:-0}" = 1 ] || docker rm -v pigen_work >/dev/null 2>&1 || true
    ./build-docker.sh
else
    sudo ./build.sh
fi
ls -la deploy/
