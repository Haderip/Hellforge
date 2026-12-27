# Changelog

All notable changes to **Hellforge** are documented in this file.

## [1.2.1] - 2026-12-27

### Added
- **Diablo Pentagram Teleport & Spawn**: Using the **Diablo** Act Boss button now travels to the Chaos Sanctuary pentagram and spawns Diablo directly on it.
- **Waypoint Direct Teleport (`TP`)**: Added a compact **`TP`** button beside each of the 39 waypoints to teleport straight to that level.
- **Window Layout Snap Bar**: Added a global **`Layout:`** bar (`Left`, `Right`, `Top Left`, `Bottom Left`, `Top Right`, `Bottom Right`) visible on all tabs to quickly size and snap the menu.

### Changed
- **Always-On Features**: Removed the **Vanilla / Cheat** mode toggle so all Hellforge features are enabled by default.
- **Instant-Apply Quests & Waypoints**: Toggling quest/waypoint checkboxes or clicking **All** / **None** / **Select All** / **Clear All** now applies immediately (removed manual **Apply Quests** and **Apply Waypoints** buttons).
- **Uber Portals from Any Act**: Removed the requirement to already be in Act 5 before opening **Uber Bosses** portals or using **Lucion Desecration Altar (skip boss)**; Hellforge now automatically moves you to Harrogath first.
- **Portals Tab Polish**:
  - Enlarged the **Teleport Home** (`Act 1–5 Town`) buttons into a full-width row for fast emergency escapes.
  - Cleaned up **Act Bosses** and **Areas** button labels by removing parenthetical area suffixes.
  - Removed the **Direct Teleport** heading/separator and renamed **Temple of the Triune (Vault)** to **Lucion Desecration Altar (skip boss)**.
  - Removed verbose helper notes under **Direct Teleport** and **Spawn Boss (Near Player)**.
- **Andariel Teleport**: Added a 2-hop North nudge after entering Catacombs 4 so you land closer to Andariel.

### Fixed
- **Vitality & Energy Secondary Stats**: Editing **Vitality** or **Energy** in the Character tab now applies class-specific **Life**, **Stamina**, and **Mana** changes immediately.
- **Area Teleport Color Palettes**: Teleporting to **Areas** (`Cow Level`, `Tristram`, `Abaddon`, `Pit of Acheron`, `Infernal Pit`) now routes through the matching Act town first so the proper Act color palette loads.
- **Spawn Boss in Town Guard**: Fixed town level detection (`pLevel + 0x1D0`) so **Spawn Boss (Near Player)** buttons properly grey out in town with a `"Leave town to spawn bosses"` note and are blocked server-side.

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
