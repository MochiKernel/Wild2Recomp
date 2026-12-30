"""What Mochi Builder does for this game besides translating it (its builder/build_lift.py, Game, says when these run). It goes into the app
as mochi/port/game/, with the scripts it imports and tables.txt. The build on a computer does the same with lift.sh and builder/build.py."""
import json
import os

import _lift
import jump_tables
import merge_rstb
import radar_data
import splice

BASE, NS2, UPGRADE = 0x01007EF00011E000, 0x04007EF00011E001, 0x01007EF00011F003
SIZE_TABLE = "System/Resource/ResourceSizeTable.product.srsizetable"
left = list(splice.SPLICES)


def before(work):
    """The branches the lifter leaves out of some jump tables (lift_patch.py): tables.txt has the addresses, the image has the tables"""
    import a64_lift
    with open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "tables.txt")) as f:
        listed = [int(line, 16) for line in f if line.strip()]
    inner, extra = a64_lift.Lifter.jump_table, {}

    def read():
        folder = os.path.join(work, "sa", "image")
        with open(os.path.join(folder, "image.bin"), "rb") as f:
            image = f.read()
        with open(os.path.join(folder, "image.json"), encoding="utf-8") as f:
            info = json.load(f)
        text = [(s["addr"], s["addr"] + s["size"]) for m in info["modules"] for s in m["segments"] if s["name"] == ".text"]
        for br in listed:
            start, end = next((a, b) for a, b in text if a <= br < b)
            extra[br] = next(targets for _, targets, _ in jump_tables.tables(image, start, end, br))
        print("jump tables: %d completed" % len(extra))

    def jump_table(self, br_pc, reg, window=32):
        if not extra:
            read()
        out = inner(self, br_pc, reg, window)
        more = extra.get(br_pc)
        return list(out or []) + [t for t in more if t not in (out or [])] if more else out
    a64_lift.Lifter.jump_table = jump_table


def code(text):
    """Our calls in the game's functions (splice.py)"""
    for entry in list(left):
        new = splice.splice_text(text, *entry)
        if new is not None:
            text = new
            left.remove(entry)
    return text


def after():
    if left:
        raise ValueError("no place for %s" % ", ".join(entry[2] for entry in left))
    print("%d calls put in" % len(splice.SPLICES))


def files(nup, out):
    radar_data.unzstd, radar_data.unyaz0 = _lift.unzstd, _lift.unyaz0
    dump = radar_data.Dump(nup)
    base = BASE if BASE in dump.titles else NS2
    table = [dump.read(dump.titles.index(title), SIZE_TABLE) for title in (base, UPGRADE)]
    write(os.path.join(out, "size-table.bin"), size_table(*table))
    write(os.path.join(out, "radar.bin"), radar_data.binary(radar_data.collect(dump)))


def size_table(base, upgrade):
    merged, raised = merge_rstb.merge(_lift.unyaz0(base), _lift.unyaz0(upgrade))
    packed = merge_rstb.yaz0_encode(merged, upgrade[8:16])
    if _lift.unyaz0(packed) != merged:
        raise ValueError("the size table was not packed right")
    print("size table: %d entries raised, %d bytes" % (raised, len(packed)))
    return packed


def write(path, data):
    with open(path + ".part", "wb") as f:
        f.write(data)
    os.replace(path + ".part", path)
