"""Insert calls into translated game functions (the kit has no SPLICE_AFTER).

Run by lift.sh after translation; argument: the folder of translated code (work/lift/sa/gen).
Each entry: function, place, our C function, and an optional mode. Places:
    None                start of the function
    0x8142aad8          the call that returns to this address (LR)
    (27, 8)             the first load from [x27 + 8]
Modes: none = after that place; "before" = just before the call; "replace" = instead of the call; "return" = start of the
function, returning at once if the hook answers non-zero. There is no game code here, only addresses."""
import glob
import os
import re
import sys

SPLICES = [
    # Heap full while processing a resource: record which heap before the game crashes.
    ("f_8142a9e4", 0x8142aad8, "pero_heap_check"),
    # save thumbnails: limit the buffer size (src/runtime/thumb_hle.c)
    ("f_80b9b7b0", None, "pero_thumb_size"),
    # sleep for the frame interval before the display lock is taken (src/runtime/pacing_hle.c)
    ("f_80b6cddc", None, "pero_present_pace"),
    ("f_80ab72a0", None, "pero_camera_watch"),   # temporary
    # camera: invalid target -> treat as no target (src/runtime/camera_hle.c)
    ("f_80ab72a0", 0x80ab7350, "pero_target_check"),
    # video sound: the game pauses it because it miscounts picture time (src/runtime/audio_hle.c)
    ("f_800986b0", None, "pero_video_sound_state"),
    # cutscene video not supported: use the game's own "no video" path (src/runtime/movie_hle.c)
    ("f_80e036d4", None, "pero_skip_movie"),
    ("f_80e038d4", None, "pero_skip_movie"),
    ("f_80e03be8", None, "pero_skip_movie"),
    ("f_80e03c14", None, "pero_movie_update"),
    ("f_81fcd380", None, "pero_vd_frames"),
    ("f_813b4098", None, "pero_player_params"),   # cooldown_hle.c
    ("f_8098846c", None, "pero_link_made"),       # radar_hle.c: Link's constructor
    ("f_809b0e14", None, "pero_zelda_notes", "return"),   # porter_hle.c: Zelda Notes offline, avoids a soft-lock
    # video file reader diagnostics (movie_hle.c, pero_mx*)
    ("f_80d308dc", None, "pero_draw_index"),   # movie_hle.c: broken thread index during video
    ("f_809b0fc8", None, "pero_zelda_no", "return"),      # porter_hle.c: avoid reading a NULL porter object
    # evfl interpreter: skip video demos + log every event (src/runtime/event_hle.c)
    ("f_800d1060", (27, 8), "pero_event_trace"),
    # nvnSamplerCompare is missing from the kit: replace the two calls (src/runtime/sampler_hle.c)
    # Options (src/runtime/config_hle.c): durability weapon
    ("f_809a4de8", None, "pero_stamina"),
    ("f_809a4ef8", 0x809a50a4, "pero_stamina_set", "before"),
    ("f_80448a94", 0x80448b94, "pero_life_before", "before"),
    ("f_80448a94", 0x80448b94, "pero_life_after"),
    ("f_80b9aa68", 0x80b9abf8, "pero_sampler_compare", "replace"),
    ("f_80b9aa68", 0x80b9ac8c, "pero_sampler_compare", "replace"),
]


def find(body, place):
    """(start, end) lines of that place, or None"""
    if isinstance(place, tuple):
        text = r"^.*recomp_load\d+\(c,c->x\[%d\] \+ %d\);" % place
    else:
        text = r"^.*c->x\[30\] = 0x%08xULL;.*$" % place
    match = re.search(text, body, re.M)
    return match and match.span()


def splice(gen, function, place, hook, how=None):
    head = re.compile(r"^void %s\(Ctx [^;\n]*\{$" % function, re.M)
    for path in sorted(glob.glob(os.path.join(gen, "code_*.c"))):
        with open(path, encoding="utf-8") as f:
            source = f.read()
        match = None
        for match in head.finditer(source):
            pass                                  # the last definition is the full body
        if not match:
            continue
        end = source.find("\n}\n", match.end())
        body = source[match.end():end]
        call = " { void %s(Ctx *); %s(c); }" % (hook, hook)
        if how == "return":
            call = " { int %s(Ctx *); if (%s(c)) return; }" % (hook, hook)
        at = None if place is None else find(body, place)
        if how == "replace" and at:
            body = body[:at[0]] + call + body[at[1]:]
        elif call in body:
            return
        elif place is None:
            body = "\n" + call + body
        elif at and how == "before":
            mark = "c->x[30] = 0x%08xULL;" % place
            cut = body.index(mark, at[0]) + len(mark)
            body = body[:cut] + call + body[cut:]
        elif at:
            body = body[:at[1]] + call + body[at[1]:]
        else:
            break
        with open(path, "w", encoding="utf-8") as f:
            f.write(source[:match.end()] + body + source[end:])
        print("splice: %s in %s (%s)" % (hook, function, os.path.basename(path)))
        return
    sys.exit("splice: place %s not found in %s" % (place if place is None or isinstance(place, tuple) else hex(place), function))


if __name__ == "__main__":
    for entry in SPLICES:
        splice(sys.argv[1], *entry)
