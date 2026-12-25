#!/usr/bin/env bash
# Phase 3: translate the Switch 2 program (work/ns2/exefs) to C in work/lift.
# The result is derived from the game: keep it local, do not commit or upload it.
set -euo pipefail
root=$(cd -- "$(dirname -- "$0")/.." && pwd)
kit=${PS5_KIT:-$HOME/ps5-kit}
work="$root/work"
[[ -f "$work/ns2/exefs/main" ]] || { echo "run scripts/extract_exefs.py first" >&2; exit 1; }

# A copy of the translator, so the original ps5-kit is not modified.
rm -rf "$work/kit-src"
mkdir -p "$work/lift"
cp -R "$kit/kit/src" "$work/kit-src"
# Our own HLE: the translator only connects the imports it can see in host/.
for hle in "$root"/src/runtime/*_hle.c; do cp "$hle" "$work/kit-src/host/pero_$(basename "$hle")"; done

# numpy is needed for the extra ADR entries (callbacks reached only through a pointer).
python=${WILD2_PYTHON:-$root/tools/venv/bin/python}   # the AppImage brings its own Python with every package
if [[ ! -x "$python" ]]; then
    python3 -m venv --system-site-packages "$root/tools/venv"
    "$python" -m pip install --only-binary=:all: numpy
fi
"$python" -I "$root/scripts/lift_patch.py" "$work/kit-src/nx2/lift_fixes.py" "$work/jump_tables.json"   # truncated jump tables
# The kit's translator helper is a Linux x86-64 binary: compile it again on any other computer.
emit="$work/kit-src/third_party/a64-kit/lift"
[[ $(uname -sm) == "Linux x86_64" ]] || "${CXX:-clang++}" -std=c++20 -O2 -shared -fPIC -Wno-everything -o "$emit/liba64emit.so" "$emit/a64emit.cpp"

lift() {
    "$python" -I -u "$work/kit-src/nx2/lift.py" --standalone --write \
        --exefs "$work/ns2/exefs" --work "$work/lift"
}
lift
# First time only: if any jump table is incomplete, save the list and lift once more.
status=0
"$python" -I "$root/scripts/jump_tables.py" "$work/lift/sa" "$work/jump_tables.json" || status=$?
if [[ $status == 3 ]]; then
    lift
    "$python" -I "$root/scripts/jump_tables.py" "$work/lift/sa" "$work/jump_tables.json"
elif [[ $status != 0 ]]; then
    exit "$status"
fi
"$python" -I -u "$root/scripts/splice.py" "$work/lift/sa/gen"
