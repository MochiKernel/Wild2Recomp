#!/usr/bin/env bash
# Make dist/Wild2Recomp-x86_64.AppImage: the builder with its own Python and LLVM 18. It holds nothing from the game, and
# ps5-kit is downloaded when the builder first runs.
#
# Runs on Ubuntu 24.04 (.github/workflows/appimage.yml):
#   sudo apt install clang-18 lld-18 llvm-18 zstd squashfs-tools patchelf
# The result needs glibc 2.39 or newer: Ubuntu 24.04, Debian 13, Fedora 40, or later.
set -euo pipefail
root=$(cd -- "$(dirname -- "$0")/.." && pwd)
packages=(numpy==2.5.5 capstone==5.0.9 lz4==4.4.5 zstandard==0.26.0 certifi==2026.11.20)
python_url=https://github.com/astral-sh/python-build-standalone/releases/download/20261215/cpython-3.13.18%2B20261215-x86_64-unknown-linux-gnu-install_only_stripped.tar.gz
python_sha=ff74eb4cbfedf13968cb04545b4626bbcd1c05bf976f7dbaa625cb5143ef44b7
runtime_url=https://github.com/AppImage/type2-runtime/releases/download/20251108/runtime-x86_64
runtime_sha=2fca8b443c92510f1483a883f60061ad09b46b978b2631c807cd873a47ec260d

out="$root/dist"
tmp=$(mktemp -d)
trap 'rm -rf -- "${tmp:?}"' EXIT
app="$tmp/AppDir"
mkdir -p "$out" "$app/app" "$app/bin" "$app/llvm/bin" "$app/llvm/lib"

get() {   # url, sha256, file
    curl -sSfL --retry 3 --retry-all-errors -o "$3" "$1"
    echo "$2  $3" | sha256sum -c - >/dev/null || { echo "wrong checksum: $1" >&2; exit 1; }
}

# --- our scripts: only files that are in Git, so nothing local can slip in
git -C "$root" archive HEAD builder scripts src title LICENSE | tar -x -C "$app/app"
version=$(sed -n 's/^#define VERSION "\(.*\)"/\1/p' "$root/src/runtime/log_hle.c")
[[ -n $version ]]
echo "$version $(git -C "$root" rev-parse HEAD)" > "$app/app/VERSION"

# --- Python and the translator's packages
get "$python_url" "$python_sha" "$tmp/python.tar.gz"
tar -xf "$tmp/python.tar.gz" -C "$app"
"$app/python/bin/python3" -m pip install --quiet --disable-pip-version-check --no-compile --only-binary=:all: "${packages[@]}"
cp "$("$app/python/bin/python3" -c 'import certifi; print(certifi.where())')" "$app/cacert.pem"
rm -rf "$app"/python/lib/python3.13/{test,idlelib,ensurepip} "$app"/python/{include,share}

# --- LLVM 18, zstd, and every library they need except glibc itself
llvm=/usr/lib/llvm-18
for tool in clang ld.lld llvm-nm llvm-objcopy; do cp -L "$llvm/bin/$tool" "$app/llvm/bin/$tool"; done
mkdir -p "$app/llvm/lib/clang/18"
cp -RL "$llvm/lib/clang/18/include" "$app/llvm/lib/clang/18/include"
cp -L "$(command -v zstd)" "$app/bin/zstd"
ldd "$app"/llvm/bin/* "$app/bin/zstd" | awk '$2 == "=>" && $3 ~ /^\// {print $3}' | sort -u | while read -r lib; do
    case $(basename "$lib") in
        libc.so.* | libm.so.* | libdl.so.* | libpthread.so.* | librt.so.* | libresolv.so.*) ;;
        *) cp -L "$lib" "$app/llvm/lib/" ;;
    esac
done
chmod -R u+w "$app/llvm" "$app/bin"
patchelf --set-rpath '$ORIGIN/../lib' "$app"/llvm/bin/*
patchelf --set-rpath '$ORIGIN/../llvm/lib' "$app/bin/zstd"
for lib in "$app"/llvm/lib/*.so*; do patchelf --set-rpath '$ORIGIN' "$lib"; done
mkdir -p "$app/licenses"
for p in clang-18 lld-18 llvm-18 zstd; do cp -L "/usr/share/doc/$p/copyright" "$app/licenses/$p.txt"; done

# --- the AppImage: a small loader followed by a compressed file system
install -m 755 "$root/packaging/AppRun" "$app/AppRun"
cp "$root/packaging/Wild2Recomp.desktop" "$app/"
cp "$root/title/sce_sys/icon0.png" "$app/wild2recomp.png"
ln -s wild2recomp.png "$app/.DirIcon"
get "$runtime_url" "$runtime_sha" "$tmp/runtime"
mksquashfs "$app" "$tmp/files" -comp zstd -Xcompression-level 19 -root-owned -noappend -quiet -no-progress
cat "$tmp/runtime" "$tmp/files" > "$out/Wild2Recomp-x86_64.AppImage"
chmod +x "$out/Wild2Recomp-x86_64.AppImage"
ls -lh "$out/Wild2Recomp-x86_64.AppImage"
