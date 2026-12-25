#!/usr/bin/env python3
"""Make title/menu/atlas.z from the four menu pictures. Run it again only after changing one of them; needs ImageMagick 7.

    python3 scripts/notes_art.py

The result is in the repository, so people who build the game do not need ImageMagick."""
import os
import subprocess
import tempfile
import zlib


def notes_art(folder, target):
    """Turn the 4 menu templates (stats/radar/notes/settings.jpg, 1344x756) into one raw 2x2 RGBA atlas of 1034x725 cells
    (embedded by notes_art_hle.c). The frame, header and footer all come from settings.jpg so they match; only the middle
    is taken from the other three."""
    sources = [os.path.join(folder, n + ".jpg") for n in ("stats", "radar", "notes", "settings")]
    # row 5 of settings.jpg has a palette icon (once Color, now Fog): cover it with the background beside it; the original file is untouched
    base = target + ".base.png"
    subprocess.run(["magick", sources[3], "(", "+clone", "-crop", "30x28+254+443", "+repage", ")", "-geometry", "+223+443",
                    "-composite", base], check=True)
    sources[3] = base
    crop = ["-crop", "1034x725+155+16", "+repage"]
    corners = "0,0 1033,0 0,724 1033,724 250,0 800,0 250,724 800,724 0,120 0,600 1033,120 1033,600".split()
    mask, body = target + ".mask.png", target + ".body.png"
    subprocess.run(["magick", base] + crop + ["-alpha", "set", "-fill", "none", "-fuzz", "11%"] +
                   [a for p in corners for a in ("-draw", "color %s floodfill" % p)] +
                   ["-alpha", "extract", "-fill", "white", "-draw", "roundrectangle 8,7 1026,717 10,10", mask], check=True)
    subprocess.run(["magick", "-size", "1344x756", "xc:black", "-fill", "white", "-draw", "rectangle 188,212 1156,652",
                    "-blur", "0x4", "-alpha", "off", "-colorspace", "gray", body], check=True)
    tiles = []
    for i, source in enumerate(sources):
        tile = "%s.%d.png" % (target, i)
        whole = [base] if i == 3 else [base, "(", source, body, "-alpha", "off", "-compose", "CopyOpacity",
                                       "-composite", ")", "-compose", "Over", "-composite"]
        subprocess.run(["magick"] + whole + crop + [mask, "-alpha", "off", "-compose", "CopyOpacity", "-composite", tile],
                       check=True)
        tiles.append(tile)
    subprocess.run(["magick", "(", tiles[0], tiles[1], "+append", ")", "(", tiles[2], tiles[3], "+append", ")", "-append",
                    "-depth", "8", "RGBA:" + target], check=True)
    for f in tiles + [mask, body, base]:
        os.remove(f)


if __name__ == "__main__":
    menu = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "title", "menu")
    with tempfile.TemporaryDirectory() as folder:
        raw = os.path.join(folder, "atlas.rgba")
        notes_art(menu, raw)
        with open(raw, "rb") as f, open(os.path.join(menu, "atlas.z"), "wb") as out:
            out.write(zlib.compress(f.read(), 9))
