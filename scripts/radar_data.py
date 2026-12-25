#!/usr/bin/env python3
"""Build the radar and Zelda Notes data straight from your own .nup dump (read only): Shrine/Korok coordinates, Shrine
names, the lists of location and Compendium flags, and the enemy level score table (LevelSensor).

usage: python3 -I scripts/radar_data.py <dump.nup> <output.json>

Korok flag name = MainField_<actor name>_<HashId>, the same as the game saves. Shrines come from LocationMarker, which
only exists in the DLC. Without DLC: the 120 Shrines come from map objects of the base game, and DLC enemies are removed
from the Compendium. The output is game data: keep it in work/ (git-ignored), do not commit it."""
import json
import re
import struct
import sys

import zstandard

nup = open(sys.argv[1], "rb")


def pull(off, n):
    nup.seek(off)
    return nup.read(n)


# --- .nup index -------------------------------------------------------------------------------------------------------
head = pull(0, 0xb0)
assert head[:4] == b"NUP\x01" or head[:3] == b"NUP", "not a .nup file"
nt, nd, nf, soff, ssz = struct.unpack_from("<IQQQQ", head, 0x84)
m = pull(0, 0x80 + soff + ssz)
dirs_at = 0x80 + 0x30 + 0x40 * nt
files_at = dirs_at + 24 * nd
kids_at = files_at + 80 * nf
strings = m[0x80 + soff:]
dirs = [struct.unpack_from("<4I", m, dirs_at + 24 * i) for i in range(nd)]


def name(o, n):
    return strings[o:o + n].decode("utf-8")


def romfs_of(t):
    _, _, _, root, _ = struct.unpack_from("<QIIII", m, 0xb0 + 0x40 * t)
    files = {}
    if root >= nd:
        return files

    def walk(d, prefix):
        _, _, first, count = dirs[d]
        for k in struct.unpack_from("<%dI" % count, m, kids_at + 4 * first):
            if k < nd:
                walk(k, prefix + name(*dirs[k][:2]) + "/")
            else:
                at = files_at + 80 * (k - nd)
                no, nl, size, off, size2 = struct.unpack_from("<IIQQQ", m, at)
                files[prefix + name(no, nl)] = (size, off, size2, m[at + 64])

    walk(root, "")
    return files


def unzstd(data, cap):
    return zstandard.ZstdDecompressor().decompress(data, max_output_size=cap)


def contents(rec):
    size, off, size2, codec = rec
    return unzstd(pull(off, size2), size) if codec == 1 else pull(off, size)


# --- Yaz0, SARC, BYML -------------------------------------------------------------------------------------------------
def yaz0(d):
    if d[:4] != b"Yaz0":
        return d
    n = struct.unpack_from(">I", d, 4)[0]
    out = bytearray()
    i = 16
    while len(out) < n:
        code = d[i]
        i += 1
        for bit in range(7, -1, -1):
            if len(out) >= n:
                break
            if code >> bit & 1:
                out.append(d[i])
                i += 1
            else:
                a, b = d[i], d[i + 1]
                i += 2
                dist = ((a & 15) << 8 | b) + 1
                ln = a >> 4
                if ln == 0:
                    ln = d[i] + 0x12
                    i += 1
                else:
                    ln += 2
                s = len(out) - dist
                for k in range(ln):
                    out.append(out[s + k])
    return bytes(out)


def sarc(d):
    d = yaz0(d)
    if d[:4] != b"SARC":
        return
    e = "<" if d[6:8] == b"\xff\xfe" else ">"
    data_off = struct.unpack_from(e + "I", d, 0x0c)[0]
    n = struct.unpack_from(e + "H", d, 0x1a)[0]
    names_at = 0x20 + 16 * n + 8
    for i in range(n):
        _, attr, start, end = struct.unpack_from(e + "IIII", d, 0x20 + 16 * i)
        off = names_at + (attr & 0xffffff) * 4
        yield d[off:d.index(b"\0", off)].decode(), d[data_off + start:data_off + end]


def byml(d):
    d = yaz0(d)
    e = "<" if d[:2] == b"YB" else ">"
    u32 = lambda at: struct.unpack_from(e + "I", d, at)[0]
    u24 = lambda at: int.from_bytes(d[at:at + 3], "little" if e == "<" else "big")

    def table(at):
        if not at:
            return []
        out = []
        for i in range(u24(at + 1)):
            s = at + u32(at + 4 + 4 * i)
            out.append(d[s:d.index(b"\0", s)].decode("utf-8", "replace"))
        return out

    keys, values = table(u32(4)), table(u32(8))

    def node(kind, raw):
        if kind == 0xa0:
            return values[raw]
        if kind in (0xc0, 0xc1):
            return container(raw)
        if kind == 0xd0:
            return bool(raw)
        if kind == 0xd1:
            return struct.unpack(e + "i", struct.pack(e + "I", raw))[0]
        if kind == 0xd2:
            return struct.unpack(e + "f", struct.pack(e + "I", raw))[0]
        if kind == 0xd3:
            return raw
        if kind in (0xd4, 0xd5, 0xd6):
            return struct.unpack_from(e + {0xd4: "q", 0xd5: "Q", 0xd6: "d"}[kind], d, raw)[0]
        return None

    def container(at):
        kind, n = d[at], u24(at + 1)
        if kind == 0xc0:
            values_at = at + 4 + ((n + 3) & ~3)
            return [node(d[at + 4 + i], u32(values_at + 4 * i)) for i in range(n)]
        out = {}
        for i in range(n):
            entry = at + 4 + 8 * i
            out[keys[u24(entry)]] = node(d[entry + 3], u32(entry + 4))
        return out

    root = u32(12)
    return container(root) if root else {}


