#!/bin/sh
# Build the shell (inside tools/devenv). Output: build/shell/vetra-shell
set -eu
cd "$(dirname "$0")/.."
cmake -S shell -B build/shell -G Ninja -DCMAKE_BUILD_TYPE=Release -DVETRA_VERSION="${VETRA_VERSION:-dev}"
cmake --build build/shell
