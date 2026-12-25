#!/usr/bin/env python3
"""Check that every tool the builder needs works on this computer. No game file is needed.

Used by GitHub Actions on the AppImage (.github/workflows/appimage.yml), and by anyone whose build stops early."""
import json
import os
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
sys.path.insert(0, HERE)
import build  # noqa: E402

# the translator's packages and its two native helpers, loaded the way lift.py loads them
LIFTER = """
import os, sys
src = sys.argv[1]
sys.path[:0] = [os.path.join(src, "nx2"), os.path.join(src, "third_party", "a64-kit", "lift"), os.path.join(src, "third_party", "a64-kit", "tools")]
import numpy, capstone, lz4, zstandard
import a64emit, nup, zbic
text = a64emit.translate([(0x10000, 0x91000420)])[0][0]
assert "c->x[0]" in text, text
if sys.platform == "linux":   # the kit has this one only for Linux; our dump does not need it
    assert zbic.lib().zbic_selftest() == 0
print("translator: ADD X0, X1, #1 ->", text.strip())
"""


def out(*args):
    r = subprocess.run(args, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, errors="replace")
    if r.returncode:
        raise SystemExit("FAILED: %s\n%s" % (" ".join(args)[:300], r.stdout[-2000:]))
    return r.stdout


def main():
    for i in build.check(""):
        print("%-28s %s" % (i["name"], i["note"]))
        if i["ok"] is False:
            raise SystemExit("FAILED: " + i["name"])
    if build.WSL:
        import app
        name = "C:\\Games\\it's a \u00e9 test.nup"
        if app.powershell("[Console]::Write('%s')" % name.replace("'", "''")) != name:
            raise SystemExit("FAILED: Windows programs cannot be started from WSL")
        if app.wsl_path("-u", name) != "/mnt/c/Games/it's a \u00e9 test.nup":
            raise SystemExit("FAILED: wslpath")
        print("%-28s %s" % ("Windows", "PowerShell and paths work"))
    kit = os.path.join(build.get_kit(), "kit")
    python = build.get_tools(build.find_python())
    # the kit's helper is a Linux program; on a Mac, lift.sh leaves one compiled for the Mac in work/kit-src
    source = os.path.join(kit, "src") if build.LINUX else os.path.join(build.WORK, "kit-src")
    if os.path.isdir(source):
        print(out(python, "-I", "-B", "-c", LIFTER, source).strip())
    else:
        print("translator: not checked, it is prepared during the first build")

    with open(os.path.join(kit, "kit.json")) as f:
        info = json.load(f)
    clang, lld, nm, objcopy = (os.path.join(build.LLVM, n) for n in ("clang", "ld.lld", "llvm-nm", "llvm-objcopy"))
    print(out(clang, "--version").splitlines()[0])
    with tempfile.TemporaryDirectory() as tmp:
        ours, theirs, both = (os.path.join(tmp, n) for n in ("ours.o", "theirs.o", "both.o"))
        flags = [f.replace("{kit}", kit) for f in info["target_flags"]]
        out(clang, *flags, "-march=znver2", "-O2", "-c", os.path.join(ROOT, "src", "runtime", "log_hle.c"), "-o", ours)
        out(objcopy, "--redefine-sym=ps5_klog_capture_stderr=pero_log_capture", os.path.join(kit, "obj", "host_ps5_platform.o"), theirs)
        out(lld, "-r", ours, theirs, "-o", both)
        names = out(nm, both)
        if " T pero_log_capture" not in names or "ps5_klog_capture_stderr" in names:
            raise SystemExit("FAILED: the linked file does not hold our function")
    print("compiler and linker: make PS5 code")

    native = os.path.join(os.path.dirname(kit), "tools", "bin", "ps5-native-tool") if build.LINUX else \
        os.path.join(ROOT, "tools", "bin", "ps5-native-tool")
    r = subprocess.run([native], stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, errors="replace")
    if "ps5-native-tool" not in r.stdout:
        raise SystemExit("FAILED: ps5-native-tool does not run: " + r.stdout[-500:])
    print("ps5-native-tool: runs\nAll tools work on this computer.")


if __name__ == "__main__":
    try:
        main()
    except build.Stop as error:
        sys.exit("FAILED: %s" % error)
