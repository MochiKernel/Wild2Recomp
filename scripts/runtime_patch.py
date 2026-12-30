"""Patch the kit's .nup reader so it also indexes add-on content, and compile our part of the runtime.

The original ps5-kit is not modified: the patched copy is written to work/runtime/. Called by build_game.py.
"""
import json
import os
import subprocess
import zlib

import radar_data
from app_name import APP_NAME

# (original text in nup_romfs.c, new text). Each original text must occur exactly once.
PATCHES = [
    # Table: root folder of each add-on content, by index (title id = base id + 0x1000 + index).
    ("static int ready;\n",
     "static int ready;\n"
     "#define AOC_MAX 32\n"
     "static uint32_t aoc_dir[AOC_MAX];\n"
     "static uint8_t aoc_have[AOC_MAX];\n"
     "static uint32_t orig_dir;\n"
     "static int orig_have;\n"
     "static int merged_edition;\n"),
    # Switch 2 Edition has two programs: the edition (id 0x04..) is "content:", the original game (0x01..) is "conorig:".
    # The game itself checks content:/System/Version.txt: if it is missing, this is the edition, and it mounts conorig.
    ("    memcpy(&romfs_dir, meta + 0xb0 + 0x40 * best + 16, 4);\n",
     "    memcpy(&romfs_dir, meta + 0xb0 + 0x40 * best + 16, 4);\n"
     "    uint64_t base_id;\n"
     "    memcpy(&base_id, meta + 0xb0 + 0x40 * best, 8);\n"
     "    uint32_t edition = UINT32_MAX, original = UINT32_MAX;\n"
     "    for (uint32_t i = 0; i < nt; i++) {\n"
     "        uint64_t id;\n"
     "        uint32_t dir;\n"
     "        memcpy(&id, meta + 0xb0 + 0x40 * i, 8), memcpy(&dir, meta + 0xb0 + 0x40 * i + 16, 4);\n"
     "        if (id == 0x04007EF00011E001ULL && dir < nd) edition = dir;\n"
     "        if (id == 0x01007EF00011E000ULL && dir < nd) original = dir;\n"
     "    }\n"
     "    if (edition != UINT32_MAX) {\n"
     "        base_id = 0x01007EF00011E000ULL;\n"
     "        merged_edition = original == UINT32_MAX;\n"
     "        orig_dir = merged_edition ? edition : original;\n"
     "        orig_have = 1;\n"
     "        romfs_dir = edition;\n"
     "    }\n"
     "    for (uint32_t i = 0; i < nt; i++) {\n"
     "        uint64_t id;\n"
     "        uint32_t dir;\n"
     "        memcpy(&id, meta + 0xb0 + 0x40 * i, 8), memcpy(&dir, meta + 0xb0 + 0x40 * i + 16, 4);\n"
     "        const uint64_t index = id - (base_id + 0x1000);\n"
     "        if (index >= 1 && index < AOC_MAX && dir < nd) aoc_dir[index] = dir, aoc_have[index] = 1;\n"
     "    }\n"),
    ("    if (!table || !walk(romfs_dir, 0, 0)) goto bad;\n",
     "    if (!table || !walk(romfs_dir, 0, 0)) goto bad;\n"
     "    if (orig_have) {\n"
     "        const int n = snprintf(path_buf, sizeof path_buf, \"@orig\");\n"
     "        if (!walk(orig_dir, (size_t)n, 1)) goto bad;\n"
     "        fprintf(stderr, \"[wild2] romfs: content = Switch 2 Edition, original game at @orig%s\\n\",\n"
     "                merged_edition ? \" (combined RomFS)\" : \"\");\n"
     "    }\n"
     "    for (int i = 1; i < AOC_MAX; i++) {\n"
     "        if (!aoc_have[i]) continue;\n"
     "        const int n = snprintf(path_buf, sizeof path_buf, \"@aoc%d\", i);\n"
     "        if (!walk(aoc_dir[i], (size_t)n, 1)) goto bad;\n"
     "        fprintf(stderr, \"[wild2] romfs: add-on content %d indexed\\n\", i);\n"
     "    }\n"),
    # The roots "@orig" and "@aocN" themselves (for folder listings) are not in the hash table.
    ("    if (!n) {\n"
     "        node = romfs_dir;\n"
     "    } else {\n",
     # Even with a combined RomFS, the title uses this marker to decide whether to mount conorig.
     "    static const char version_path[] = \"System/Version.txt\";\n"
     "    if (merged_edition && n == sizeof version_path - 1 && !memcmp(rel, version_path, n)) return -1;\n"
     "    int64_t root = orig_have && n == 5 && !memcmp(rel, \"@orig\", 5) ? (int64_t)orig_dir : -1;\n"
     "    for (int i = 1; i < AOC_MAX && root < 0; i++) {\n"
     "        char name[16];\n"
     "        const int len = snprintf(name, sizeof name, \"@aoc%d\", i);\n"
     "        if (aoc_have[i] && (size_t)len == n && !memcmp(rel, name, n)) root = aoc_dir[i];\n"
     "    }\n"
     "    if (!n) {\n"
     "        node = romfs_dir;\n"
     "    } else if (root >= 0) {\n"
     "        node = (uint32_t)root;\n"
     "    } else {\n"),
]

