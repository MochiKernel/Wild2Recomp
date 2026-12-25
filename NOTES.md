# Wild2Recomp notes (formerly PeroOunce-BOTW)

A development log. "User" is the project owner, who tests on the PS5. Later entries correct earlier ones.

## Phase 1: empty skeleton (DONE, 2026-12-23)
- Goal: BotW Switch 2 Edition on PS5. Game files stay on the computer and never enter Git.
- Build on a Mac: llvm@18 (Homebrew) + ps5-kit-v1 in ~/ps5-kit, run scripts/build.sh.
- Once only: scripts/get-native-tool.sh (compiles the packaging tool). Output: build/PPSA99300/.
- Install: copy that folder to /data/homebrew/ on the PS5. ShadowMountPlus requires sce_sys/icon0.png.
- Personal artwork goes in title-local/sce_sys/ (not in Git).
- Tested on PS5: the icon appears and the app opens. The GitHub Actions workflow has never been run.
- The translation phase must be built locally; the Mac disk has about 9 GB left.

## Phase 2: get to know the Switch 2 binary (DONE, 2026-12-23)
- Extract: scripts/extract_exefs.py <dump.nup> into work/ (ignored by Git). Numbers: scripts/survey.py.
- Code: main 22.4 MB (123,118 functions), sdk 7.7 MB (38,272), subsdk0 0.7 MB (1,906).
- System imports: 778 symbols (nn::os 107, codec 87, movie 77, audio 75); NVN: 729 function names in main.
- Rough estimate: 278 of 778 imports are named in the ps5-kit runtime source.
- Phase 3 risks: little disk space on the Mac; the kit's translator has Linux parts that must be built for Mac.

## Phase 3: try the translator (DONE, 2026-12-23)
- scripts/lift.sh (the ps5-kit/Longshot translator): 172,062 functions translated in 35 s, 1.4 GB RAM.
- Output: 31 code_*.c files (657 MB) + a 55 MB image in work/lift. No BR without a table.
- Trial compile: one code_*.c (24 MB) + a runtime file succeeded with clang 18 (35 s, 1.7 GB RAM).
- Not yet: compile everything, link, run. numpy skipped, 26 porter::* imports have no implementation.
- "100% translated" does not mean it runs correctly.

## Phase 4: compile and link (DONE, 2026-12-23)
- scripts/build_game.py: 38 files compiled (416 s), linked (341 MB), packaged in work/out/PPSA99300 (308 MB).
- eboot.bin is 257 MB, integrity valid. Derived from the game: do not commit or upload it.
- Not tested on PS5. numpy installed in tools/venv; the ADR analysis found 0 new entries.
- The dump on the PS5 is expected at /data/perounce/botw.nup (HOS_PS5_NUP; change it with --nup).
- It reads the romfs of the title with the highest version (in this dump: title 0, 15 GB); to be confirmed at boot.

## Phase 5: boot on PS5 (BOOTS, 2026-12-23)
- Reaches the title menu and the Sheikah Slate scene; text and pictures look right. Long play and save/load not tested.
- Message queues, audio voice state, save/clock functions: hooks missing from the kit are in src/runtime/.
- Model heap full: a merged size table (scripts/merge_rstb.py) is sent as a mod to /data/perounce/mods.
- Incomplete jump tables: scripts/jump_tables.py + lift_patch.py (2 in the SDK still miss branches).
- Scrambled textures: BotW's files use the Switch 1 layout, the kit the Switch 2 one (src/runtime/tiling_hle.c); CPU only.
- Left: GPU unswizzle shader (loading hangs), closing the app from the menu, Zelda Notes stub, removing diagnostics.

## Phase 5: continued play (2026-12-23)
- Fixed: crash when opening the inventory/saves (thumbnail buffer, thumb_hle.c).
- Fixed: striped walls/ground (nvnSamplerCompare missing from the kit, sampler_hle.c).
- Minor open issue: a thin black line across the view at Link's distance, on grass and rock, following the camera. Not frame
  generation (tested off). Guess: a shadow map boundary (not proven).

