# Trophies (popup notifications): `src/runtime/trophy_hle.c`

How it works: after the game writes a save (auto or manual), the runtime reads `game_data.sav`, checks the flags below, and
shows a PS5 notification for anything newly achieved. The list of unlocked trophies is kept in `/data/wild2recomp/user/`.
Every flag name is confirmed to exist in the save (CRC32 of the name = the key in the file). When each flag changes in the game is
**not tested**.

| # | Title | Requirement | Flag |
|---|---|---|---|
| **Story** | | | |
| 1 | Off the Plateau | Get the Paraglider | `IsGet_PlayerStole2` |
| 2 | Meeting Impa | Reach Kakariko and meet Impa | `Find_Impa_Finish` |
| 3 | Free Vah Ruta | Water Divine Beast | `Clear_RemainsWater` |
| 4 | Free Vah Rudania | Fire Divine Beast | `Clear_RemainsFire` |
| 5 | Free Vah Medoh | Wind Divine Beast | `Clear_RemainsWind` |
| 6 | Free Vah Naboris | Lightning Divine Beast | `Clear_RemainsElectric` |
| 7 | Four Champions | All 4 Divine Beasts | the 4 flags above |
| 8 | Legendary Blade | Get the Master Sword | `IsGet_Weapon_Sword_070` |
| 9 | Calamity Ended | Defeat Ganon | `GanonQuest_Finished` |
| **Shrines and towers** | | | |
| 10 | First Shrine | 1 shrine | `Clear_Dungeon000`–`119` (count) |
| 11 | Trial Complete | 4 shrines | same |
| 12 | Wanderer | 30 shrines | same |
| 13 | Halfway There | 60 shrines | same |
| 14 | All Shrines | 120 shrines | same |
| 15 | First Climb | 1 tower | `MapTower_01`–`15` (count) |
| 16 | Full Map | 15 towers | same |
| **Memories** | | | |
| 17 | First Memory | 1 memory | `IsPlayed_Demo126_0`–`138_0` (count) |
| 18 | Remembering | 6 memories | same |
| 19 | All Memories | 13 memories | same |
| **Korok** | | | |
| 20 | Yahaha! | 1 Korok | `HiddenKorok_Number` |
| 21 | Korok Friend | 30 Koroks | same |
| 22 | Korok Hunter | 100 Koroks | same |
| 23 | Bag Full | 441 Koroks | same |
| 24 | 900 Seeds | 900 Koroks | same |
| **Great Fairy** | | | |
| 25 | First Fairy | Open 1 Great Fairy fountain | `GreatFairy1_Talk`–`GreatFairy4_Talk` (count) |
| 26 | Four Fairies | Open 4 Great Fairy fountains | same |
| **Hearts, stamina, items** | | | |
| 27 | Ten Hearts | 10 hearts | `MaxHartValue` (4 = 1 heart) |
| 28 | Twenty Hearts | 20 hearts | same |
| 29 | Deep Breath | Full stamina (3 wheels) | `StaminaMax` |
| 30 | Hylian Shield | Get the Hylian Shield | `IsGet_Weapon_Shield_030` |
| 31 | Rupee Rich | 10,000 rupees | `CurrentRupee` |
| **DLC** | | | |
| 32 | Champions' Ballad | Finish the Champions' Ballad | `BalladOfHeroes_Finish` |
| 33 | Perfect Sword | Master Sword at full power | `Open_MasterSword_FullPower` |
| 34 | First Ride | Get the Master Cycle Zero | `IsGet_Obj_Motorcycle` |
| **Final** | | | |
| 35 | Hero of Hyrule | All trophies above (except DLC) | — |

Decisions (2026-12-23):
- The hearts and rupee trophies stay, even though a save editor can unlock them.
- First start: things already achieved are recorded silently (no popup); only new ones pop up.
