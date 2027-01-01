# Changelog

All notable changes to **Hellforge** are documented in this file.

## [1.2.0] - 2026-12-27

### Added
- **Portals Tab**: New top-level tab for single-player navigation and boss testing:
  - **Teleport Home**: Instant town teleports for **Act 1–5 Town**.
  - **Uber Bosses** *(Act 5)*: Opens native PD2 Uber portals directly at Harrogath's blood fountain via in-memory `ProjectDiablo.dll` calls (no game DLLs modified on disk), automatically moving your character there from anywhere in Act 5. Supports **Uber Tristram**, **Uber Ancients**, and `T0 / T1 / T2` **Diablo Clone**, **Rathma**, and **Lucion**, plus a direct teleport to **Temple of the Triune (Vault)**.
  - **Act Bosses**: Direct teleports to **Andariel**, **Duriel**, **Mephisto**, **Diablo**, and **Baal (Worldstone Chamber)**.
  - **Spawn Boss (Near Player)**: Spawns **Andariel**, **Duriel**, **Mephisto**, **Diablo**, or **Baal** nearby without resetting the level.
  - **Areas**: Direct teleports to **Cow Level**, **Tristram**, **Abaddon**, **Pit of Acheron**, and **Infernal Pit**.
- **Desecration Support** (under **Corruption/Desecration**): Dedicated **Desecration** sub-tab supporting PD2's 8 high-rarity Lucion amulet outcomes in a 2-column **Outcome / Rolls** table, with amulet/already-desecrated validation and Cheat-mode overrides (**Lock Desecration**, **Unlock Values**, **Allow Base Mismatch**).
- **Per-Level Settings & Bonuses Applied** (under **Character → Stats/Skills**): Customizable decimal rates for `Stats`, `Skills`, and 75 combat/utility mods (applied live once whole numbers are reached), a **Default** reset button, a read-only **Current / Next Lvl / Respec** vs-vanilla summary, and persistence in `config/per_level_settings.json`.
- **Bonus Stats Sub-Tab** (under **Character**): Flat stat editor independent of level-ups covering all 75 numeric mods plus **Cannot Be Frozen** and **Prevent Monster Heal** checkboxes, quick-add buttons (`+1` / `+5` / `+10` / `+100`), per-row **Clear**, and **Clear All** (persisted in `config/per_level_settings.json`).
- **Quest Item Spawner** (under **Character → Quests**): 4-column spawner with 23 PD2 Season 14 quest items (Pandemonium & Token excluded).

### Changed
- Renamed **Corruption Selector** to **Corruption/Desecration**, and updated the armed cursor tooltip to display mode (`CORRUPTION` / `DESECRATION`), pool, and stats (purple styling for Desecration).
- **Attributes** and **Skills** edits now apply automatically on change (no manual Apply button), with modifier-key steppers (`Click: 1`, `Ctrl: 5`, `Shift: 20`, `Ctrl+Shift: 100`) on **Character Attributes**.
- Default overlay window size is now the left half of the screen (`50%` width × `100%` height at `(0, 0)`).
- Reordered Act 4 quests (`Izual`, `Hell's Forge`, `Diablo (A4)`) and cleaned Act 5 quest labels (`Shenk`, `Anya`).

### Fixed
- **Respec Character** now calculates exact stat and skill points from character level, completed reward quests across all difficulties, and **Per Level Settings**.
- **Grant All (1 Diff)** quest reward button now respects the 3-use cap when locked, granting only rewards still below 3 redeems.

## [1.1.0] - 2026-12-26

### Added
- **Character Tab** with **Stats/Skills**, **Quests**, and **Waypoints** subsections:
  - **Stats/Skills**: Vanilla **Respec Character** (verified `D2Game.dll` Token of Absolution sequence), Cheat-mode live-synced attribute editing with overflow-clamped `U64` Experience (`current / level_max / lvl99_max`), and 3-tab mini skill tree in in-game order with automatic skill node creation (`D2Common#10008`).
  - **Quests**: Compact 5-column checklist across Normal / Nightmare / Hell, **Complete All (Diff)** / **Complete All (All Diffs)** with progression unlock (`pClient+0x0A`), and 3-use **Quest Rewards** buttons with `N/NM/H` badges and an **Unlock** toggle.
  - **Waypoints**: 5-column selector for all 39 waypoints across all 3 difficulties.
- **Data Pipeline**: Added `tools/generate_character_data.py`, `config/character_data.json`, and `src/config/CharacterConfig.{h,cpp}`.

### Fixed
- **Skill Tree Assignment**: Resolved `D2Common#10008` so adding points to previously unlearned skills works cleanly.
- **Anya +10 All Res**: Switched to `addAndSync` so updated resistances sync immediately to the client.

## [1.0.0] - 2026-12-25

### Added
- Initial release of **Hellforge** (Win32/x86, offline single-player PD2 Season 14 overlay).
- **Corruption Selector** with armed-cursor application and Vanilla/Cheat modes.
- **Roll Item** creator with live `.dc6` sprite preview and Cheat affix/roll controls.
- **Item Spawner** organized in Season 14 shared-stash layout for gems, runes, misc, maps, uber materials, uniques, and sets.
- **Title-Screen Safety**: Disables the **PD2 ONLINE** button and blocks its click handler while loaded.
