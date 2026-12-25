"""Draw the pictures shown by the small store app (src/main.c) into store/: screen.png, found.png and missing.png.

    python3 scripts/store_screen.py <wallpaper> <square icon> <font.ttf> <QR code of the repository>

Needs ImageMagick. The pictures are in Git, so this is only for changing the text.
"""
import os
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
wallpaper, icon, font, qr = sys.argv[1:5]
STATUS = (120, 868, 1680, 84)   # x, y, width, height of the status line: the same numbers are in src/main.c
STEPS = [("On a computer (Mac, Linux or Windows), download the builder", "github.com/MochiKernel/Wild2Recomp, or scan the code"),
         ("Choose your own game dump there and press Build", "Breath of the Wild, Nintendo Switch 2 Edition, version 1.9.0 (.nup)"),
         ("Copy the finished \"data\" folder into /data on this PS5", "and your game dump into /data/wild2recomp"),
         ("Start this tile again", "It is the game now. The first start takes a little longer")]
WHITE, SOFT, GOLD = "#ffffff", "#c9d6e2", "#f0b445"


def text(x, y, size, color, words):
    return ["-font", font, "-pointsize", str(size), "-fill", color, "-annotate", "+%d+%d" % (x, y), words]


cmd = ["magick", wallpaper, "-resize", "1920x1080^", "-gravity", "center", "-extent", "1920x1080", "-blur", "0x45",
       "-fill", "#06121c", "-colorize", "55", "-gravity", "none",
       "(", icon, "-resize", "176x176", "(", "-size", "176x176", "xc:black", "-fill", "white",
       "-draw", "roundrectangle 0,0 175,175 34,34", ")", "-alpha", "off", "-compose", "CopyOpacity", "-composite", ")",
       "-compose", "over", "-geometry", "+120+78", "-composite",
       "-fill", "#0a1b29c8", "-stroke", "#f0b44560", "-strokewidth", "2", "-draw", "roundrectangle 120,300 1318,836 28,28",
       "-draw", "roundrectangle 1358,300 1800,836 28,28", "-stroke", "none"]
cmd += text(336, 158, 84, WHITE, "Wild2Recomp")
cmd += text(340, 224, 34, SOFT, "One more step: build the game from your own copy. Then this tile becomes the game.")
for i, (head, more) in enumerate(STEPS):
    y = 366 + i * 122
    cmd += ["-fill", GOLD, "-draw", "circle 188,%d 188,%d" % (y, y - 32)]
    cmd += text(177, y + 14, 38, "#0a1b29", str(i + 1))
    cmd += text(250, y + 2, 34, WHITE, head) + text(250, y + 42, 27, SOFT, more)
cmd += ["(", qr, "-filter", "point", "-resize", "340x340", "-bordercolor", "white", "-border", "14", ")",
        "-geometry", "+1395+336", "-composite", "-gravity", "north"]
cmd += text(619, 738, 27, WHITE, "Scan for the builder") + text(619, 778, 22, SOFT, "and the full steps")
cmd += ["-gravity", "none"]
cmd += text(122, 1002, 25, SOFT, "After an update from a store this screen comes back: build again with the new version. Your saves stay on the console.")
cmd += text(122, 1040, 25, SOFT, "No game files are included. Unofficial fan project, not affiliated with Nintendo or Sony. Close it with the PS button.")
out = os.path.join(ROOT, "store")
os.makedirs(out, exist_ok=True)
base = os.path.join(out, "screen.png")
plain = ["-alpha", "off", "-strip", "-define", "png:color-type=2", "-depth", "8", "-define", "png:compression-level=9"]
subprocess.run(cmd + plain + [base], check=True)
x, y, w, h = STATUS
for name, color, mark, words in (("found", "#2f9e6b", "OK", "Game dump found in /data/wild2recomp. Now build and copy the game: steps 1 to 3."),
                                 ("missing", "#b9722a", "!", "No game dump in /data/wild2recomp yet. The game needs it there after you build.")):
    subprocess.run(["magick", base, "-crop", "%dx%d+%d+%d" % (w, h, x, y), "+repage", "-fill", color, "-draw",
                    "roundrectangle 0,4 %d,%d 22,22" % (w - 1, h - 5)] +
                   text(34, 55, 32, WHITE, mark) + text(110 if name == "found" else 80, 54, 30, WHITE, words) + plain +
                   [os.path.join(out, name + ".png")], check=True)
