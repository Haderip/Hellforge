# Hellforge

**Hellforge** is an offline, single-player developer and testing overlay for **Project Diablo 2 (Season 14)**. It runs inside `Game.exe` as a 32-bit (x86) DLL loaded via D2GL and provides an in-game Dear ImGui interface styled after Diablo 2.

> [!WARNING]
> **OFFLINE SINGLE-PLAYER ONLY.** Never connect to Project Diablo 2 multiplayer servers with `Hellforge.dll` loaded. Even though gameplay hooks only run inside the local `D2Game.dll` server tick, loading an unauthorized DLL and hooking `opengl32.dll` / `D2Game.dll` carries a ban risk online.
>
> As a safety net, Hellforge automatically disables the **PD2 ONLINE** button on the title screen while loaded. Even so, you should **always install Hellforge into a separate copied PD2 folder** (or run `disable_hellforge.bat` before using your normal installation).

## Features

- **Corruption / Desecration**
  - **Corruption**: Browse all Season 14 corruption pools and outcomes with accurate roll ranges.
  - **Desecration**: Apply high-rarity Lucion amulet desecration mods (`kPropDesecrate = 425`, `kPropDesecrateNum = 426`) in a matching 2-column table with duplicate/base checks.
  - Armed-cursor mode with a 4-line tooltip (`ARMED`, `CORRUPTION`/`DESECRATION`, pool, stats).
  - **Vanilla / Cheat** mode toggle: Cheat mode reveals **Lock Corruption / Desecration**, **Unlock Values** (up to PD2 `ItemStatCost.txt` save-bit caps), and **Allow Base Mismatch**.
- **Roll Item**
  - Pick Category → Base Item → Rarity (`Low`, `Normal`, `Superior`, `Magic`, `Rare`, `Crafted`) and Craft Type.
  - Live D2-style item preview with in-game `.dc6` sprites and durability.
  - Drops identified items at your character's feet.
  - Cheat mode unlocks Ethereal (when eligible), Sockets, Affix Count (including Unlock Affix Count), Affix selection (with grouped **Chance to Cast** trigger/spell/%/level), and roll sliders.
- **Item Spawner**
  - Organized in Season 14 shared-stash layout for **Gems / Infusions**, **Runes**, **Misc**, **Maps**, and **Uber Materials**, plus categorized **Uniques** (with Rainbow Facet `Die` / `Level-Up` toggle) and **Sets**.
  - Uses real in-game item names from `patchstring.tbl`.
  - Supports **Single (1)** or **Full Stack** drops for stackable items.
  - Cheat mode allows editing and unlocking rolls on uniques and sets.
- **Character**
  - **Stats/Skills**: Vanilla **Respec Character** button (exact level + quest + per-level point calculation). Cheat mode unlocks live-synced, auto-applying editors for attributes (`Click +/-: 1`, `Ctrl: 5`, `Shift: 20`, `Ctrl+Shift: 100`), Level, overflow-clamped Experience (`current / level_max / lvl99_max`), unused stat/skill points, a 3-tab mini skill tree in in-game order (auto-adding missing skills via `D2Common#10008`), **Per Level Settings** (75 numeric mods + `Stats`/`Skills`, persisted in `config/per_level_settings.json`, with a **Default** button), and a read-only **Per Level Bonuses Applied** panel (`Current` / `Next Lvl` / `Respec` vs vanilla + live whole-number totals).
  - **Bonus Stats** *(Cheat)*: Flat stats independent of level-ups (all 75 numeric mods + **Cannot Be Frozen** & **Prevent Monster Heal** checkboxes) with `7+` digit input boxes, `+1` / `+5` / `+10` / `+100`, per-row **Clear**, and **Clear All**, persisted in `config/per_level_settings.json`.
  - **Quests** *(Cheat)*: Normal / Nightmare / Hell checklist in a compact 5-column layout, **Complete All (Diff)** / **Complete All (All Diffs)** with difficulty progression unlock, **Quest Rewards** buttons (`N/NM/H` badges, 3-use cap with **Unlock** toggle, partial **Grant All (1 Diff)**), and a 23-item **Quest Item Spawner**.
  - **Waypoints** *(Cheat)*: 5-column selector for all 39 waypoints across Normal, Nightmare, and Hell with **Select All / Clear All** and per-Act **All** buttons.
