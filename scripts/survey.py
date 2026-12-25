#!/usr/bin/env python3
"""Phase 2: get to know the Switch 2 binary before translating it. Reads work/ns2/exefs and prints numbers.

Usage:  python3 -I -B scripts/survey.py [exefs folder]

No game code is translated or saved. The NSO loader comes from ps5-kit.
"""
import collections
import glob
import os
import re
import subprocess
import sys

kit = os.path.join(os.environ.get("PS5_KIT") or os.path.expanduser("~/ps5-kit"), "kit", "src")
for part in ("nx2", "third_party/a64-kit/tools"):
    sys.path.insert(0, os.path.join(kit, part))
import nso2  # noqa: E402,F401  (DT_RELR Switch 2)
import nso  # noqa: E402

root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
exefs = sys.argv[1] if len(sys.argv) > 1 else os.path.join(root, "work", "ns2", "exefs")
modules = nso.load_exefs(exefs)
if not modules:
    sys.exit("no modules in " + exefs)

print(f"{'module':8} {'code MB':>7} {'rodata':>7} {'data':>6} {'bss':>7} {'funcs':>8}")
for m in modules:
    size = {name: n for _, n, name in m.segments}
    mb = 1 / 1048576
    print(f"{m.name:8} {size['.text'] * mb:7.1f} {size['.rodata'] * mb:7.1f} "
          f"{size['.data'] * mb:6.1f} {m.bss_size * mb:7.1f} {len(m.eh_funcs):8}")

# Symbols the game (main, subsdk*) asks of other modules.
game = [m for m in modules if m.name == "main" or m.name.startswith("subsdk")]
own = {s["name"] for m in game for s in m.symbols if s["defined"]}
wanted = sorted({s["name"] for m in game for s in m.symbols if s["name"] and not s["defined"]} - own)

cxxfilt = "/opt/homebrew/opt/llvm@18/bin/llvm-cxxfilt"
if not os.path.exists(cxxfilt):
    cxxfilt = "llvm-cxxfilt-18"
plain = subprocess.run([cxxfilt, "-n"], input="\n".join(wanted), capture_output=True, text=True, check=True).stdout.split("\n")


def group(name):
    found = re.search(r"\bnn::(\w+)", name)
    if found:
        return "nn::" + found.group(1)
    if name.startswith("nvn"):
        return "nvn"
    return "C/C++ lain"


groups = collections.Counter(group(p) for _, p in zip(wanted, plain))
print(f"\nimports from the system: {len(wanted)} symbols")
for name, count in groups.most_common(18):
    print(f"  {name:22} {count:5}")

# NVN is loaded by name (bootstrap), so count it from the text in main.
main = next(m for m in modules if m.name == "main")
nvn = set(re.findall(rb"\x00(nvn[A-Z][A-Za-z0-9]+)(?=\x00)", bytes(main.image)))
print(f"\nNVN functions named in main: {len(nvn)}")

# Rough estimate: how many import symbols already have their name in the kit's runtime source.
known = set()
for path in glob.glob(os.path.join(kit, "**", "*.[ch]"), recursive=True) + glob.glob(os.path.join(kit, "**", "*.py"), recursive=True):
    with open(path, encoding="utf-8", errors="ignore") as source:
        known.update(re.findall(r"\b_Z[A-Za-z0-9_]{6,}", source.read()))
named = sum(1 for s in wanted if s in known)
print(f"\nimport symbols named in full in the kit's runtime source: {named} / {len(wanted)}")