# Kit objects with functions we replace: those symbols are weakened, so the definitions in src/runtime/*_hle.c win.
WEAKEN = {"host_nn_audio.o": ["imp__ZN2nn5audio23RequestAttachMemoryPoolEPNS0_14MemoryPoolTypeE",
                              "imp__ZN2nn5audio23RequestDetachMemoryPoolEPNS0_14MemoryPoolTypeE"],
          "host_ps5_hos_sdl_ps5.o": ["hos_sdl_pad_has_sensor", "hos_sdl_pad_sensor_enable",  # gyro_hle.c
                                     "hos_sdl_pad_sensor"],
          "vk_vk_vk_menu.o": [],                                       # menu_hle.c (wrapped only)
          "vk_third_party_suyu_video_core_textures_decoders.o": []}   # (wrapped only: src/runtime/tiling_hle.c)

# Wrapped kit functions: the original is renamed so our version takes its place and can still call it.
RENAME = {"host_nn_audio.o": {"imp__ZN2nn5audio17SetVoicePlayStateEPNS0_9VoiceTypeENS1_9PlayStateE":
                              "pero_kit_SetVoicePlayState",
                             "imp__ZN2nn5audio16AppendWaveBufferEPNS0_9VoiceTypeEPKNS0_10WaveBufferE":
                              "pero_kit_AppendWaveBuffer",
                             "imp__ZN2nn5audio14SetVoiceVolumeEPNS0_9VoiceTypeEf":
                              "pero_kit_SetVoiceVolume"}}
WEAKEN["host_nn_audio.o"].append("imp__ZN2nn5audio14SetVoiceVolumeEPNS0_9VoiceTypeEf")
# TLS slot 0 is kept empty (src/runtime/tls_hle.c).
WEAKEN["host_hos_thread.o"] = []
RENAME["host_hos_thread.o"] = {"imp__ZN2nn2os15AllocateTlsSlotEPNS0_7TlsSlotEPFvmE": "pero_kit_AllocateTlsSlot",
                               "imp__ZN2nn2os11SetTlsValueENS0_7TlsSlotEm": "pero_kit_SetTlsValue"}
# log.txt (src/runtime/log_hle.c): our reader for standard error, and the console layer's direct klog lines (crash reports).
WEAKEN["host_ps5_platform.o"] = []
RENAME["host_ps5_platform.o"] = {"ps5_klog_capture_stderr": "pero_log_capture"}
for _name in ("host_ps5_win32_ps5.o", "host_posix_win32_posix.o"):
    WEAKEN[_name] = []
    RENAME[_name] = {"sceKernelDebugOutText": "pero_debug_out"}
# Record when music video files are opened (src/runtime/audio_hle.c), temporary.
WEAKEN["host_nn_fs.o"] = []
RENAME["host_nn_fs.o"] = {"imp__ZN2nn2fs8OpenFileEPNS0_10FileHandleEPKci": "pero_kit_OpenFile",
                          # fog_hle.c
                          "imp__ZN2nn2fs8ReadFileENS0_10FileHandleElPvm": "pero_kit_ReadFile",
                          "imp__ZN2nn2fs8ReadFileEPmNS0_10FileHandleElPvm": "pero_kit_ReadFileOut",
                          "imp__ZN2nn2fs8ReadFileEPmNS0_10FileHandleElPvmRKNS0_10ReadOptionE": "pero_kit_ReadFileOpt"}
