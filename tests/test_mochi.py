#!/usr/bin/env python3
"""Test on a computer what the app without game code adds: tools/venv/bin/python -B tests/test_mochi.py

Everything runs on data made up here. With a finished build in work/, its own radar data and size tables are checked too."""
import json
import os
import struct
import subprocess
import sys
import tempfile
import types

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
WORK, MOCHI = os.path.join(ROOT, "work"), os.environ.get("MOCHI_BUILDER") or os.path.join(ROOT, "..", "MochiBuilder")
sys.path[:0] = [os.path.join(ROOT, "scripts"), os.path.join(ROOT, "scripts", "mochi")]
import merge_rstb  # noqa: E402
import radar_data  # noqa: E402
sys.modules["_lift"] = types.SimpleNamespace(unyaz0=merge_rstb.yaz0_decode, unzstd=radar_data.unzstd)   # (the PS5 has faster ones)
import game  # noqa: E402

pack = lambda data: merge_rstb.yaz0_encode(data, bytes(8))


# --- a dump with everything the radar needs, in the game's formats ----------------------------------------------------
def byml(root):
    """A little BYML writer, enough for these files"""
    keys, texts = set(), set()

    def visit(v):
        if isinstance(v, dict):
            keys.update(v)
            [visit(x) for x in v.values()]
        elif isinstance(v, list):
            [visit(x) for x in v]
        elif isinstance(v, str):
            texts.add(v)
    visit(root)
    keys, texts, out = sorted(keys), sorted(texts), bytearray(16)
    u24 = lambda n: n.to_bytes(3, "little")

    def table(strings):
        at, offsets, data = len(out), [], b""
        for s in strings:
            offsets.append(4 + 4 * (len(strings) + 1) + len(data))
            data += s.encode() + b"\0"
        offsets.append(4 + 4 * (len(strings) + 1) + len(data))
        out.extend(b"\xc2" + u24(len(strings)) + struct.pack("<%dI" % len(offsets), *offsets) + data)
        out.extend(bytes(-len(out) % 4))
        return at if strings else 0
    tables = table(keys), table(texts)

    def value(v):
        if isinstance(v, str):
            return 0xa0, texts.index(v)
        if isinstance(v, bool):
            return 0xd0, int(v)
        if isinstance(v, int):
            return 0xd3, v
        if isinstance(v, float):
            return 0xd2, struct.unpack("<I", struct.pack("<f", v))[0]
        kids = [value(x) for x in (v.values() if isinstance(v, dict) else v)]
        at = len(out)
        if isinstance(v, dict):
            out.extend(b"\xc1" + u24(len(v)))
            for k, (kind, raw) in zip(v, kids):
                out.extend(u24(keys.index(k)) + bytes([kind]) + struct.pack("<I", raw))
        else:
            out.extend(b"\xc0" + u24(len(v)) + bytes(k for k, _ in kids))
            out.extend(bytes(-len(out) % 4) + b"".join(struct.pack("<I", raw) for _, raw in kids))
        return (0xc1 if isinstance(v, dict) else 0xc0), at
    _, at = value(root)
    out[:16] = struct.pack("<2sHIII", b"YB", 2, *tables, at)
    return bytes(out)


