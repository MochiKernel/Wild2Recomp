#!/usr/bin/env bash
# Download the source of ps5-native-tool (mihawk-99/PS5_Vulkan, GPL-3.0-or-later),
# the same version as ps5-kit-v1, and compile it for this computer (macOS).
set -euo pipefail
root=$(cd -- "$(dirname -- "$0")/.." && pwd)
rev=7f492b4c6f67a4e8c8c67a4272cfeef22abea9cc
base="https://raw.githubusercontent.com/mihawk-99/PS5_Vulkan/$rev/tooling/native"
src="$root/tools/src/ps5-native-tool"
mkdir -p "$src" "$root/tools/bin"
for f in native_app_builder.cpp self_container.cpp self_container.hpp elf_object.cpp \
         elf_object.hpp sce_module_writer.cpp sce_module_writer.hpp hash.hpp; do
    curl -sSfL -o "$src/$f" "$base/$f"
done
"${CXX:-clang++}" -std=c++20 -O2 \
    "$src/native_app_builder.cpp" "$src/self_container.cpp" \
    "$src/elf_object.cpp" "$src/sce_module_writer.cpp" \
    -lz -o "$root/tools/bin/ps5-native-tool"
echo "done: $root/tools/bin/ps5-native-tool"
