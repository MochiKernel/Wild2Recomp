#!/usr/bin/env python3
"""Phase 4: compile the translated code, link it with the ps5-kit runtime and package it.

Usage:  python3 -I -B scripts/build_game.py [--jobs 8] [--memory 10]

All output goes to work/ (derived from the game: do not commit or upload it).
The compile, link and package steps come straight from the kit's ref/pipeline.py.
"""
import argparse
import json
import os
import shutil
import sys

root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
base = os.environ.get("PS5_KIT") or os.path.expanduser("~/ps5-kit")
sys.path.insert(0, os.path.join(base, "ref"))
import pipeline  # noqa: E402
sys.path.insert(0, os.path.join(root, "scripts"))
import runtime_patch  # noqa: E402
from app_name import APP_DIR  # noqa: E402

args = argparse.ArgumentParser()
args.add_argument("--jobs", type=int, default=8)
args.add_argument("--memory", type=int, default=10, help="memory limit for compiling, GB")
args.add_argument("--nup", default=APP_DIR + "/The Legend of Zelda_ BOTW[01007EF00011E000].nup", help="path of the .nup dump on the PS5")
args.add_argument("--trace", action="store_true", help="diagnosis: also write every file opened to log.txt")
args = args.parse_args()

kit = os.path.join(base, "kit")
info = json.load(open(os.path.join(kit, "kit.json")))
info["title_id"] = json.load(open(os.path.join(root, "title", "sce_sys", "param.json")))["titleId"]
# The kit compiles game code with -O1. We use -O2 to cut CPU time per frame (aiming for 60 fps). To go back: PERO_GAME_OPT=-O1.
info["game_flags"] = [os.environ.get("PERO_GAME_OPT", "-O2") if f == "-O1" else f for f in info["game_flags"]]
work = os.path.join(root, "work")
gen = os.path.join(work, "lift", "sa", "gen")
if not os.path.exists(os.path.join(gen, "a64_table.c")):
    sys.exit("run scripts/lift.sh first")

llvm = next(d for d in (os.environ.get("WILD2_LLVM"), "/opt/homebrew/opt/llvm@18/bin", "/usr/lib/llvm-18/bin") if d and os.path.isdir(d))
native = os.path.join(root, "tools", "bin", "ps5-native-tool")
if sys.platform == "linux":
    native = os.path.join(base, "tools", "bin", "ps5-native-tool")   # the kit's own, a static Linux program
clang, lld, nm = (os.path.join(llvm, n) for n in ("clang", "ld.lld", "llvm-nm"))

try:
    objects = pipeline.compile_game(kit, info, work, gen, clang, args.jobs, args.memory)
    # Our .nup reader (with add-on content) replaces the one in the kit.
    replaced, hle_objs = runtime_patch.build(root, kit, info, work, gen, clang)
    info["objects"] = [replaced.get(n, n) for n in info["objects"]]
    elf = pipeline.link(kit, info, work, objects + hle_objs, lld, nm)
    app = pipeline.title(kit, info, work, elf, native, os.path.join(work, "out"), "base")
except pipeline.Stop as error:
    sys.exit("STOP: %s" % error)

# Our identity and artwork override what comes with the kit.
ours = json.load(open(os.path.join(root, "title", "sce_sys", "param.json")))
name = os.path.join(root, "title-local", "title-name.txt")   # your own name for the tile, if you want one
if os.path.exists(name):
    with open(name, encoding="utf-8") as f:
        ours["localizedParameters"]["en-US"]["titleName"] = f.read().strip()
path = os.path.join(app, "sce_sys", "param.json")
ours["attribute3"] = json.load(open(path))["attribute3"]
for folder in ("title", "title-local"):
    art = os.path.join(root, folder, "sce_sys")
    if os.path.isdir(art):
        shutil.copytree(art, os.path.join(app, "sce_sys"), dirs_exist_ok=True)
pictures = [os.path.join(app, "sce_sys", n) for n in ("pic0.dds", "pic1.dds")]
if os.path.exists(pictures[0]) and not os.path.exists(os.path.join(root, "title-local", "sce_sys", "pic1.dds")):
    shutil.copyfile(*pictures)   # the console wants both; the repository keeps one
with open(path, "w", encoding="utf-8") as target:
    json.dump(ours, target, indent=2)
# The kit runtime only looks for its own Ocarina of Time dump, and longshot_env.txt rejects values that contain a path.
# hookshot_test_env.txt accepts anything, but it REPLACES longshot_env.txt: copy all of its lines.
with open(os.path.join(app, "longshot_env.txt"), encoding="utf-8") as env:
    lines = env.read()
with open(os.path.join(app, "hookshot_test_env.txt"), "w", encoding="utf-8", newline="\n") as env:
    for old, new in (("RX_VK_TEX_MAX_DIM=512", "RX_VK_TEX_MAX_DIM=1024"), ("RX_VK_TEX_SKIP_MB=2", "RX_VK_TEX_SKIP_MB=16")):
        lines = lines.replace(old, new)   # the kit profile still has the old limit: BotW textures look blocky at 512
    env.write(lines + "HOS_PS5_NUP=%s\n" % args.nup)
    env.write("RX_VK_GPU_UNSWIZZLE=0\n")   # the kit's GPU shader uses the Switch 2 layout: use the CPU (src/runtime/tiling_hle.c)
    env.write("HOS_MODS=%s/mods\n" % APP_DIR)   # merged size table (scripts/merge_rstb.py)
    # Follow the present interval the game asks for (2 = 30 fps). The kit forces 1 (for OoT, which keeps time by the clock),
    # and BotW then runs too fast whenever frames come out quicker than requested.
    env.write("HOS_GAME_INTERVAL=1\n")
    # 1440p (2K) output: forced here because longshot_options.ini on the PS5 still says 1920x1080.
    env.write("HOS_OUTPUT_RES=2560x1440\nHOS_PS5_DISPLAY=2560x1440\n")
    # the kit rejects a submit when 16 frames are waiting; BotW's movie library drops rejected frames (the video skips)
    env.write("HOS_VIDEO_INPUT_LIMIT=0\n")
    # BotW's video is drawn and then goes through the upscaler chain (10 programs); the kit drops that chain on AMD GPUs -> black screen
    env.write("RX_VK_NETWORK_KEEP=all\n")
    # Load each program when the game makes it. After a first session with an empty shader cache the kit switches to loading all
    # of them before the title: 75 s at every start, and one pipeline that never finished (button icons were missing after it).
    env.write("RX_VK_LOAD=create\n")
    # Record big command buffers on 4 threads. Busy fields went from 28 to 36 fps (render thread submits 22 -> 11 ms a frame).
    # Replaces RX_VK_RECORDER=thread: the kit allows only one of the two. If graphics break, remove this line.
    env.write("RX_VK_PARALLEL=4\n")
    # Performance (measured with the kit's sampler): a separate render thread, so drawing is not translated while holding the
    # game's display lock, and frame generation is off (the render thread waited inside it, with no visible benefit).
    env.write("RX_VK_ASYNC=1\nRX_VK_FRAMEGEN=0\n")
    if args.trace:
        env.write("HOS_FS_TRACE=1\nHOS_PERO_DIAG=1\n")
print("done:", app)