# Video decoder signals (src/runtime/video_hle.c).
# CalculateDecoderImagePoolBuffer is replaced outright (video_hle.c), the others are renamed.
WEAKEN["host_nn_video.o"] = ["imp__ZN2nn5codec31CalculateDecoderImagePoolBufferEPmS1_RKNS0_27VideoDecoderImagePreferenceEj"]
RENAME["host_nn_video.o"] = {
    "imp__ZN2nn5codec33GetVp9DecoderSubmissionReadyEventEPNS0_14Vp9DecoderTypeE": "pero_kit_Vp9ReadyEvent",
    "imp__ZN2nn5codec15StartVp9DecoderEPNS0_14Vp9DecoderTypeE": "pero_kit_Vp9Start",
    "imp__ZN2nn5codec26ReadDecoderOutputImageNv12EPKNS0_25VideoDecoderImagePoolTypeEjttttPvmmS4_mm": "pero_kit_ReadNv12",
    "imp__ZN2nn5codec27SubmitVp9DecoderInputBufferEPmPNS0_14Vp9DecoderTypeEPKvmNS_8TimeSpanEb": "pero_kit_Vp9Submit"}
# Options menu (src/runtime/menu_hle.c): wrap overlay drawing, pad reads and the vsync interval.
RENAME["vk_vk_vk_menu.o"] = {"_ZN5mkwvk11menu_recordEP17VkCommandBuffer_Tjjj": "pero_kit_menu_record"}
RENAME["host_ps5_hos_sdl_ps5.o"] = {"hos_sdl_pads_update": "pero_kit_pads_update",
                                    "hos_sdl_pad_button": "pero_kit_pad_button", "hos_sdl_pad_axis": "pero_kit_pad_axis",
                                    "hos_sdl_pad_rumble": "pero_kit_pad_rumble",  # rumble_hle.c
                                    "hos_sdl_audio_open": "pero_kit_audio_open"}  # haptic_hle.c
RENAME["host_nn_vi.o"] = {"hos_vi_native_interval": "pero_kit_vi_native_interval",
                          "hos_vi_native_acquire": "pero_kit_vi_native_acquire"}  # pacing_hle.c
WEAKEN.setdefault("host_nn_vi.o", [])
# The shader table needs its lock when several threads record (src/runtime/shader_lock_hle.c).
WEAKEN["vk_vk_vk_shader.o"] = []
RENAME["vk_vk_vk_shader.o"] = {"_ZN5mkwvk17program_code_keysERKNS_8NvnStateE": "pero_kit_program_code_keys",
                               "_ZN5mkwvk16compute_code_keyERKNS_8NvnStateE": "pero_kit_compute_code_key"}
_TILING = "ENSt3__14spanIhLm18446744073709551615EEENS2_IKhLm18446744073709551615EEEjjjjjjj"
RENAME["vk_third_party_suyu_video_core_textures_decoders.o"] = {
    "_ZN5Tegra7Texture16UnswizzleTexture" + _TILING: "pero_kit_UnswizzleTexture",
    "_ZN5Tegra7Texture14SwizzleTexture" + _TILING: "pero_kit_SwizzleTexture"}

ADDED = """
/* nn::aoc::ListAddOnContent: indices of the add-on content present, starting at position offset. */
int nup_romfs_aoc(int *out, int offset, int count) {
    int seen = 0, n = 0;
    for (int i = 1; i < AOC_MAX && n < count; i++)
        if (aoc_have[i] && seen++ >= offset) out[n++] = i;
    return n;
}
"""


def patched(source):
    for old, new in PATCHES:
        if source.count(old) != 1:
            raise SystemExit("runtime_patch: the kit has changed, this text no longer matches:\n" + old)
        source = source.replace(old, new)
    return source + ADDED


