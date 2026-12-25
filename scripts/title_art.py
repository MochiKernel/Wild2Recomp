#!/usr/bin/env python3
"""Make the PS5 home screen art from two ordinary pictures. Run it again only after changing one of them.

    tools/venv/bin/python scripts/title_art.py <square icon> <16:9 wallpaper> [folder]

Writes icon0.png (512x512) and pic0.dds (3840x2160, BC7) to title/sce_sys; build_game.py uses pic0 for pic1 as well.
Needs ImageMagick 7 and numpy. The results are in the repository, so people who build the game need neither."""
import os
import struct
import subprocess
import sys

import numpy as np

WEIGHTS = np.array([0, 4, 9, 13, 17, 21, 26, 30, 34, 38, 43, 47, 51, 55, 60, 64], np.float32) / 64


def bc7(rgb):
    """BC7 mode 6 for an opaque picture: each 4x4 block is one line between two colours, with 16 steps."""
    h, w, _ = rgb.shape
    px = rgb.reshape(h // 4, 4, w // 4, 4, 3).transpose(0, 2, 1, 3, 4).reshape(-1, 16, 3).astype(np.float32)
    middle = px.mean(1, keepdims=True)
    d = px - middle
    axis = np.linalg.eigh(np.einsum("nij,nik->njk", d, d))[1][:, :, -1]
    along = np.einsum("nij,nj->ni", d, axis)
    ends = np.stack([middle[:, 0] + axis * along.min(1)[:, None], middle[:, 0] + axis * along.max(1)[:, None]], 1)
    best, best_error = None, np.full(len(px), np.inf, np.float32)
    for _ in range(4):
        # 7 bits a channel plus one shared low bit; that bit is 1 at both ends because alpha has to be 255
        q = np.clip(np.round((ends - 1) / 2), 0, 127)
        a, b = q[:, 0] * 2 + 1, q[:, 1] * 2 + 1
        steps = a[:, None] + (b - a)[:, None] * WEIGHTS[None, :, None]
        distance = ((px[:, :, None] - steps[:, None]) ** 2).sum(3)
        index = distance.argmin(2)
        error = distance.min(2).sum(1)
        if best is None:
            best = [q.copy(), index.copy()]
        better = error < best_error
        best[0][better], best[1][better] = q[better], index[better]
        best_error = np.minimum(best_error, error)
        # the best ends for these steps (least squares)
        t = WEIGHTS[index]
        aa, ab, bb = ((1 - t) ** 2).sum(1), (t * (1 - t)).sum(1), (t * t).sum(1)
        det = aa * bb - ab * ab
        ok = det > 1e-4
        ra, rb = np.einsum("ni,nij->nj", 1 - t, px), np.einsum("ni,nij->nj", t, px)
        div = np.where(ok, det, 1)[:, None]
        solved = np.stack([(bb[:, None] * ra - ab[:, None] * rb) / div, (aa[:, None] * rb - ab[:, None] * ra) / div], 1)
        ends = np.where(ok[:, None, None], solved, ends)
    q, index = best[0].astype(np.uint64), best[1].astype(np.uint64)
    flip = index[:, 0] >= 8   # the first index is stored without its top bit
    q[flip], index[flip] = q[flip][:, ::-1], 15 - index[flip]
    print("average error: %.2f of 255" % np.sqrt(best_error.sum() / px.size))

    low, high = np.full(len(px), 1 << 6, np.uint64), np.zeros(len(px), np.uint64)
    at = 7

    def put(value, bits):
        nonlocal at
        value = np.broadcast_to(np.asarray(value, np.uint64), low.shape)
        if at < 64:
            low[:] |= value << np.uint64(at)   # bits past 64 fall off here and go into `high`
            if at + bits > 64:
                high[:] |= value >> np.uint64(64 - at)
        else:
            high[:] |= value << np.uint64(at - 64)
        at += bits

    for channel in range(3):
        put(q[:, 0, channel], 7)
        put(q[:, 1, channel], 7)
    for bits in (7, 7, 1, 1):   # alpha 255 at both ends, and the two low bits
        put((1 << bits) - 1, bits)
    put(index[:, 0], 3)
    for i in range(1, 16):
        put(index[:, i], 4)
    assert at == 128
    return np.stack([low, high], 1).astype("<u8").tobytes()


def dds(width, height, data):
    """The header the console accepts: DX10, BC7_UNORM (98), one 2D picture."""
    flags = 0x1 | 0x2 | 0x4 | 0x1000 | 0x20000 | 0x80000
    head = struct.pack("<4s7I44x", b"DDS ", 124, flags, height, width, len(data), 1, 1)
    head += struct.pack("<2I4s5I", 32, 4, b"DX10", 0, 0, 0, 0, 0) + struct.pack("<5I", 0x1000, 0, 0, 0, 0)
    return head + struct.pack("<5I", 98, 3, 0, 1, 1) + data


if __name__ == "__main__":
    root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    icon, wallpaper = sys.argv[1:3]
    out = sys.argv[3] if len(sys.argv) > 3 else os.path.join(root, "title", "sce_sys")
    subprocess.run(["magick", icon, "-alpha", "off", "-filter", "Lanczos", "-resize", "512x512!", "-strip", "-depth", "8",
                    "PNG24:" + os.path.join(out, "icon0.png")], check=True)
    raw = subprocess.run(["magick", wallpaper, "-alpha", "off", "-filter", "Lanczos", "-resize", "3840x2160^", "-gravity", "center",
                          "-extent", "3840x2160", "-depth", "8", "RGB:-"], stdout=subprocess.PIPE, check=True).stdout
    with open(os.path.join(out, "pic0.dds"), "wb") as f:
        f.write(dds(3840, 2160, bc7(np.frombuffer(raw, np.uint8).reshape(2160, 3840, 3))))
