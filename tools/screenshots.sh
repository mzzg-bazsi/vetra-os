#!/bin/sh
# Render the shell's screens to PNG without a display (inside tools/devenv): build/shots/*.png
set -eu
cd "$(dirname "$0")/.."
mkdir -p build/shots
# Xvfb + Mesa llvmpipe: real OpenGL, so shaders render like on the Pi.
if [ -z "${DISPLAY:-}" ]; then exec xvfb-run -a -s "-screen 0 800x480x24" "$0" "$@"; fi
export QT_QPA_PLATFORM=xcb VETRA_SOCKET=/tmp/v.sock \
       XDG_CONFIG_HOME=/tmp LANG=C.UTF-8 TZ=Europe/Budapest
for s in "$@"; do
    VETRA_SCREENSHOT="$PWD/build/shots/$(echo "$s" | tr : _).png,$s" timeout 20 build/shell/vetra-shell 2>&1 \
        | grep -E "qml|QML|rror" | grep -v XDG || true
done
