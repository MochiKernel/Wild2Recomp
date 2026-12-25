"""Patch the COPY of the lifter (work/kit-src), not the original ps5-kit.

The lifter sometimes reads only part of a jump table (switch): the branches left out are not translated and the game
stops ("indirect jump to an address with no function"), for example after the Sheikah Slate scene. This patch adds the
targets listed by scripts/jump_tables.py. Extra branches are harmless, missing ones crash.

    python3 -I scripts/lift_patch.py <work/kit-src/nx2/lift_fixes.py> <work/jump_tables.json>
"""
import sys

PATCH = '''

_perounce_install = install


def install():
    import json, os
    _perounce_install()
    inner = a64_lift.Lifter.jump_table
    extra = {}
    if os.path.exists(%r):
        with open(%r, encoding="utf-8") as f:
            extra = {int(br): targets for br, targets in json.load(f).items()}

    def jump_table(self, br_pc, reg, window=32):
        out = inner(self, br_pc, reg, window)
        more = extra.get(br_pc)
        if not more:
            return out
        return list(out or []) + [t for t in more if t not in (out or [])]

    a64_lift.Lifter.jump_table = jump_table
'''

path, tables = sys.argv[1], sys.argv[2]
with open(path, encoding="utf-8") as f:
    source = f.read()
if "_perounce_install" not in source:
    with open(path, "w", encoding="utf-8", newline="\n") as f:
        f.write(source + PATCH % (tables, tables))
