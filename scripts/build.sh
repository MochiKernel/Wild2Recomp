#!/usr/bin/env bash
# Build the small store app (src/main.c), without any game code. scripts/store_zip.py packages it.
set -euo pipefail
root=$(cd -- "$(dirname -- "$0")/.." && pwd)
cmake -S "$root" -B "$root/build" -G Ninja \
    -DCMAKE_TOOLCHAIN_FILE="$root/cmake/ps5-toolchain.cmake" \
    -DWILD2RECOMP_SKIP_SHADERS=ON "$@"
cmake --build "$root/build"
