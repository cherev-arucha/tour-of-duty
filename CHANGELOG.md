# Changelog

All notable changes to Tour of Duty are recorded here. This project uses [semantic versioning](https://semver.org/).

> Versions before 1.0.0 were development builds that were never published. The entries below are reconstructed from the development history and are summaries rather than complete records.

## [1.1.0] — 2026-07-21

### Added
- **Gun Game exemption.** Weapon enforcement is skipped in Gun Game and Gun Game Deathmatch, which hand out their own weapons. Controlled by the new `sm_prog_enforce_skip_modes` cvar (default `7,10`); add any other `game_mode` number to exempt it, no recompile needed.
- Cosmetic enforcement and XP/challenge tracking both stay active in those modes — only weapon stripping is suspended.

### Changed
- Unlock order regenerated with an even-spread pass: the weapon type is pinned per level so each class ladder rotates through categories, with year ordering within a type, and level 2 is always a primary. The three ladders that previously looked near-identical now diverge meaningfully.
- Documentation updates to Prestige: availability is not tied to in-game rank, so Prestige is possible before max rank.

### Note for upgraders
Because this release adds a cvar, delete `cfg/sourcemod/plugin_progression.cfg` on deploy so it regenerates with the new setting. Otherwise the cvar exists at its default but isn't written into the cfg.

## [1.0.2]

### Added
- `AutoExecConfig`, generating `cfg/sourcemod/plugin_progression.cfg` so cvar settings survive server restarts. Previously every full restart reverted `sm_prog_enforce` to its compiled default, silently dropping enforcement back to dry-run.
- Packaged distribution: drop-in `addons` tree, README, and the reference workbook.

### Fixed
- Cosmetic block messages were spamming during the round-start sequence, when the game re-applies the loadout several times. The block still fires every time; the message is now throttled to once per spawn.
- Weapon lock message colour corrected.

## [1.0.0]

Initial feature-complete release.

- **Progression:** 652 weapon unlocks across 12 class tracks (6 classes × 2 teams), each tracked independently and persisted per SteamID64.
- **XP:** derived from in-game match score, so kills, assists, headshots, spots, heals, resupplies and objective play all feed the class currently being played. Configurable curve via `sm_prog_xp_base` and `sm_prog_xp_growth`.
- **Weapon enforcement:** locked weapons are removed at spawn. Checks run once per spawn, so mid-life pickups are allowed by design.
- **Challenges:** 88 cosmetics — 65 hats, 14 camo, 6 facepaints, 2 glasses, 1 jacket — gated on Kills, Headshots, Assists or Double Kills, scoped by side, weapon type, weapon family, slot, or special action.
- **Cosmetic enforcement:** unearned selections are blocked at the command layer where the game exposes one, and reverted at spawn where it doesn't.
- **Prestige:** resets all 12 class tracks and the player's in-game overall rank, increments the prestige counter, and keeps all earned cosmetics. Infinite, and confirmed behind a Yes/No prompt.
- **Persistence:** SQLite via SourceMod's `storage-local`, with `vietnam_`-prefixed tables. Saves on level-up, challenge completion, prestige, disconnect, map end, and autosave.
- **UI:** `!rank` menu and `!sheet` full console dump.

### Known limitations
- Locked items are not greyed out in the loadout screen.
- Glasses enforcement is unverified.
- Requires the game's special loadout system and `-game vietnam -insecure`.

[1.1.0]: https://github.com/cherev-arucha/tour-of-duty/releases/tag/v1.1.0