## Phase 5: cutscenes and frame rate (2026-12-23)
- The frame rate follows the game's present interval (30 fps). The kit used to force interval 1, so the game ran too fast.
- Cutscene videos cannot play: the Demo_CallDemo step that plays a video is skipped (src/runtime/event_hle.c). If a video
  is started but not played, the camera and the warp after it get stuck.
- Tested: the Great Plateau tower and King Rhoam at the Temple of Time (Paraglider received). The 3D scene in Demo154_1
  is skipped as well.
- Zelda memories pass the video name as an argument: fix written, not tested.
- Event steps and everything else on stderr: /data/perounce/log.txt (log_hle.c). log.prev.txt = the session before.
- Left: a real video player, callers of videos 143_x/147_0/165_x not confirmed, removing diagnostics.

## TODO: target 60 fps (16.67 ms/frame), not started
1. Check the internal render target: really 1920x1080, or does the game still render 2560x1440 and scale down?
2. Check for a 30 fps VSync / frame pacing cap or a GPU sync holding frames at ~33 ms (`HOS_GAME_INTERVAL`, present interval).
3. Temporarily turn off the event log in `pero_event_trace`; keep only the `Demo_CallDemo` video skip.
4. Propose the 1-2 safest, highest-impact changes **before** rebuilding.
- Lead: the game calls `nn::oe::SetGraphicsTargetFrameRate` but the kit does not implement it (seen in klog).
- Careful: with unlocked fps Link used to run/climb too fast (fast-forward). Game speed must be checked too.

## PeroConfig (2026-12-24)
- `user/perounce.cfg`: `durability=1|2|4|unbreakable`, `color=vanilla|crisp|vivid`; read every second, can be changed while playing.
- Tested on PS5: unbreakable (weapon against a Bokoblin, life unchanged) and vivid (visible). Vivid lowered 30% -> 15% (not built for the PS5 yet).
- Not tested: 2x/4x, crisp, bows/shields/thrown weapons.
- Not done: move speed (function not found), 3 rows in Settings instead of ZELDA NOTES (rows are built by code).
- "PlayStation 5 Edition" banner: `scripts/title_logo.py`, mod `perounce-logo`.
- Crash at Continue: came from our own event log (read an empty pointer), fixed.
- "Indirect jump" crash (NavMesh): a jump table using a bit mask was only half translated; `scripts/jump_tables.py` now lists it (8 tables). The new build is on the PS5, not tested.
- Horse name keyboard: `nn::swkbd` connected to the PS5 keyboard (`src/runtime/swkbd_hle.c`). Tested on PS5: the keyboard opens and the name works.
- DualSense gyro (`src/runtime/gyro_hle.c`): tested on PS5, aiming works.

