# Zelda Notes & Companion Overlay: plan

Replace the online Zelda Notes service with our own offline overlay. In-game text is **English only**.

## Phase A: the "Connecting..." soft-lock (done, not tested on PS5)
- Cause: `libPorterDll` does not exist in the recomp, so `isAuthenticated` is a stub that answers 0. The game reads 0 as "no answer
  yet" and waits forever.
- Fix: `f_809b0e14` (the game's tryConnect) answers 0 = not available at once (`src/runtime/porter_hle.c`, `scripts/splice.py`).
- 4 screens call this function (0x809b8020, 0x80a6b448, 0x80ab35d8, 0x80b132c4). Which one is the "ZELDA NOTES Setting" menu is not confirmed.
- Background telemetry (Messaging, Ugcstore) is all empty stubs: no network at all.

## Phase B: read the save flags straight from RAM (read only)
There is no need to read the `game_data.sav` file; the game already holds every flag in memory.
```
Manager*      M = **(0x81eaaa30)
TriggerParam* P = *(*(M + 0xbe0))
arrays by type at P + 0x8 + 0x10*type : { s32 num; s32 max; u64 ptrs }   (bool = 0, s32 = 1)
FlagBool: value u8  @ +0x0B, hash u32 @ +0x0C
FlagS32 : value s32 @ +0x18, hash u32 @ +0x1C
hash = CRC32(flag name)
```
`M`, `+0xbe0` and the array layout are confirmed from the disassembly. The offsets inside `FlagBool`/`FlagS32` come from the class
sizes in the zeldaret/botw decomp: **confirm them with a log on the PS5** (for example `CurrentRupee` must match the screen).

| Display | Flag |
|---|---|
| Rupees | `CurrentRupee` |
| Korok seeds | `KorokNutsNum`; each one: `MainField_Npc_HiddenKorok*_<HashId>` (900 names are in the binary) |
| Shrines | `Clear_Dungeon000` and so on (format `Clear_Dungeon%03d`) |
| Spirit Orbs | count of the item `Obj_DungeonClearSeal` in the inventory |
| Hearts / Stamina | `MaxHartValue`, `CurrentHart`, `StaminaMax` |
| Enemies | the game only counts bosses: `DefeatedForestGiantNum` (Hinox), `DefeatedGolemNum` (Talus), `DefeatedSandwormNum` (Molduga). There is no total for all enemies |

The names `IsCleared_DungeonXXX` / `IsGet_Obj_KorokSeed_XXX` from the reference do not exist in this game; the right ones are in the table.

## Phase C: overlay (larger, with tabs)
Builds on the existing Sheikah menu (`menu_hle.c`, `menu_draw_hle.c`), opened with L3+R3 (and later from the game's Zelda Notes menu).
A nearly full-screen panel, L1/R1 change tabs:

- **Stats**: large cards for Rupees, Spirit Orbs, Shrines x/120+, Koroks x/900, bosses defeated.
- **Radar**: the 3 nearest Shrines + 3 nearest Koroks not done yet; can be pinned as a small HUD in the corner.
- **Tools**: Repair weapon/bow/shield, Full hearts & stamina, Add rupees, Daily gift (once a day, random; the item name is shown).
- **Settings**: the current cheat menu.

## Phase D: Radar
- `distance = sqrt(dx*dx + dz*dz)`, `dx = X_target - X_link`, `dz = Z_target - Z_link`.
- In BotW +X = east and +Z = **south**, so bearing = `atan2(dx, -dz)` (0 = north, clockwise), split into 8 directions.
- The table `flag name -> X, Z` is **ready**, from your own dump: `scripts/radar_data.py <dump.nup> work/radar.json`
  (136 Shrines, 900 Koroks; all 900 names match the ones in the game). `work/radar.json` is game data: do not commit it.
- Link's position **was found** (PlayerInfo is not needed): Player constructor `f_8098846c`, vtable `0x81DB0698`,
  X/Y/Z = object `+0x3A4 / +0x3B4 / +0x3C4` (mMtx @ `+0x398`).
- The radar HUD **is built** (`radar_hle.c`, L3+R3 menu, row "Radar HUD"), not tested on PS5.
  Limits: only right in the overworld (Shrine interiors use other coordinates); the arrow follows the map (north = up), not the camera.

## Phase E: Tools (writes to the game)
- Write through the game's own functions, not by poking memory, so the save and the UI follow.
- Not looked for yet: the s32 flag setter, `PauseMenuDataMgr::itemGet(name, value, modifier)` to give items, and the weapon being held.
- Back up the save before testing the Tools tab.

## Order of work
A (test first) -> B -> C (Stats) -> D (Radar) -> E (Tools). One phase, test, then continue.

## Status 2026-12-24
- Phase A (soft-lock) and Phase D (radar) tested on PS5. Phase B (stats) and Phase C (tabbed overlay) built, not tested.
- Not done: Spirit Orbs, Phase E (Tools).