def sarc(files):
    names, nodes, data = b"", b"", b""
    for name, content in files.items():
        nodes += struct.pack("<IIII", 0, 1 << 24 | len(names) // 4, len(data), len(data) + len(content))
        names += (name.encode() + b"\0").ljust((len(name) + 4) & ~3, b"\0")
        data += content.ljust((len(content) + 3) & ~3, b"\0")
    at = 0x20 + len(nodes) + 8 + len(names)
    head = struct.pack("<4sHHIIHH", b"SARC", 0x14, 0xfeff, at + len(data), at, 0x100, 0) + struct.pack("<4sHHI", b"SFAT", 12, len(files), 101)
    return head + nodes + struct.pack("<4sHH", b"SFNT", 8, 0) + names + data


def msbt(texts):
    labels, raw, offsets = b"", b"", []
    for i, (label, text) in enumerate(texts.items()):
        labels += bytes([len(label)]) + label.encode() + struct.pack("<I", i)
        offsets.append(4 + 4 * len(texts) + len(raw))
        raw += b"\x0e\0\0\0\x03\0\x02\0\xff\xff" + text.encode("utf-16-le") + b"\0\0"   # (a control code first)
    part = lambda tag, b: struct.pack("<4sI8x", tag, len(b)) + b.ljust((len(b) + 15) & ~15, b"\xab")
    return struct.pack("<8sHHHH", b"MsgStdBn", 0xfeff, 0, 0x301, 2).ljust(0x20, b"\0") + part(
        b"LBL1", struct.pack("<III", 1, len(texts), 12) + labels) + part(b"TXT2", struct.pack("<I%dI" % len(offsets), len(texts), *offsets) + raw)


def nup(path, titles):
    """titles: [(id, {path in the romfs: (bytes, codec)})]; codec 0 raw, 1 Zstandard, 2 packed without saying so"""
    strings, blob, records, dirs, children = b"", b"", [], [], []

    def text(s):
        nonlocal strings
        strings += s.encode()
        return len(strings) - len(s.encode()), len(s.encode())
    heads = []
    for number, (title, files) in enumerate(titles):
        tree = {}
        for name, content in files.items():
            *folders, last = name.split("/")
            node = tree
            for f in folders:
                node = node.setdefault(f, {})
            node[last] = content

        def add(name, node):
            nonlocal blob
            me = len(dirs)
            dirs.append(None)
            kids = []
            for n, v in node.items():
                if isinstance(v, dict):
                    kids.append(("d", add(n, v)))
                    continue
                data, codec = v
                stored = subprocess.run(["zstd", "-qc"], input=data, capture_output=True, check=True).stdout if codec else data
                records.append(struct.pack("<IIQQQ32sB15x", *text(n), len(data), (1 << 20) + len(blob), len(stored) if codec == 1 else len(data), b"", codec == 1))
                kids.append(("f", len(records) - 1))
                blob += stored + b"#" * 7
            dirs[me] = (*text(name), len(children), len(kids))
            children.extend(kids)
            return me
        heads.append(struct.pack("<QIIII40x", title, 0, 0xffffffff, add("romfs", tree) if files else 0xffffffff, number))
    tables = b"".join(heads) + b"".join(struct.pack("<IIIIQ", *d, 0) for d in dirs) + b"".join(records)
    tables += b"".join(struct.pack("<I", i if k == "d" else len(dirs) + i) for k, i in children)
    toc = struct.pack("<4sIQQQQ8x", b"TOC\1", len(titles), len(dirs), len(records), 0x30 + len(tables), len(strings)) + tables + strings
    with open(path, "wb") as f:
        f.write((struct.pack("<4s60xQ56x", b"NUP\1", (1 << 20) + len(blob)) + toc).ljust(1 << 20, b"\0") + blob)


def rstb(sizes):
    return b"RSTB" + struct.pack("<II", len(sizes), 1) + b"".join(struct.pack("<II", *s) for s in sizes.items()) + b"name".ljust(128, b"\0") + struct.pack("<I", 7)


def check_dump(folder, combined=False):
    korok = {"UnitConfigName": "Npc_HiddenKorokGround", "HashId": 3000000001, "Translate": [10.04, 5.0, -20.06]}
    door = {"UnitConfigName": "LocationTag", "HashId": 5, "Translate": [1.0, 2.0, 3.0], "!Parameters": {"SaveFlag": "Location_Dungeon007"}}
    mark = {"SaveFlag": "Location_Dungeon007", "Translate": {"X": 100.0, "Y": 0.0, "Z": -200.0}}
    flags = byml({"bool_data": [{"DataName": n} for n in ("IsRegisteredPictureBook_Enemy_A", "IsRegisteredPictureBook_Enemy_SandwormR", "Other")],
                  "s32_data": [{"DataName": n} for n in ("Location_Tower01", "Location_Dungeon007", "KillA")]})
    boot = sarc({"GameData/gamedata.ssarc": pack(sarc({"/bool.bgdata": flags})),
                 "Ecosystem/LevelSensor.sbyml": pack(byml({"flag": [{"name": "KillA", "point": 2.5}]}))})
    usen = sarc({"Message/Msg_USen.product.ssarc": pack(sarc({"StaticMsg/Dungeon.msbt": msbt({"Dungeon007": "Oman Au Shrine"})}))})
    old, new = rstb({1: 100, 2: 200, 3: 300}), rstb({1: 150, 2: 100, 4: 400})
    base = {"Map/MainField/A-1/A-1_Dynamic.smubin": (pack(byml({"Objs": [korok, door]})), 0), "Pack/Bootup.pack": (boot, 1),
            "Pack/Bootup_USen.pack": (usen, 2), game.SIZE_TABLE: (pack(old), 1)}
    dlc = {"Pack/AocMainField.pack": (sarc({"Map/MainField/Static.smubin": pack(byml({"LocationMarker": [mark]}))}), 0)}
    for name, extra, where, pictures in (("without DLC", [], [1.0, 3.0, "Oman Au"], ["IsRegisteredPictureBook_Enemy_A"]),
                                         ("with DLC", [(0x01007EF00011F001, {}), (0x01007EF00011F002, dlc)], [100.0, -200.0, "Oman Au"],
                                          ["IsRegisteredPictureBook_Enemy_A", "IsRegisteredPictureBook_Enemy_SandwormR"])):
        path, out = os.path.join(folder, "a.nup"), os.path.join(folder, "files")
        edition = {"System/Version.txt": (b"1.9.0", 0)}
        titles = [(game.NS2, {**base, **edition})] if combined else [(game.BASE, base), (game.NS2, edition)]
        nup(path, titles + [(game.UPGRADE, {game.SIZE_TABLE: (pack(new), 0)})] + extra)
        want = {"shrines": {"Clear_Dungeon007": where}, "koroks": {"MainField_Npc_HiddenKorokGround_3000000001": [10.0, -20.1]},
                "places": ["Location_Tower01"], "pictures": pictures, "level": [["KillA", 2.5]]}
        have = radar_data.collect(radar_data.Dump(path))
        assert have == want, have
        os.makedirs(out, exist_ok=True)
        game.files(path, out)
        with open(out + "/size-table.bin", "rb") as f:
            assert merge_rstb.yaz0_decode(f.read()) == rstb({1: 150, 2: 200, 4: 400})
        print("fine: a dump", name)
    return out


# --- the C side: prepare.c and radar_file.h ---------------------------------------------------------------------------
PROGRAM = """
#include "radar_file.h"
#include <stdarg.h>
int game_prepare(const char *files);
void game_log(const char *f, ...) { va_list l; va_start(l, f); vfprintf(stderr, f, l); fputc('\\n', stderr); va_end(l); }
int main(int n, char **v) {
    if (!game_prepare(v[1])) return puts("no"), 0;
    for (int i = 0; i < RADAR_POINTS; i++) printf("%u %.1f %.1f %d\\n", radar_points[i].hash, radar_points[i].x, radar_points[i].z, radar_points[i].shrine);
    for (int i = 0; i < LEVELS; i++) printf("%u %.1f\\n", level_points[i].hash, level_points[i].point);
    for (int i = 0; i < PLACES; i++) printf("%u\\n", place_hash[i]);
    for (int i = 0; i < PICTURES; i++) printf("%u\\n", picture_hash[i]);
    for (int i = 0; i < RADAR_NAMES; i++) printf("%s\\n", shrine_names[i]);
    return 0;
}
"""


def program(folder):
    with open(folder + "/main.c", "w") as f:
        f.write(PROGRAM)
    split = os.path.join(ROOT, "src", "split")
    subprocess.run(["cc", "-g", "-Wall", "-Wextra", "-Werror", "-Wno-unused-parameter", "-fsanitize=address,undefined", '-DDATA_DIR="%s/data"' % folder, "-I", split, "-I",
                    os.path.join(MOCHI, "game"), folder + "/main.c", split + "/prepare.c", "-o", folder + "/main"], check=True)
    return lambda files: subprocess.run([folder + "/main", files], capture_output=True, text=True, check=True)


def expected(data):
    names, points, places, pictures, level = radar_data.tables(data)
    lines = ["%u %.1f %.1f %d" % p for p in points] + ["%u %.1f" % l for l in level] + ["%u" % h for h in places + pictures] + names
    return "\n".join(lines) + "\n"


def check_c(folder, files):
    run, target = program(folder), folder + "/data/mods/wild2recomp-rstb/romfs/" + game.SIZE_TABLE
    first = run(files)
    assert "Oman Au" in first.stdout and "in the mods folder" in first.stderr, first
    with open(files + "/size-table.bin", "rb") as a, open(target, "rb") as b:
        assert a.read() == b.read()
    assert "mods folder" not in run(files).stderr   # there already
    with open(target, "wb") as f:
        f.write(b"an older one")
    assert "in the mods folder" in run(files).stderr
    with open(files + "/radar.bin", "rb") as f:
        whole = f.read()
    for name, data in (("cut", whole[:-1]), ("longer", whole + b"\0"), ("empty", b""), ("another file", b"x" * 9000), ("a bad count", whole[:4] + b"\xff" * 16 + whole[20:]),
                       ("a bad shrine", radar_data.binary({"shrines": {}, "koroks": {}, "places": [], "pictures": [], "level": []})[:4] + struct.pack("<4I", 1, 0, 0, 0)
                        + bytes(137 * 32) + struct.pack("<Iffi", 1, 0, 0, 999))):
        with open(files + "/radar.bin", "wb") as f:
            f.write(data)
        assert run(files).stdout == "no\n", name
    os.remove(files + "/radar.bin")
    assert run(files).stdout == "no\n"
    print("fine: the files on the PS5's side, whole and damaged")
    if os.path.exists(WORK + "/radar.json"):
        with open(WORK + "/radar.json", encoding="utf-8") as f:
            data = json.load(f)
        with open(files + "/radar.bin", "wb") as f:
            f.write(radar_data.binary(data))
        assert run(files).stdout == expected(data)
        print("fine: the real radar data, %d points" % (len(data["shrines"]) + len(data["koroks"])))


def check_real_table():
    names = [os.path.join(WORK, "rstb", n + ".srsizetable") for n in ("base", "upgrade", "ResourceSizeTable.product")]
    if all(map(os.path.exists, names)):
        base, upgrade, merged = (open(n, "rb").read() for n in names)
        assert game.size_table(base, upgrade) == merged
        print("fine: the real size table is the one the build on a computer made")


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as t:
        check_c(t, check_dump(t))
    with tempfile.TemporaryDirectory() as t:
        check_dump(t, combined=True)
    check_real_table()
