#!/bin/bash
# Writes the Raspberry Pi Imager "custom repository" file for a built image.
#   os/imager/make-os-list.sh <image.img.xz> <version> > os_list.json
# In Imager: App Options -> Content Repository -> Use custom URL:
#   https://github.com/mzzg-bazsi/vetra-os/releases/latest/download/os_list.json
set -euo pipefail
IMG="$1"
VERSION="$2"
REPO="${REPO:-mzzg-bazsi/vetra-os}"
NAME="$(basename "$IMG")"
download_size=$(stat -c %s "$IMG")
download_sha=$(sha256sum "$IMG" | cut -d' ' -f1)
extract_size=$(xz --robot --list "$IMG" | awk '$1 == "totals" { print $5 }')
extract_sha=$(xz -dc "$IMG" | sha256sum | cut -d' ' -f1)
jq -n --arg name "Vetra OS $VERSION" \
      --arg url "https://github.com/$REPO/releases/download/v$VERSION/$NAME" \
      --arg icon "https://raw.githubusercontent.com/$REPO/main/os/imager/icon.png" \
      --arg date "$(date -u +%Y-%m-%d)" \
      --argjson dsize "$download_size" --arg dsha "$download_sha" \
      --argjson esize "$extract_size" --arg esha "$extract_sha" \
'{os_list: [{
    name: $name,
    description: "CarPlay és Android Auto asztali kijelző Raspberry Pi 4-re (hivatalos 7\" DSI kijelző)",
    icon: $icon, url: $url, release_date: $date,
    image_download_size: $dsize, image_download_sha256: $dsha,
    extract_size: $esize, extract_sha256: $esha,
    devices: ["pi4-64bit"],
    init_format: "cloudinit-rpi"
}]}'