## In-game menu + new cheats (2026-12-24, night)
- L3+R3 opens the "Sheikah Slate" menu (`menu_hle.c` input, `menu_draw_hle.c` look), auto-saved to `user/perounce.cfg`. Tested on PS5: works.
- New, not tested: `rune=instant` (Bomb, Stasis) and `champion=fast|instant` (`cooldown_hle.c`, Link's parameter object f_813b4098, confirmed by the crc32 of the names).
- Cutscene video: the game's video heap only fits 5 frames of 1080p, the game asks for 8. We now ask for 4 (`pero_vd_frames`), not tested. `video=off` on the PS5.
- FSR/framegen: not needed for now; the log shows the GPU is not the limit (0.1 ms wait), the game itself asks for interval 2 at 30 fps.
- 60 fps (from klog, 2026-12-24): the game changes its present interval between 1/2/3 by scene. Even at interval 1 it often drops below 45 fps, so the limit is performance (CPU/replay), not a switch. `SetGraphicsTargetFrameRate` is not implemented, but it only sets a value. Needs profiling, not done.

## Cutscene video: the real format (2026-12-24, confirmed from the dump)
- All 36 FMVs = `Movie/<name>.webm`, VP9 1920x1080 30 fps, **no audio track**. The early note "MP4 + AAC" was wrong.
- Video: the kit's FFmpeg (VP9), limited to 4 output frames (`pero_vd_frames`). Not tested on PS5; `video=off` still skips.
- An AAC decoder that was written has been removed (not needed). Cutscene sound probably comes from the game's sound system; not confirmed.

## Zelda Notes offline, Phase A (2026-12-24)
- Cause of "Connecting...": the `porter` service (libPorterDll) is missing, and the `isAuthenticated` stub = 0 is read as "still waiting".
- Fix: `f_809b0e14` (tryConnect) answers 0 at once (`src/runtime/porter_hle.c`; `splice.py` can now add hooks that return early).
- Not tested on PS5. Plan for the overlay, radar and tools: `ZELDA_NOTES_PLAN.md`.

## Shrine/Korok radar (2026-12-24)
- Link's position: hook on constructor `f_8098846c`; X/Z at `+0x3A4/+0x3C4`. Flags: `**(0x81eaaa30)` -> `+0xbe0` -> bool array.
- The coordinate table is generated at build time from `work/radar.json` (`scripts/radar_data.py`), not in Git.
- HUD in the top right corner, "Radar HUD" toggle in the menu (`radar=on` in perounce.cfg). Not tested on PS5.

## Radar test on PS5 (2026-12-24)
- The radar works: in Kakariko it showed Korok `W 3 m` exactly at the frog statue puzzle.
- Zelda Notes crash: when tryConnect answers "not connected", `f_809b0fc8` reads a NULL porter object (+0xd0). A hook on `f_809b0fc8` answers "no". Not tested.
- The radar arrow now follows Link's direction (up = forward), 3rd matrix column `+0x3A0/+0x3C0`; the sign is checked while Link moves (logged to klog). Not tested.
- PS5 test: the radar HUD is fine, and klog says the direction is the same as the matrix column. Zelda Notes: exits cleanly, no crash (as expected offline).

## Our own Zelda Notes screen (2026-12-24)
- 3 tabs: Stats, Radar, Settings (L1/R1). Opened from the game's Zelda Notes button (`lr 0x809b8024`) or L3+R3.
- Stats: s32/f32 flags found by the CRC32 of their name (value `+0x18`, hash `+0x1C`); missing ones show "-".
- Not there yet: Spirit Orbs (needs the inventory) and a Tools tab (the itemGet function has not been looked for).

## Zelda Notes v2 (2026-12-24)
- Stats: enemy level score (LevelSensor x kills, up to 10), playtime, places (199), Compendium (388), Mon, champion relics, bars + medals.
- Radar: 500 m sonar + Shrine names. Notes: 18 regions, unlocked when a `Location_*` flag is > 0 (our own text).
- Generated data: `scripts/radar_data.py <dump.nup> work/radar.json` (do not commit). Not tested on PS5.
- An enemy score of 0 is correct: the LevelSensor table does not count red and blue Bokoblins/Moblins.
- Impa's video: the decoder works, then a crash at `f_80d3382c` (draw buffer of the thread index = NULL). The old guard was not enough (the crash moved to `f_80bcd1c4`). Cause: broken thread index from TLS; `pero_draw_index` (entry of `f_80d308dc`) replaces it with the core number. Not tested.
- Video crash (continued): `f_80bcd1c4` reads TLS slot 0 directly, so the index guard is not enough. `tls_hle.c` keeps slot 0 empty + logs who writes slot 0. Not tested.
- Black video: the decoder thread wakes once (before Start), clears the submission-ready signal, and the kit never raises it again. `video_hle.c` raises it at Start and before each submit. Not tested. (The earlier exit happened because `video_hle.c` was overwritten and the decoder init was lost; restored.)
- Video still black (2026-12-24): the decoder is alive, but the extractor thread (`nn::movie::MediaExtractor`) never gets the "sample ready" signal, so no data is sent. Added `pero: mx ...` logs (movie_hle.c + splice.py) to find where it breaks; remove them once video works.
- Cause narrowed down: `MediaExtractorWorker` is stuck in `nandroid::MediaBufferGroup::acquire_buffer` (reading the first webm frame), and `ExtractorAdapterThread` waits for it. `MovieMalloc` is suspected; `pero: mx` buffer/malloc logs to confirm.
- Confirmed: `MovieMalloc(9715)` fails because `MovieHeap` (170 MB, fixed size in `f_812c7594`) is full. The heap cannot be enlarged (234 MB = 0, crash). The real fix being tried: the kit's image pools (4 x 8 MB, unused) are shrunk in `video_hle.c`. Not tested.
- The video runs to the end but is black and skips: only 155 of ~5200 frames reach the decoder. The kit rejects a submit when 16 are waiting (`0x1c266f`) and BotW's library drops that frame. Fix being tried: `HOS_VIDEO_INPUT_LIMIT=0` (build_game.py), signal only after a frame is accepted. Not tested.
- Black video (subtitles only): the picture is drawn and then goes through a chain of 10 programs; the kit does not translate that chain on AMD without `RX_VK_NETWORK_KEEP`. Added `=all` (build_game.py). Also: the end marker no longer raises the signal (it caused 40 thousand repeats, 3 fps). Not tested.
- Impa's video now shows on PS5 (`RX_VK_NETWORK_KEEP=all`). After the first seconds: a flat 30 fps, GPU 8.3 ms, following the movie clock. Only the start stutters (one 1.2 s frame, 22 pictures skipped).
- Choppy video sound for the whole video (game sound is fine). All video frames are read in the first 2 s, so it is not the file reader. A meter was added for audio voices (audio_hle.c, AppendWaveBuffer wrapped). Not tested.
- The first meter stayed silent: video sound is not many small buffers. Replaced with a ring buffer meter. Also: the full run is 28.9 fps (not 30) -> 2-3 movie pictures skipped every 2 s. Not tested.
- The looping buffers are all static (not video sound). The first meter missed the streams (0.3 s buffers, <20 in 3 s). Third meter: audio streams (empty queue + play state changes). Built, not sent.
- Stream meter: during video there are 6 stream voices (14336 samples/buffer), the queue is never empty after the start, but the play state changes ~10 times every 3 s -> the game itself may pause/play to stay in sync (not confirmed; frames at 28.9 fps).
- **Cause of the choppy video sound:** the movie player pauses/resumes the sound every 0.3 s (it counts 1 picture = 1/60 s; the real rate is 30/s: 1430 pictures/60 = 23.8 s against 24.0 s of sound). Fix: ignore Pause for the video's stream voices while pictures are being read (audio_hle.c). Not tested.
- -O2 build + 1440p output (HOS_OUTPUT_RES/HOS_PS5_DISPLAY). Not 60 fps yet: during gameplay the game itself asks for frame interval 2 (30 fps), so a frame interval log was added to find out why. Video diagnostic hooks removed.
- Frame interval: the game does not lock 30, its frame rate varies (f_80e10ef4): work <15.8 ms = 60, <33 ms = 30, more = 20. 1440p session: GPU 9.4 ms, only intervals 2 and 3. Added the `pero: frame` measurement (menu_hle.c).
- Wait meter (frameprof_hle.c): work 20-37 ms, main thread CPU ~10 ms, waits through svc/vcore = 0. Next: the kit's sampler (HOS_PS5_SAMPLE=180,90 in the env; file ps5_samples.txt).
- **Cause of 30 fps:** the kit's sampler shows the main thread waiting for a sead::CriticalSection (51% of the time) held by the present thread while the kit sleeps in nvnWindowAcquireTexture. Fix: the sleep was moved before the lock (pacing_hle.c). Not tested.
- Pacing moved out of the lock: not enough (frame work in Kakariko is still 20-35 ms, vi 25-28 fps). The lock in f_80b6cddc also covers replay/present (vtable+0x108). Next: sample again with this build.
- Second sample: the sleep is out of the lock (mutex 51% -> 20%); what is left inside is nvnQueueSubmitCommands (replay on the present thread). Trying RX_VK_ASYNC=1 (the kit's render thread, env only). Remove that line if it crashes/glitches.
- RX_VK_ASYNC=1: no crash/glitch, the mutex is gone, median ~30 -> ~34 fps, sometimes interval 1. New limit: the render thread waits in framegen_record 44% of the time (frame_generation=2 in the PS5 options). Trying RX_VK_FRAMEGEN=0.
- RX_VK_FRAMEGEN=0: the render thread no longer waits for framegen, but fps did not rise (median ~31 against ~34, not the same place). Drops to ~20 fps come from the render thread. ASYNC + FRAMEGEN=0 stay in build_game.py.
- Performance work closed for now (no 60 fps yet): frameprof_hle.c and the sampler removed. pacing_hle.c stays. To measure again: add HOS_PS5_SAMPLE=<start>,<seconds> to the env.
- **Ganon (2026-12-24, 100% save in slot 4):** Calamity + Beast Ganon through to the credits, no crash. During the fight median ~36 fps, the game chose 30 fps (interval 2) 2/3 of the time, worst ~19. One video (entering Beast Ganon) had no sound, then sound came back; cause not investigated.
- Blocky memory album: 854x480 JPEG pictures are tiled by the game in the Switch 2 layout; tiling_hle.c passes that size through. Lip sync: the kit counts the video clock from the first picture read (not from the sound); a `pero: sync:` meter was added (temporary).
- Memory test (Demo129_0): the soundtrack's 6 voices are opened and played (sound vs picture only 0.15 s apart, no drift) but silent; the 854x480 fix was never hit. Temporary logs: texture sizes (tiling_hle), new voices during video, HOS_AUDIO_TRACE/STATS in the env (added by hand).
- Album: the full 854x480 picture is fine; the 214x120 thumbnail was added to tiling_hle.c. Camera crash = invalid target from f_807e03b0 (guard in camera_hle.c, not tested). Note: subtract 0x400000 from PS5 backtrace addresses.
- Silent memory music: the game sets the video voice volume to 0 (+pause) 0.56 s after the start and raises it after the video ends. Now ignored (audio_hle.c). Compendium pictures 280x280/140x140 passed through (tiling_hle.c). Not tested.
- Confirmed by the user: Compendium pictures and memory music work. Camera target names still do not appear (the guard did not even run); a live log pero_camera_watch was added.
- Camera shows no names: a 1x1 GPU pick (f_80f67000 -> f_80f675f0 -> a 0x250 structure) stores the actor pointer as 4x16-bit; the readback gets the upper half (5) but the lower half is 0. The cause is in the kit's render/readback, not confirmed. The guard in camera_hle.c avoids the crash.

- 2026-12-24 vibration: the game sends small values (at most 0.15/1), so gameplay vibration cannot be felt. src/runtime/rumble_hle.c raises them with a square root curve (overrides hos_sdl_pad_rumble). Not tested on PS5.
- 2026-12-24 Zelda Notes: the Settings tab uses a template picture (settings.jpg -> notes_art.rgba, embedded by notes_art_hle.c, drawn as an ImGui texture). Text/highlight are still drawn by code. No picture = the old menu. Mac preview OK, not tested on PS5.
- 2026-12-24 Zelda Notes: all four tabs use pictures ({stats,radar,notes,settings}.jpg -> 2x2 atlas 2068x1450). Settings confirmed on PS5; Stats/Radar/Notes only previewed on the Mac.
- 2026-12-24 night: all four Zelda Notes tabs (pictures) confirmed on PS5 from screenshots. Radar dots not tested because the save is at 100% (everything says "All found!"). Not committed.
- 2026-12-24 night: trophy popups are in English. R2 (ZR/bow) gets resistance through scePadSetTriggerEffect (rumble_hle.c, parameter layout from community reverse engineering, not tested on PS5; log `pero: trigger ...`).
- 2026-12-24 night: DualSense haptics (src/runtime/haptic_hle.c): vibration port 10 + mode 1; content = impacts from game audio (120 Hz low-pass, background removed) + synthesised game vibration. On failure = normal motors. Not tested on PS5. Phase 2: drawing/releasing the bow.
- 2026-12-24 night: haptics + R2 trigger confirmed by the user on PS5 (a bomb hitting Link is strong, a distant bomb weak, music silent).
- 2026-12-24 night: haptics phase 2 (bow): an 80-150 Hz hum on the right that grows tighter while R2 is held, a kick on release. Built, not tested on PS5.
- 2026-12-24 night: bow feel confirmed by the user on PS5, BOW_HUM 0.18 / BOW_KICK 0.9 stay.
- 2026-12-24 night: haptics phase 3: weapon hits (weapon life hook) + low stamina heartbeat (hook f_809a4de8, stamina value still a guess: check the `pero: stamina` log). Built, not tested.
- 2026-12-24 night: the right stamina is read in f_809a4ef8 (before the setter f_80981afc; max = *(*(x0+96)+6276)); the old guess (18.0) was wrong. Weapon hits made stronger. Built, not tested.
- 2026-12-24 night: stamina heartbeat = below 1 wheel (1000), while draining and recovering. Built, not tested.
- 2026-12-24 night: stamina heartbeat confirmed by the user on PS5 (draining + recovering, below 1 wheel).
- 2026-12-24 night: stronger colours (crisp 1.2/1.15, vivid 1.45) + a Fog option (normal/light/off) in Settings; fog_hle.c edits WorldMgr/normal.bwinfo when TitleBG.pack is read (needs a restart). Tested on the Mac with the real file, not tested on PS5.
- 2026-12-24 night: Fog v1 (FogStart/End) is applied (414 values) but the user saw no difference. v2 adds SfParam_attenuation + afParam_attenuationForGrd (Off = 0, Light = 0.4x), meaning taken from the names only. Built, not tested.
- 2026-12-25: colour used to be overwritten by the game every frame; now multiplied at f_80c3c01c (shader uniform). Crisp 1.25/gamma 0.9, Vivid 1.6/0.95. Fog Light made stronger (6x, haze 0.15x); the user confirmed Off is visible. Built, not tested.
- 2026-12-25 colour: presets are not visible because the shader variant is chosen from the original values (flag +0x1378: 0x08 sat, 0x10 bright, 0x20 gamma, set by f_80c3cd3c). Default values = the variant without HSB/gamma. Fix: hook pero_color_flags sets the flags + dirty (0x02) before f_80c3c530. Build OK, not tested on PS5.
- 2026-12-25 colour (continued): colour is baked into a LUT only once (f_80c3c01c leaves early if bit 0x01 is off), so changing the preset while playing does nothing. pero_color_flags moved to the start of the function, forces a new bake when the preset changes + turns on the enable (+544). Blocky save pictures: caption.jpg 512x288 / 256x144 added to tiling_hle.c. Not tested on PS5.
- 2026-12-25 colour (3): the log confirms the LUT is baked again on each preset change, but it looks the same; the reason inside the kit's renderer (.o, no source) is unknown. Added: bake every frame + a hook on the LUT scale/offset at f_80d0a024 (sent to the tonemap every frame): contrast/saturation 1.15 / 1.35 around 0.30. Save pictures 512x288 confirmed fine. Not tested.
- 2026-12-25 colour (4): changing the LUT scale/offset also runs according to the log, but the screen is the same. The Color option was REMOVED (4 failed attempts, no source for the kit's renderer); colour = original game. Fog moved into its slot in the menu, 7 rows; the palette icon is covered when the atlas is built.

## Preparing for open source, phase 1 (2026-12-25)
- Public name: **Wild2Recomp**. The PS5 folder `/data/perounce` and the title ID stay, so settings and saves are not lost.
- Added: README, LICENSE (GPL-3), our own icon and banner. The Zelda Notes menu pictures moved to `title/menu/`.
- `scripts/splice.py` uses addresses (LR) only, no more snippets of translated code.
- A release will be the builder zip, not `eboot.bin` (the build output holds game code + `image.bin`).
- Next: a one-command build (including `merge_rstb.py`), a test from an empty folder, check RecompStore's requirements.
- Idea for later: split the game code into a `.prx`. 573 runtime functions + 20 symbols the other way must be connected; not tested on PS5.

## Preparing for open source, phase 2: builder (2026-12-25)
- `Wild2Recomp.command` opens a UI in the browser (`builder/app.py` + `index.html`); the real engine is `builder/build.py`, one command.
- Engine: checks the Mac/tools/disk/.nup, gets ps5-kit (pinned SHA-256), takes the RSTB tables + radar straight from the .nup, lifts, compiles, packages into `dist/data`.
- Tested: .nup checks, page look, the RSTB table is byte-identical to the mod on the PS5. A full build from an empty folder takes 29 minutes and gives the same 172,048 translated functions as the usual build; a rebuild takes 78 s. Cancel stops every process. **Not yet:** the macOS file picker, the real ps5-kit download, and running this build on the PS5.
- DLC is optional: without it, `radar_data.py` takes the 120 Shrines from the base game map (median position difference 2.5 m) and the Compendium becomes 385. Tested on the Mac with a simulated dump; not on PS5.
- Next phase: an AppImage for Linux and Windows (through WSL2), packaged by GitHub Actions. Still Mac-only: Homebrew, osascript, `open`, `cp -c`, caffeinate, the LLVM path.

## Frame rate, 2026-12-25

- The GPU is not the limit (7.6 ms a frame at 1440p). In busy fields (3600 draws, 430 passes) one render thread needed 18-24 ms.
- Test 1, `RX_VK_READBACK_NO_CATCHUP=1`: no real change (28.0 -> 27.0 fps in the busiest scenes). Not kept.
- Test 2, `RX_VK_PARALLEL=4` instead of `RX_VK_RECORDER=thread`: 28.0 -> 35.9 fps at 3300+ draws, no glitches seen. Kept.
- Left: the main thread waits about 15 ms at a time in nvnSyncWait; the present path costs 4 ms. Profile before the next change.
- With `RX_VK_PARALLEL` the kit's "GPU time" line shows 0.3 ms: do not trust it in that mode.

## log.txt, 2026-12-25

- src/runtime/log_hle.c replaces the kit's stderr reader, so klog still works. Two threads of its own: reader (memory only) and writer (file, once a second).
- Never write files from a game thread: one write can take about 60 ms on the console. The old events.log did that on every event; removed.
- A crash report line ("unhandled signal", "SIGNAL_") writes the buffer at once. 4 MB per file, then log.old.txt.
- VERSION is in log_hle.c. Raise it for each release.

## Linux builder, phase 1, 2026-12-25

- The same scripts now have a Linux path; the Mac path is unchanged. Not yet run on a real Linux computer.
- On Linux x86-64 the kit's own ps5-native-tool and liba64emit.so are used, so no host C++ compiler is needed. LLVM 18 must have llvm-objcopy (the kit's tools do not).
- WILD2_LLVM and WILD2_PYTHON point the builder at the tools inside the AppImage. Without them it uses Homebrew or apt.
- ImageMagick is no longer needed to build: title/menu/atlas.z is made once by scripts/notes_art.py. Run that after changing a menu picture.
- File picker: osascript, zenity or kdialog. The .nup path can also be given on the command line.
- Next: phase 2 = AppImage made by GitHub Actions (starts, checks, compiles without game files). Phase 3 = WSL (Windows file picker, browser). Phase 4 = a real build by someone on Linux.

## Linux builder, phase 2: the AppImage

- packaging/appimage.sh makes it on Ubuntu 24.04: our scripts (from Git only), Python 3.13, the packages, LLVM 18, zstd. Every download has a fixed version and checksum. Needs glibc 2.39 or newer.
- packaging/AppRun copies the scripts to ~/Wild2Recomp-builder (the AppImage is read-only) and refuses a folder that is not its own.
- builder/selftest.py checks every tool without a game: kit, translator helpers, compile, link, ps5-native-tool. `--selftest` in the AppImage.
- .github/workflows/appimage.yml builds it and runs the self-test in clean Ubuntu, Debian, Fedora and Arch containers.
- Two builds cannot run at once (work/builder.lock). Without a terminal the page's server closes itself after 30 minutes without a visit.

## Linux builder, phase 3: Windows through WSL

- Phase 2 passed on GitHub on 2026-12-25: AppImage made, self-test on four distributions, builder page opened.
- packaging/Wild2Recomp.bat starts the AppImage in WSL. A .nup can be dragged onto it.
- In WSL the file picker, the browser and "Open folder" are Windows programs, started through powershell.exe (app.py: powershell, wsl_path).
- The windows job in appimage.yml runs the self-test through the .bat. The file picker itself needs a person: not tested.
- WSL gets half of the computer's memory; the builder checks for 3.5 GB or more.
- Phase 4 (a full game build on Linux or Windows) is left to users: the README says it is experimental.
- Home screen art: title/sce_sys/icon0.png and pic0.dds, made by scripts/title_art.py (its own BC7 encoder). build_game.py copies pic0 to pic1. A PS5 accepted the files; how they look there is not confirmed.

## Version 0.1.1, 2026-12-25

- Title ID is now PPSA99330. PPSA99300 belongs to another port in both PS5 stores. The ID is set in title/sce_sys/param.json only (plus CMakeLists.txt and build-ps5.yml for the skeleton).
- Our folder on the PS5 is /data/wild2recomp (it was /data/perounce; older entries here still say that). The name is set in scripts/app_name.py.
- Saves, settings and trophies moved to its user folder (log_hle.c, choose_user_dir). The stores replace the whole app folder on an update. Tested on PS5: old saves load, a new save is written there.
- Crash about 28 s after Continue: with RX_VK_PARALLEL two functions of the kit read the shader table without its lock. shader_lock_hle.c takes it. 8 minutes and several starts on the PS5 without a crash since; it depends on timing, so watch for it.
- RX_VK_LOAD=create: after a first session with an empty shader cache the kit loaded all shaders before the title at every start (75 s) and one pipeline never finished. Menu button icons were missing in that session and came back with this line and the old driver cache. Which of the two fixed it was not tested.
- ShadowMountPlus can fail with "TitleDir bridge unavailable" when a new title is added. Restart the PS5 and jailbreak again.
- Raise VERSION (log_hle.c) and contentVersion (param.json) together for each release.

## Version 0.1.2 and the store app, 2026-12-25

- src/main.c is no longer an empty skeleton: it is the small app for the PS5 stores. It shows store/screen.png (drawn by scripts/store_screen.py) and whether a .nup is in our folder. Tested on PS5 with its own ID (scripts/store_zip.py --test, PPSA99331): picture, QR code and closing are fine.
- scripts/build.sh, then scripts/store_zip.py make dist/store/PPSA99330.zip. The zip must never hold a game build or anything from title-local/.
- ProsperoStore offers an update when contentVersion goes up. The game build and the zip of one release have the same one, so a built game is only replaced by a newer release.
- The tile is called Wild2Recomp. title-local/title-name.txt changes it for your own build.
- What was really played: the opening area from the start. Ganon and the credits were tried with a completed save from elsewhere, so the game has not been played through.
- Picture: the game's window is cropped to 2560x1440 and the console's framebuffers are 2560x1440.
