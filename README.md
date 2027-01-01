# Hellforge

**Hellforge** is an **in-game hero editor, build tester, and cheat trainer** for offline, single-player **Project Diablo 2 (Season 14)**.

If you have used **Zonfire Hero Editor** or **D2RuneWizard Hero Editor**, Hellforge offers the same style of character, item, quest, and waypoint editing—plus PD2 corruptions, desecrations, portals, and boss spawning—directly inside the game window via a Diablo 2–styled menu (`INSERT`). No need to close the game or juggle external save files.

> [!WARNING]
> **OFFLINE SINGLE-PLAYER ONLY.** Never connect to Project Diablo 2 multiplayer servers with `Hellforge.dll` loaded.
>
> As a safety net, Hellforge automatically disables the **PD2 ONLINE** button on the title screen while loaded. Even so, **always install Hellforge into a separate copied PD2 folder** (or run `disable_hellforge.bat` before using your normal installation).

> [!NOTE]
> **Project Status:** After asking in the Project Diablo 2 Discord whether advertising Hellforge is allowed, I was told it is not permitted. Because there is no way to share the tool with the community, I do not intend to make further changes. Hellforge may or may not be updated to work with future seasons.

## Features

All features are enabled by default as soon as you open the menu with **`INSERT`**. A **`Layout:`** bar at the top of every tab lets you instantly snap and size the menu to **Left**, **Right**, **Top Left**, **Bottom Left**, **Top Right**, or **Bottom Right**.

### Character & Hero Editor
- **Attributes & Level**: Edit Strength, Dexterity, Energy, Vitality, Level, Experience, and unused stat/skill points live with instant updates. Hold `Ctrl` (`±5`), `Shift` (`±20`), or `Ctrl+Shift` (`±100`) to step values faster.
- **Respec**: One-click **Respec Character** that resets your stats and skills with the exact points earned for your level, completed quest rewards, and custom per-level settings.
- **Skill Tree**: Browse all three class skill tabs in familiar in-game order and add or remove points on any skill.
- **Per-Level Settings**: Customize how many stat points, skill points, and bonus stats you gain per level (75 combat and utility mods supported), saved between sessions. Includes a quick **Default** reset and a summary showing your bonuses vs. a standard character.
- **Bonus Stats**: Apply flat bonus stats independent of your levels, quick-add buttons (`+1` / `+5` / `+10` / `+100`), and one-click clear options.
- **Quests & Rewards**: Check off individual quests across Normal, Nightmare, and Hell (applied immediately), use **Complete All** for one or all difficulties, grant quest rewards, or spawn any of 23 quest items.
- **Waypoints**: Unlock or clear all 39 waypoints across Normal, Nightmare, and Hell (applied immediately) with per-Act and Select/Clear All buttons, plus a **`TP`** button beside each waypoint to teleport straight there.

### Item Spawner
- Spawn **Gems & Infusions**, **Runes**, **Misc**, **Maps**, **Uber Materials**, **Uniques**, and **Sets** organized in Season 14's shared-stash layout.
- Drop a **Single** item or a **Full Stack** for stackable items.
- Customize and unlock roll values on uniques and sets before dropping them at your feet.

### Item Creator (Roll Item)
- Pick a **Category, Base Item, Rarity** (and craft type if applicable).
- Preview the item with real in-game artwork before dropping it identified on the ground.
- Full customization for **Ethereal** (when eligible), **Sockets**, **Affix Count** (with an option to unlock past normal limits), **Affix Selection** (including expanded **Chance to Cast** options), and exact roll sliders.

### Corruption & Desecration
- **Corruption**: Browse every Season 14 corruption pool and outcome, pick the exact result and roll values you want, and apply it directly to an item picked up on your cursor.
- **Desecration**: Apply Lucion amulet desecration mods in the same easy layout.
- Optional toggles to **Lock Corruption / Desecration**, **Unlock Values** past normal roll ranges, and **Allow Base Mismatch** for unrestricted testing.
- Cursor tooltip shows whether you are armed for Corruption or Desecration, the selected pool, and the chosen stats.

### Portals, Teleports & Boss Spawner
- **Teleport Home**: Large, easy-to-hit **Act 1–5 Town** buttons along the top bar for fast emergency escapes.
- **Uber Bosses**: Direct teleporter buttons for **Uber Tristram**, **Uber Ancients**, and `T0–T2` **Diablo Clone**, **Rathma**, and **Lucion**, plus **Lucion Desecration Altar (skip boss)**.
- **Act Bosses**: Jump directly to **Andariel**, **Duriel**, **Mephisto**, **Diablo** (with instant spawn without seals), and **Baal**.
- **Areas**: Quick teleports to **Cow Level**, **Tristram**, **Abaddon**, **Pit of Acheron**, and **Infernal Pit**.
- **Spawn Boss**: Spawn **Andariel**, **Duriel**, **Mephisto**, **Diablo**, or **Baal** nearby without resetting your map.

### Offline Safety Net
- Automatically disables the **PD2 ONLINE** button on the title screen while Hellforge is loaded to help prevent accidental multiplayer logins.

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
- If your PD2 game DLL versions don't match Season 14, hooks are safely skipped and logged rather than crashing the game.

## Technical Details

- **Target & Runtime**: 32-bit (Win32/x86) C++17 DLL loaded by D2GL (`load_dlls_late`), linked statically against the MSVC runtime (`/MT`) with no extra redistributable dependencies.
- **UI & Rendering**: Dear ImGui rendered inside a MinHook hook on `opengl32.dll!wglSwapBuffers` with a subclassed `WndProc` for input routing and `INSERT` visibility toggling. Uses custom theme assets (`assets/ui/*.png`) and in-game `.dc6` sprites loaded from MPQ/game data.
- **Safe Server-Tick Execution**: Gameplay actions (item creation/spawning, corruption/desecration via `kPropCorrupt = 270` / `kPropDesecrate = 425`, stat/skill/quest/waypoint updates, Uber portals via in-memory `ProjectDiablo.dll` calls, teleports via `D2Game.dll+0x09E170` / `0x0E19C0`, and boss spawning) are queued from the UI thread and executed on the local `D2Game.dll+0x02CA20` (`GAME_ProcessPackets`) 25 Hz server tick thread.
- **Verified Offsets & Config Pipeline**: Addresses and signatures live in `config/addresses.json` with prologue checks and `verified` flags (unverified entries are never resolved). Item, corruption, spawner, and character data are stored in JSON under `config/` and generated by Python scripts in `tools/`. User per-level and flat bonus settings persist in `config/per_level_settings.json`.
- **Town Detection**: Uses `D2Common#10826` / `pLevel + 0x1D0` to identify town levels (`1, 40, 75, 103, 109`) for the boss-spawn guard.
- **Title-Screen Safety**: Disables the **PD2 ONLINE** button via `D2Win#10098` and blocks its click handler at `D2Launch.dll+0x19980`.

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
