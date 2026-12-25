#!/usr/bin/env python3
"""Extract only the Switch 2 Edition exefs from a .nup dump into work/ (ignored by Git).

Usage:  python3 -I -B scripts/extract_exefs.py <dump.nup> [folder]

The dump is opened read-only. The .nup reader comes from ps5-kit (kit/src/nx2/nup.py).
"""
import os
import sys

kit = os.environ.get("PS5_KIT") or os.path.expanduser("~/ps5-kit")
sys.path.insert(0, os.path.join(kit, "kit", "src", "nx2"))
import nup  # noqa: E402

if len(sys.argv) < 2:
    sys.exit(__doc__)
root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
out = sys.argv[2] if len(sys.argv) > 2 else os.path.join(root, "work", "ns2")

package = nup.Nup(sys.argv[1])
# Switch 2 Edition title IDs start with 04; Switch 1 IDs start with 01.
switch2 = [t for t in package.titles if t["id"] >> 56 == 0x04]
if len(switch2) != 1:
    sys.exit("this dump does not contain exactly one Switch 2 Edition title")
nup.extract(package, switch2[0], out, only="exefs")
