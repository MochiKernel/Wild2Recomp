"""Replace the banner below the title screen logo with your own PNG (for example "PLAYSTATION 5 EDITION").

Input: Pack/Title.pack (Switch 2 Edition) read from your own dump, plus a 1400x200 PNG. Output: one romfs mod, so the
.nup is not changed. If the PNG has no transparency, the shape (alpha) of the original banner is used. The texture size
stays the same, so ResourceSizeTable needs no change. Game file: keep it in work/ and do not commit it.

    python3 -I scripts/title_logo.py <Title.pack> <mod output folder> <banner.png>
"""
import os
import struct
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
TEXTURE = "LogoTitle_Band_JPja^q"  # named "JPja", but this banner is used for every language
W, H = 1400, 200

def yaz0_decode(d):
    n, out, i = struct.unpack_from(">I", d, 4)[0], bytearray(), 16
    while len(out) < n:
        code = d[i]
        i += 1
        for bit in range(7, -1, -1):
            if len(out) >= n:
                break
            if code >> bit & 1:
                out.append(d[i])
                i += 1
                continue
            a, b = d[i], d[i + 1]
            i += 2
            dist, ln = ((a & 15) << 8 | b) + 1, a >> 4
            if ln:
                ln += 2
            else:
                ln = d[i] + 0x12
                i += 1
            s = len(out) - dist
            if dist >= ln:
                out += out[s:s + ln]
            else:
                for k in range(ln):
                    out.append(out[s + k])
    return bytes(out)


def sarc_files(d):
    """name -> (node index, start, end) in the archive bytes"""
    data_off, count = struct.unpack_from("<I", d, 0x0c)[0], struct.unpack_from("<H", d, 0x1a)[0]
    names = 0x20 + 16 * count + 8
    out = {}
    for i in range(count):
        _, attr, start, end = struct.unpack_from("<4I", d, 0x20 + 16 * i)
        at = names + (attr & 0xffffff) * 4
        out[d[at:d.index(b"\0", at)].decode()] = (i, data_off + start, data_off + end)
    return out


def find_texture(bntx, name):
    count, table = struct.unpack_from("<I", bntx, 0x24)[0], struct.unpack_from("<Q", bntx, 0x28)[0]
    for i in range(count):
        at = struct.unpack_from("<Q", bntx, table + 8 * i)[0]
        name_at = struct.unpack_from("<Q", bntx, at + 0x60)[0]
        if bntx[name_at + 2:name_at + 2 + struct.unpack_from("<H", bntx, name_at)[0]].decode() != name:
            continue
        fmt, _, w, h = struct.unpack_from("<4I", bntx, at + 0x1c)
        if (fmt >> 8, w, h) != (0x1c, W, H):
            sys.exit("title_logo: unexpected banner format or size (BC3 %dx%d)" % (W, H))
        block_height = 1 << (struct.unpack_from("<I", bntx, at + 0x34)[0] & 7)
        data = struct.unpack_from("<Q", bntx, struct.unpack_from("<Q", bntx, at + 0x70)[0])[0]
        return data, struct.unpack_from("<I", bntx, at + 0x50)[0], block_height
    sys.exit("title_logo: texture %s not found" % name)