# --- collect ----------------------------------------------------------------------------------------------------------
def map_files(files):
    for path, rec in files.items():
        if re.search(r"(^|/)Map/MainField/.*(_Static|_Dynamic|Static)\.smubin$", path):
            yield path, contents(rec)
        elif path.endswith(("Pack/TitleBG.pack", "Pack/AocMainField.pack")):
            for inner, data in sarc(contents(rec)):
                if re.search(r"Map/MainField/.*(_Static|_Dynamic|Static)\.smubin$", inner):
                    yield inner, data


titles = {struct.unpack_from("<Q", m, 0xb0 + 0x40 * t)[0] for t in range(nt)}
DLC = {0x01007EF00011F001, 0x01007EF00011F002} <= titles
DLC_PICTURES = {"Enemy_Golem_Fire_R", "Enemy_SandwormR", "Priest_Boss_Normal"}
koroks, shrines, doors, read = {}, {}, {}, 0
for title in range(nt):
    for path, data in map_files(romfs_of(title)):
        tree = byml(data)
        read += 1
        for obj in tree.get("Objs", []):
            actor = obj.get("UnitConfigName", "")
            if actor.startswith("Npc_HiddenKorok"):
                x, _, z = obj["Translate"][:3]
                flag = "MainField_%s_%u" % (actor, obj["HashId"])
                koroks[flag] = [round(x, 1), round(z, 1)]
            door = re.match(r"Location_Dungeon(\d+)$", str((obj.get("!Parameters") or {}).get("SaveFlag", "")))
            if door and int(door.group(1)) < 120:   # tag at the Shrine entrance, close to its map icon; 120 and up = DLC
                x, _, z = obj["Translate"][:3]
                doors["Clear_Dungeon" + door.group(1)] = [round(x, 1), round(z, 1)]
        for mark in tree.get("LocationMarker", []):
            flag = mark.get("SaveFlag", "")
            number = re.match(r"Location_Dungeon(\d+)$", flag)
            if number:
                where = mark["Translate"]
                shrines["Clear_Dungeon%s" % number.group(1)] = [round(where["X"], 1), round(where["Z"], 1)]

if not DLC:
    shrines = doors

# --- Shrine names (the game's English text), flag lists, score table --------------------------------------------------
def newest(path):
    for title in range(nt - 1, -1, -1):
        files = romfs_of(title)
        if path in files:
            return contents(files[path])
    sys.exit("%s is not in the dump" % path)


def msbt(d):
    """label -> text; control codes in the text are removed."""
    e = "<" if d[8:10] == b"\xff\xfe" else ">"
    at, labels, texts = 0x20, {}, []
    for _ in range(struct.unpack_from(e + "H", d, 0x0e)[0]):
        tag, size = d[at:at + 4], struct.unpack_from(e + "I", d, at + 4)[0]
        body = d[at + 16:at + 16 + size]
        if tag == b"LBL1":
            for g in range(struct.unpack_from(e + "I", body, 0)[0]):
                count, off = struct.unpack_from(e + "II", body, 4 + 8 * g)
                for _ in range(count):
                    n = body[off]
                    labels[body[off + 1:off + 1 + n].decode()] = struct.unpack_from(e + "I", body, off + 1 + n)[0]
                    off += 5 + n
        elif tag == b"TXT2":
            count = struct.unpack_from(e + "I", body, 0)[0]
            offs = list(struct.unpack_from(e + "%dI" % count, body, 4)) + [size]
            for i in range(count):
                raw, out, j = body[offs[i]:offs[i + 1]], "", 0
                while j + 1 < len(raw):
                    c = struct.unpack_from(e + "H", raw, j)[0]
                    j += 2
                    if c == 0x0e:
                        j += 6 + struct.unpack_from(e + "H", raw, j + 4)[0]
                    elif c == 0x0f:
                        j += 4
                    elif c:
                        out += chr(c)
                texts.append(out)
        at += 16 + ((size + 15) & ~15)
    return {k: texts[v] for k, v in labels.items()}


boot = dict(sarc(newest("Pack/Bootup.pack")))
message = dict(sarc(dict(sarc(newest("Pack/Bootup_USen.pack")))["Message/Msg_USen.product.ssarc"]))
dungeon = msbt(message["StaticMsg/Dungeon.msbt"])
for flag, where in shrines.items():
    name = dungeon.get("Dungeon" + flag[len("Clear_Dungeon"):], "")
    where.append(name[:-len(" Shrine")] if name.endswith(" Shrine") else name)

flags = {"bool_data": [], "s32_data": []}
for name, data in sarc(boot["GameData/gamedata.ssarc"]):
    if not name.lstrip("/").startswith("revival"):
        for kind, rows in byml(data).items():
            if kind in flags:
                flags[kind] += [r["DataName"] for r in rows]
places = sorted(n for n in flags["s32_data"] if n.startswith("Location_") and not n.startswith("Location_Dungeon"))
pictures = sorted(n for n in flags["bool_data"] if n.startswith("IsRegisteredPictureBook_") and "GameRom" not in n
                  and (DLC or n[len("IsRegisteredPictureBook_"):] not in DLC_PICTURES))
level = [[r["name"], r["point"]] for r in byml(boot["Ecosystem/LevelSensor.sbyml"])["flag"]]

with open(sys.argv[2], "w", encoding="utf-8") as f:
    json.dump({"shrines": dict(sorted(shrines.items())), "koroks": dict(sorted(koroks.items())), "places": places,
               "pictures": pictures, "level": level}, f, separators=(",", ":"), ensure_ascii=False)
print("DLC: %s, map files read: %d, shrines: %d, koroks: %d, places: %d, compendium: %d, scores: %d"
      % ("yes" if DLC else "no", read, len(shrines), len(koroks), len(places), len(pictures), len(level)))
