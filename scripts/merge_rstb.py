"""Merge the resource size tables (RSTB): each entry takes the larger value of the original game and Switch 2.

The Switch 2 table gives models 4 KB less per part than the original game, but our build still needs that space (the heap
fills up while loading models). The result is used as a romfs mod on the PS5; the dump is not changed. Input and output
are game data: keep them in work/ and do not commit them.

    python3 -I scripts/merge_rstb.py <original table> <Switch 2 table> <output>
"""
import struct
import sys


def yaz0_decode(data):
    if data[:4] != b"Yaz0":
        sys.exit("merge_rstb: not a Yaz0 file")
    size = struct.unpack_from(">I", data, 4)[0]
    out, at = bytearray(), 16
    while len(out) < size:
        code = data[at]
        at += 1
        for bit in range(8):
            if len(out) >= size:
                break
            if code & (0x80 >> bit):
                out.append(data[at])
                at += 1
                continue
            first, second = data[at], data[at + 1]
            at += 2
            distance = ((first & 15) << 8 | second) + 1
            length = first >> 4
            if length:
                length += 2
            else:
                length = data[at] + 18
                at += 1
            for _ in range(length):
                out.append(out[-distance])
    return bytes(out)


def yaz0_encode(data, header):
    """Simple compressor (latest match for each 3 bytes); header = bytes 8..16 of the original file."""
    out = bytearray(b"Yaz0" + struct.pack(">I", len(data)) + header)
    seen, at, size = {}, 0, len(data)
    while at < size:
        code_at, code = len(out), 0
        out.append(0)
        for bit in range(8):
            if at >= size:
                break
            length, previous = 0, seen.get(data[at:at + 3])
            if previous is not None and at - previous <= 0x1000:
                limit = min(0x111, size - at)
                while length < limit and data[previous + length] == data[at + length]:
                    length += 1
            seen[data[at:at + 3]] = at
            if length >= 3:
                distance = at - previous - 1
                if length >= 18:
                    out += bytes((distance >> 8, distance & 0xff, length - 18))
                else:
                    out += bytes(((length - 2) << 4 | distance >> 8, distance & 0xff))
                at += length
            else:
                code |= 0x80 >> bit
                out.append(data[at])
                at += 1
        out[code_at] = code
    return bytes(out)


def entries(table):
    """(value position, key) for the CRC32 table and the name list."""
    if table[:4] != b"RSTB":
        sys.exit("merge_rstb: not an RSTB table")
    crcs, names = struct.unpack_from("<II", table, 4)
    for i in range(crcs):
        at = 12 + 8 * i
        yield at + 4, table[at:at + 4]
    for i in range(names):
        at = 12 + 8 * crcs + 132 * i
        yield at + 128, table[at:at + 128]


def merge(base, upgrade):
    old = {key: struct.unpack_from("<I", base, at)[0] for at, key in entries(base)}
    merged, raised = bytearray(upgrade), 0
    for at, key in entries(upgrade):
        size = struct.unpack_from("<I", upgrade, at)[0]
        if old.get(key, 0) > size:
            struct.pack_into("<I", merged, at, old[key])
            raised += 1
    return bytes(merged), raised


if __name__ == "__main__":
    if len(sys.argv) != 4:
        sys.exit(__doc__)
    with open(sys.argv[1], "rb") as f:
        base_file = f.read()
    with open(sys.argv[2], "rb") as f:
        upgrade_file = f.read()
    merged, raised = merge(yaz0_decode(base_file), yaz0_decode(upgrade_file))
    packed = yaz0_encode(merged, upgrade_file[8:16])
    if yaz0_decode(packed) != merged:
        sys.exit("merge_rstb: the compressed result does not match")
    with open(sys.argv[3], "wb") as f:
        f.write(packed)
    print("%d entries raised; %d bytes (was %d)" % (raised, len(packed), len(upgrade_file)))