def block_offsets(block_height):
    """block-linear (Switch) offset of each 4x4 BC3 block (16 bytes), in normal order"""
    wide, high = W // 4, H // 4
    gobs_wide = (wide * 16 + 63) // 64
    while block_height > 1 and high <= block_height // 2 * 8:
        block_height //= 2
    for y in range(high):
        for x in range(wide):
            xb = x * 16
            gob = (y // (8 * block_height)) * 512 * block_height * gobs_wide + (xb // 64) * 512 * block_height
            gob += (y % (8 * block_height)) // 8 * 512
            xi, yi = xb % 64, y % 8
            yield gob + ((xi // 32) << 8) + ((yi // 2) << 6) + ((xi % 32 // 16) << 5) + ((yi % 2) << 4) + xi % 16


def magick(args, data=None):
    return subprocess.run(["magick", *args], input=data, capture_output=True, check=True).stdout


def dds_header(size):
    return (struct.pack("<4s7I44x", b"DDS ", 124, 0x81007, H, W, size, 0, 0)
            + struct.pack("<II4s20x", 32, 4, b"DXT5") + struct.pack("<I16x", 0x1000))


def new_banner(png, old):
    """RGBA 1400x200: the user's picture fitted into the original banner's space, keeping its aspect ratio"""
    solid = [(i % W, i // W) for i, a in enumerate(old[3::4]) if a > 16]
    x0, x1 = min(x for x, _ in solid), max(x for x, _ in solid)
    y0, y1 = min(y for _, y in solid), max(y for _, y in solid)
    box = "%dx%d" % (x1 - x0 + 1, y1 - y0 + 1)
    opaque = magick([png, "-format", "%[opaque]", "info:"]).decode().strip().lower() == "true"
    # no transparency: crop the flat-coloured edges, fit it in, then borrow the shape (alpha) of the original banner
    if opaque:
        fit = ["-fuzz", "8%", "-trim", "+repage", "-resize", box + "!"]
    else:   # box around the alpha that is really visible; ignore faint pixels at the edges
        crop = magick([png, "-alpha", "extract", "-threshold", "20%", "-format", "%@", "info:"]).decode()
        fit = ["-crop", crop, "+repage", "-resize", box]
    new = bytearray(magick([png, *fit, "-background", "none", "-gravity", "center", "-extent", box,
                            "-gravity", "northwest", "-extent", "%dx%d-%d-%d" % (W, H, x0, y0), "-depth", "8", "rgba:-"]))
    if opaque:
        new[3::4] = old[3::4]
        print("title_logo: the PNG has no transparency, using the original banner's shape")
    return bytes(new)


def main(source, mod_dir, png):
    pack = bytearray(open(source, "rb").read())
    index, start, end = sarc_files(pack)["Layout/Title.sblarc"]
    packed = bytes(pack[start:end])
    layout = bytearray(yaz0_decode(packed))
    _, bntx_at, bntx_end = sarc_files(layout)["timg/__Combined.bntx"]
    data, size, block_height = find_texture(layout[bntx_at:bntx_end], TEXTURE)
    tex_at = bntx_at + data
    texture = layout[tex_at:tex_at + size]

    offsets = list(block_offsets(block_height))
    linear = b"".join(bytes(texture[o:o + 16]) for o in offsets)
    old = magick(["dds:-", "-depth", "8", "rgba:-"], dds_header(len(linear)) + linear)
    flat = new_banner(png, old)
    encoded = magick(["-size", "%dx%d" % (W, H), "-depth", "8", "rgba:-", "-define", "dds:compression=dxt5",
                      "-define", "dds:mipmaps=0", "dds:-"], flat)[128:]
    changed = 0
    for i, o in enumerate(offsets):
        bx, by = i % (W // 4) * 4, i // (W // 4) * 4
        # untouched blocks keep their original bytes, so quality does not drop
        rows = [((by + j) * W + bx) * 4 for j in range(4)]
        if any(flat[r:r + 16] != old[r:r + 16] for r in rows):
            texture[o:o + 16] = encoded[i * 16:i * 16 + 16]
            changed += 1
    layout[tex_at:tex_at + size] = texture

    with tempfile.TemporaryDirectory() as tmp:
        tool = os.path.join(tmp, "yaz0")
        subprocess.run(["clang", "-O2", "-o", tool, os.path.join(ROOT, "scripts", "yaz0.c")], check=True)
        open(os.path.join(tmp, "in"), "wb").write(layout)
        subprocess.run([tool, os.path.join(tmp, "in"), os.path.join(tmp, "out"), str(struct.unpack_from(">I", packed, 8)[0])], check=True)
        new = open(os.path.join(tmp, "out"), "rb").read()
    if yaz0_decode(new) != bytes(layout):
        sys.exit("title_logo: Yaz0 output differs after unpacking it again")
    if end != len(pack):
        sys.exit("title_logo: Title.sblarc is not the last file in the pack")
    pack[start:] = new
    struct.pack_into("<I", pack, 0x08, len(pack))
    struct.pack_into("<I", pack, 0x20 + 16 * index + 12, len(pack) - struct.unpack_from("<I", pack, 0x0c)[0])

    target = os.path.join(mod_dir, "romfs", "Pack", "Title.pack")
    os.makedirs(os.path.dirname(target), exist_ok=True)
    open(target, "wb").write(pack)
    print("title_logo: %d blocks changed, sblarc %d -> %d bytes, wrote %s" % (changed, len(packed), len(new), target))


if __name__ == "__main__":
    if len(sys.argv) != 4:
        sys.exit(__doc__)
    main(*sys.argv[1:4])