- **Portals**
  - **Teleport Home**: Instant town teleports for **Act 1–5 Town** (`D2Game+0x09E170`).
  - **Uber Bosses** *(Act 5)*: Opens native PD2 Uber portals directly at Harrogath's blood fountain via in-memory calls to `ProjectDiablo.dll` (`Uber Tristram`, `Uber Ancients`, and `T0–T2` **Diablo Clone**, **Rathma**, and **Lucion**), with automatic multi-tick positioning from anywhere in Act 5, plus a direct teleport to **Temple of the Triune (Vault)**.
  - **Act Bosses**, **Areas**, and **Spawn Boss (Near Player)**: Quick teleports to act bosses and key areas (**Cow Level**, **Tristram**, **Abaddon**, **Pit of Acheron**, **Infernal Pit**), or spawn act bosses (`Andariel`, `Duriel`, `Mephisto`, `Diablo`, `Baal`) nearby without resetting the level.
- **Title-Screen Safety**
  - Automatically disables the **PD2 ONLINE** button (`D2Win#10098`) and blocks its click handler (`D2Launch+0x19980`) while `Hellforge.dll` is loaded.

## Installation (Offline PD2 Copy)

1. Make a **separate copy** of your Project Diablo 2 folder strictly for offline single-player testing.
2. Download the latest `Hellforge-vX.Y.Z.zip` from the **Releases** page (you can verify the `.sha256` checksums attached to the release).
3. Extract the contents directly into your offline PD2 folder (next to `Game.exe` and `d2gl.json`):
   - `Hellforge.dll`
   - `config/`
   - `assets/`
   - `enable_hellforge.bat`
   - `disable_hellforge.bat`
4. Double-click **`enable_hellforge.bat`** to safely add `Hellforge.dll` to `"load_dlls_late"` in `d2gl.json` (a `d2gl.json.bak` backup is created on first run).
   - *Manual alternative*: open `d2gl.json` and append `Hellforge.dll` to `"load_dlls_late"`, comma-separated (for example: `"load_dlls_late": "SGD2FreeRes.dll,Hellforge.dll"`).
5. Create a shortcut to `Game.exe` with the `-3dfx` launch parameter:
   - Right-click **`Game.exe`** in your offline PD2 folder and select **Create shortcut**.
   - Right-click the new shortcut and open **Properties** → **Shortcut** tab.
   - In the **Target** field, add ` -3dfx` after the closing quote (for example: `"...\ProjectD2\Game.exe" -3dfx`).
   - Click **OK**.
6. Launch the game from that shortcut (do **not** use the online PD2 Launcher), enter a **Single Player** game, and press **`INSERT`** to toggle Hellforge.

### Disabling / Uninstalling

- Double-click **`disable_hellforge.bat`** to remove `Hellforge.dll` from `d2gl.json` without losing your graphics settings.
- Optionally delete `Hellforge.dll`, `Hellforge.log`, `config/`, `assets/`, `enable_hellforge.bat`, and `disable_hellforge.bat`.

## Troubleshooting

- Check `Hellforge.log` next to `Game.exe` — it logs loaded modules, config counts, and hook status.
- Make sure you are launching with D2GL enabled (`-3dfx`) so `d2gl.json` loads `Hellforge.dll`.
- If `D2Launch.dll` or `D2Game.dll` versions don't match Season 14, hooks are safely skipped and logged.

## Building from Source

If you prefer to compile `Hellforge.dll` yourself instead of using a prebuilt release binary:

### Requirements
- Windows 10/11
- [Visual Studio 2022](https://visualstudio.microsoft.com/) with **Desktop development with C++** (MSVC x86 build tools, CMake, and Ninja)

### Steps
1. Clone this repository.
2. Run **`build.bat`** from the repo root.
3. The script configures and compiles a 32-bit (Win32/x86) Release build using MSVC + Ninja and outputs:
   - `build\bin\Release\Hellforge.dll`
   - `build\bin\Release\config\`
   - `build\bin\Release\assets\`
4. Copy those files (plus `scripts\enable_hellforge.bat` and `scripts\disable_hellforge.bat`) into your offline PD2 folder.

## Third-Party Credits

- [Dear ImGui](https://github.com/ocornut/imgui) — MIT License
- [MinHook](https://github.com/TsudaKageyu/minhook) — BSD-2-Clause License
- [nlohmann/json](https://github.com/nlohmann/json) — MIT License
- [stb_image](https://github.com/nothings/stb) — Public Domain / MIT License