def radar_header(source, target):
    """Turn the radar/Zelda Notes data in work/radar.json into C; empty if the file is missing (scripts/radar_data.py)."""
    data = {"shrines": {}, "koroks": {}, "places": [], "pictures": [], "level": []}
    if os.path.exists(source):
        with open(source, encoding="utf-8") as f:
            data.update(json.load(f))
    names, points, places, pictures, level = radar_data.tables(data)
    with open(target, "w", encoding="utf-8") as f:
        f.write("/* generated by runtime_patch.py: game data, do not commit */\n")
        f.write("#define RADAR_POINTS %d\n" % len(points))
        f.write("static const struct { uint32_t hash; float x, z; int shrine; } radar_points[RADAR_POINTS + 1] = {\n")
        f.writelines("    {0x%08xu, %.1ff, %.1ff, %d},\n" % p for p in points)
        f.write("    {0, 0, 0, 0}\n};\n")
        f.write("static const char *const shrine_names[137] = {\n")
        f.writelines("    %s,\n" % json.dumps(n, ensure_ascii=False) for n in names)
        f.write("};\n")
        for label, values in (("PLACE", places), ("PICTURE", pictures)):
            f.write("#define %sS %d\n" % (label, len(values)))
            f.write("static const uint32_t %s_hash[%sS + 1] = {%s0};\n"
                    % (label.lower(), label, "".join("0x%08xu, " % h for h in values)))
        f.write("#define LEVELS %d\n" % len(level))
        f.write("static const struct { uint32_t hash; float point; } level_points[LEVELS + 1] = {\n")
        f.writelines("    {0x%08xu, %.1ff},\n" % p for p in level)
        f.write("    {0, 0}\n};\n")


def build(root, kit, info, work, gen, clang, out=None, name=APP_NAME, split=False):
    """Compile our objects; return ({kit object: its replacement}, list of extra objects).

    split: for the app without game code (scripts/app_zip.py). The radar data is then a file that is read at the start."""
    out = out or os.path.join(work, "runtime")
    os.makedirs(out, exist_ok=True)
    host = os.path.join(kit, "src", "host")
    with open(os.path.join(host, "ps5", "nup_romfs.c"), encoding="utf-8") as f:
        nup = patched(f.read())
    nup_c = os.path.join(out, "nup_romfs.c")
    with open(nup_c, "w", encoding="utf-8") as f:
        f.write(nup)
    # Same flags as the translated code, so the Ctx layout and the guest address mapping match.
    rt64 = os.path.join(work, "rt64")
    place = lambda a: a.replace("{kit}", kit).replace("{rt64}", rt64).replace("{gen}", gen).replace("{work}", work)
    flags = [place(a) for a in info["target_flags"] + info["game_flags"]] + ['-DAPP_NAME="%s"' % name]
    runtime = os.path.join(root, "src", "runtime")
    if split:
        with open(os.path.join(out, "radar_data.h"), "w") as f:
            f.write('#include "%s"\n' % os.path.join(root, "src", "split", "radar_file.h"))
    else:
        radar_header(os.path.join(work, "radar.json"), os.path.join(out, "radar_data.h"))
    # The menu artwork, made by scripts/notes_art.py. Without it the file is empty and the plain menu is used.
    atlas = os.path.join(root, "title", "menu", "atlas.z")
    with open(os.path.join(out, "notes_art.rgba"), "wb") as f:
        if os.path.exists(atlas):
            with open(atlas, "rb") as packed:
                f.write(zlib.decompress(packed.read()))
    jobs = [("host_ps5_nup_romfs.o", nup_c, [os.path.join(host, "ps5"), runtime])]
    jobs += [("pero_%s.o" % f[:-2], os.path.join(runtime, f), [host, out]) for f in sorted(os.listdir(runtime)) if f.endswith("_hle.c")]
    objects = []
    for file, source, includes in jobs:
        obj = os.path.join(out, file)
        subprocess.run([clang] + flags + ["-O2", "-Wall", "-Wno-unused-function"] + ["-I" + i for i in includes] +
                       ["-c", source, "-o", obj], check=True)
        objects.append(obj)
    replaced = {"host_ps5_nup_romfs.o": objects[0]}
    objcopy = os.path.join(os.path.dirname(clang), "llvm-objcopy")
    for kit_name, symbols in WEAKEN.items():
        replaced[kit_name] = os.path.join(out, kit_name)
        subprocess.run([objcopy] + ["--weaken-symbol=" + s for s in symbols] +
                       ["--redefine-sym=%s=%s" % pair for pair in RENAME.get(kit_name, {}).items()] +
                       [os.path.join(kit, "obj", kit_name), replaced[kit_name]], check=True)
    return replaced, objects[1:]
