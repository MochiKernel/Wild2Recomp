"""Check every jump table (switch) in the game: did the lifter translate all of its branches?

The lifter sometimes gets a table's limit wrong and leaves branches out; the game only stops when such a branch is
actually taken. This script reads the tables straight from the image, compares them with the labels in the lifted code,
and saves the incomplete tables so that a second lift includes them (scripts/lift_patch.py).

    python3 -I scripts/jump_tables.py <work/lift/sa> <work/jump_tables.json>

Exit 0: no missing branches. Exit 3: the list was updated, lift again. The list is derived from the game: keep it in work/.
"""
import glob
import json
import os
import struct
import sys

BASE = 0x80000000


def signed(value, bits):
    return value - (1 << bits) if value >> (bits - 1) else value


def tables(image, start, end):
    """(br address, targets) for every `br` that reads a table of bytes, halfwords or words."""
    words = struct.unpack_from("<%dI" % ((end - start) // 4), image, start - BASE)

    def constant(i, reg):
        """Last constant value of that register (ADR, or ADRP + ADD) within the 40 instructions before i."""
        pages, value = {}, None
        for k in range(max(0, i - 40), i):
            w, pc = words[k], start + 4 * k
            rd, rn = w & 31, (w >> 5) & 31
            if w & 0x1F000000 == 0x10000000:
                imm = signed(((w >> 5) & 0x7FFFF) << 2 | (w >> 29) & 3, 21)
                pages[rd] = (pc & ~0xFFF) + (imm << 12) if w >> 31 else pc + imm
                if rd == reg:
                    value = pages[rd]
            elif w & 0xFF800000 == 0x91000000 and rn in pages:
                pages[rd] = pages[rn] + (((w >> 10) & 0xFFF) << (12 if w & 0x400000 else 0))
                if rd == reg:
                    value = pages[rd]
        return value

    def masked(load, reg):
        """Possible index values when the index comes from an AND or UBFX (such tables have no `cmp` limit). Otherwise None."""
        for k in range(load - 1, max(0, load - 8), -1):
            w = words[k]
            if w & 31 != reg:
                continue
            if w & 0xFFC00000 == 0x53000000 and (w >> 16) & 63 <= (w >> 10) & 63:   # ubfx
                bits = ((w >> 10) & 63) - ((w >> 16) & 63) + 1
                return range(1 << bits) if bits <= 5 else None
            if w & 0xFFE0FC00 == 0x0A000000:   # and with a constant register (MOVZ)
                for other in ((w >> 16) & 31, (w >> 5) & 31):
                    for j in range(k - 1, max(0, k - 12), -1):
                        m = words[j]
                        if m & 31 == other and m & 0xFFE00000 == 0x52800000:
                            mask = (m >> 5) & 0xFFFF
                            return [v for v in range(mask + 1) if v & mask == v] if mask < 64 else None
            return None
        return None

    for i, w in enumerate(words):
        if w & 0xFFFFFC1F != 0xD61F0000:
            continue
        load = size = None
        for k in range(i - 1, max(0, i - 12), -1):
            size = {0x38600800: 1, 0x78600800: 2, 0xB8A00800: 4}.get(words[k] & 0xFFE00C00)
            if size:
                load = k
                break
        if load is None:
            continue
        table = constant(load, (words[load] >> 5) & 31)
        index = (words[load] >> 16) & 31
        if table is None:
            continue
        base = table
        if size != 4:
            adr = [(start + 4 * k, words[k]) for k in range(max(0, i - 12), i) if words[k] & 0x9F000000 == 0x10000000]
            if not adr:
                continue
            pc, a = adr[-1]
            base = pc + signed(((a >> 5) & 0x7FFFF) << 2 | (a >> 29) & 3, 21)
        count, same = None, False
        for k in range(i - 1, max(0, i - 60), -1):
            if words[k] & 0x7F80001F == 0x7100001F:   # cmp register, #limit
                imm = ((words[k] >> 10) & 0xFFF) + 1
                same = (words[k] >> 5) & 31 == index
                if same or count is None:
                    count = imm
                if same:
                    break
        values = None if same else masked(load, index)   # there is a `cmp` on that index: its limit is the right one
        if values is None:
            if not count or count > 512:
                continue
            values = range(count)
            exact = False
        else:
            exact = True
        targets = []
        for k in values:
            at = table - BASE + k * size
            entry = int.from_bytes(image[at:at + size], "little", signed=size == 4)
            target = base + (entry if size == 4 else entry * 4)
            br = start + 4 * i
            if not (start <= target < end and target % 4 == 0 and abs(target - br) <= 0x20000):
                break
            targets.append(target)
        if targets:
            yield start + 4 * i, sorted(set(targets)), exact


def main():
    sa, out = sys.argv[1], sys.argv[2]
    with open(os.path.join(sa, "image", "image.bin"), "rb") as f:
        image = f.read()
    with open(os.path.join(sa, "image", "image.json"), encoding="utf-8") as f:
        info = json.load(f)
    labels = set()
    for path in glob.glob(os.path.join(sa, "gen", "code_*.c")):
        with open(path, encoding="utf-8") as f:
            for line in f:
                if line.startswith("L_"):
                    labels.add(int(line[2:line.index(":")], 16))
                elif line.startswith("void f_") and line.rstrip().endswith("{"):
                    labels.add(int(line[7:line.index("(")], 16))
    known = {}
    if os.path.exists(out):
        with open(out, encoding="utf-8") as f:
            known = json.load(f)
    total, broken, added = 0, [], 0
    for module in info["modules"]:
        for segment in module["segments"]:
            if segment["name"] != ".text":
                continue
            for br, targets, exact in tables(image, segment["addr"], segment["addr"] + segment["size"]):
                total += 1
                missing = [t for t in targets if t not in labels]
                # An existing label does not prove that the switch at this `br` has the case. The lifter always truncates AND/UBFX
                # tables, so their targets are always listed.
                if not missing and not exact:
                    continue
                if missing:
                    broken.append((module["name"], br, len(missing)))
                if known.get(str(br)) != targets:
                    known[str(br)] = targets
                    added += 1
    print("jump tables: %d checked, %d still missing branches" % (total, len(broken)))
    for name, br, count in broken[:20]:
        print("  %s br %#x: %d missing branches" % (name, br, count))
    with open(out, "w", encoding="utf-8") as f:
        json.dump(known, f)
    if added:
        return 3
    if broken:
        print("that table is already listed but the lifter still leaves it out")
    return 0


if __name__ == "__main__":
    sys.exit(main())
