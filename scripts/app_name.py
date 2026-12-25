"""The name used for our folder on the PS5 (/data/<name>) and our own files in it (<name>.cfg, <name>-rstb, ...).

To keep an older folder name on your own console, write it in title-local/app-name.txt (ignored by Git).
"""
import os
import re

APP_NAME = "wild2recomp"
_own = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "title-local", "app-name.txt")
if os.path.exists(_own):
    with open(_own, encoding="utf-8") as _f:
        APP_NAME = _f.read().strip()
    if not re.fullmatch(r"[a-z0-9_-]{1,32}", APP_NAME):
        raise SystemExit("title-local/app-name.txt: use only a-z, 0-9, - and _")
APP_DIR = "/data/" + APP_NAME
