#!/bin/sh
# Builds everything Vetra adds to Raspberry Pi OS into one root-filesystem tree (build/dist),
# which the pi-gen stage (os/stage-vetra) copies into the image. Runs inside tools/devenv
# (Debian Trixie arm64, the same libraries as the image).
set -eu
cd "$(dirname "$0")/.."
VERSION="${VETRA_VERSION:-dev}"
DIST="$PWD/build/dist"
rm -rf "$DIST"
mkdir -p "$DIST/usr/lib/vetra" "$DIST/usr/bin" "$DIST/usr/share/doc/vetra" "$DIST/etc"

# menu (Qt shell)
cmake -S shell -B build/shell -G Ninja -DCMAKE_BUILD_TYPE=Release -DVETRA_VERSION="$VERSION"
cmake --build build/shell
install -m 755 build/shell/vetra-shell "$DIST/usr/bin/vetra-shell"

# Android Auto engine (+ aasdk libraries next to it)
cmake -S engines/aa -B build/aa -DCMAKE_BUILD_TYPE=Release
cmake --build build/aa --target vetra-aa
DESTDIR="$DIST" cmake --install build/aa --prefix /usr

# CarPlay engine (JVM application: bin/ + lib/)
(cd engines/carplay && ./gradlew --no-daemon -q installDist)
cp -r engines/carplay/build/install/vetra-carplay "$DIST/usr/lib/vetra/carplay"
rm -f "$DIST/usr/lib/vetra/carplay/bin/"*.bat

# helpers
cc -O2 -Wall -o "$DIST/usr/lib/vetra/vetra-bt-iap2" os/helpers/vetra-bt-iap2.c $(pkg-config --cflags --libs libsystemd)
install -m 755 os/helpers/vetra-helper os/helpers/vetra-firstboot os/helpers/vetra-kms-config "$DIST/usr/lib/vetra/"

# boot splash: background + logo at 28 % of the screen height, exactly like the shell's BootCover
THEME="$DIST/usr/share/plymouth/themes/vetra"
mkdir -p "$THEME"
cp os/plymouth/vetra.plymouth os/plymouth/vetra.script "$THEME/"
rsvg-convert -h 134 shell/assets/logo.svg -o build/logo-134.png
convert -size 800x480 xc:'#07080b' build/logo-134.png -gravity center -composite "PNG24:$THEME/splash-default.png"
cp "$THEME/splash-default.png" "$THEME/splash.png"

# licences and credits of everything shipped
cp LICENSE "$DIST/usr/share/doc/vetra/LICENSE"
cp CREDITS.md "$DIST/usr/share/doc/vetra/CREDITS.md"
cp engines/carplay/diplay/LICENSE "$DIST/usr/share/doc/vetra/LICENSE.DiPlay" 2>/dev/null || true
cp engines/aa/aasdk/LICENSE "$DIST/usr/share/doc/vetra/LICENSE.aasdk" 2>/dev/null || true
echo "$VERSION" > "$DIST/etc/vetra-version"

# Debian packages that provide the libraries our binaries link against (same distro as the image).
find "$DIST" -type f \( -perm -u+x -o -name '*.so*' \) -exec sh -c 'file -b "$1" | grep -q ELF && ldd "$1"' _ {} \; 2>/dev/null \
    | awk '/=> \// { print $3 }' | sort -u \
    | while read -r lib; do dpkg -S "$(readlink -f "$lib")" 2>/dev/null || dpkg -S "$lib" 2>/dev/null; done \
    | cut -d: -f1 | sort -u | grep -v -- '-dev$' > build/dist-packages.txt
# Never ship key material: MFi files are supplied by the user on the boot partition.
if find "$DIST" -type f \( -iname '*.pk8' -o -iname '*.p7b' -o -iname '*.pem' -o -iname '*.key' \) | grep -q .; then
    echo "refusing to package key/certificate files:" >&2
    find "$DIST" -type f \( -iname '*.pk8' -o -iname '*.p7b' -o -iname '*.pem' -o -iname '*.key' \) >&2
    exit 1
fi
echo "dist ready: $DIST"
