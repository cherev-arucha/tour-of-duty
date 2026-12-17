# Tour of Duty

**A ranking & unlock progression mod for [Military Conflict: Vietnam](https://store.steampowered.com/app/1012110/)**

Play the game, rank up your classes, and unlock that class's weapons as you climb. Earn cosmetic hats, camo, glasses and facepaint by completing challenges. When you've had enough, Prestige to reset and start a fresh tour of duty — your cosmetics stay with you forever.

It runs on the **server**. Everyone who joins shares the system, and each player's progress is saved on that server, across matches and restarts.

---

## Requirements

- A Military Conflict: Vietnam dedicated server running **[Metamod:Source](https://www.sourcemm.net/)** and **[SourceMod](https://www.sourcemod.net/)** (1.11 or newer; developed and tested against **1.13.0.7385**).
- The server should use the game's **special loadout system** (`vietnam_loadout_special`).
- Tested only with the launch options `-game vietnam -insecure`. `-insecure` disables VAC, which SourceMod needs on this game. Other setups may work but haven't been verified.

Metamod:Source and SourceMod are separate projects and are **not** bundled here — install them first, from their own sites.

## Install

1. Download the latest release and copy its `addons` folder into your MC:V game folder (the `vietnam` folder), letting it merge with the `addons` folder already there. That puts these in place:

   ```
   addons/sourcemod/plugins/progression.smx                 (the mod)
   addons/sourcemod/configs/vietnam_progression/*.txt       (its data)
   ```

2. Restart the server, or from the server console run:

   ```
   sm plugins load progression
   ```

3. Join and type `!rank` in chat.

All five `catalog_*.txt` files must be present or the plugin will refuse to load.

## Playing

| Command | What it does |
| --- | --- |
| `!rank` | Opens the progression menu — your status, each class's unlocks, the challenges, and Prestige |
| `!sheet` | Dumps your **entire** progression to your console: default loadouts, every unlock for every class, every challenge with your progress. Press `~` to read it |

To bind the menu to a key, in your console: `bind p "sm_rank"`

The [reference workbook](docs/) in `docs/` shows the same data in a nicer layout.

## How you earn XP

Class XP comes straight from your in-game match score. Everything that earns score — kills, assists, headshots, spotting, healing, resupplying and objective play — levels up the class you're currently playing.

Progress is tracked separately **for each class on each team**, so twelve independent tracks. Levelling your U.S. Medic doesn't level your V.C. Sniper.

Killing bots counts toward your progress just like real players. Bots themselves earn nothing and keep no progress.

### Track lengths

The twelve tracks aren't the same length, because each class has a different number of weapons. There is **no level cap** — the XP curve simply keeps going, and a track ends when it runs out of unlocks:

| | Assault | Medic | Engineer | Radioman | Gunner | Sniper |
| --- | --- | --- | --- | --- | --- | --- |
| **US** | 69 | 58 | 60 | 61 | 39 | 23 |
| **VC** | 59 | 53 | 56 | 58 | 38 | 22 |

652 weapon unlocks in total.

## Challenges

Cosmetics are earned through challenges. The stat types are **Kills**, **Headshots**, **Assists** and **Double Kills**, each scoped to a side, a weapon type, a weapon family, a slot, or a special action such as airstrike kills.

There are **88 cosmetics**: 4 free by default and 84 earned — 65 hats, 14 camo patterns, 6 facepaints, 2 glasses and 1 jacket. See the Challenges tab in the reference workbook for the full list.

Earned cosmetics are permanent. You keep them through Prestige.

## Prestige

Prestige is available any time from the menu, behind a Yes/No confirmation. Availability is **not** tied to your in-game rank, so you can Prestige before max rank. When you Prestige:

- all 12 class ranks reset to level 1 and weapons relock
- your in-game **overall** rank resets too
- your Prestige number goes up by one
- your cosmetics are kept

Prestige is infinite.

> **Important:** the overall-rank reset uses the game's own rank-reset command, so it clears your real Military Conflict: Vietnam rank. That is **account-wide, not just on this server, and it cannot be undone.** The confirmation step exists to prevent accidents.

## Things to know

- **Locked items are not greyed out** in the loadout screen. You can still select a locked weapon there, you just won't spawn with it — the mod removes locked weapons at spawn. Locked hats trigger the game's "illegal hat" message. Use `!sheet` or the workbook as the real "what do I actually have" reference.
- **Weapon checks happen once, at spawn.** Picking up a weapon mid-life is always allowed — lock the loadout, allow scavenging.
- **It's server-side.** Your progress lives on the server where you earned it. Join a different server and you start over there.
- **Gun Game and Gun Game Deathmatch** skip weapon locking automatically, since those modes hand out their own weapons. XP and challenges still accrue. Controlled by `sm_prog_enforce_skip_modes`.
- **Glasses enforcement is unconfirmed.** The game renders glasses in a way that couldn't be verified from a first-person view, so a locked pair may or may not be blocked. Weapons, hats, camo and facepaint all enforce normally.

## When the game adds new weapons or cosmetics

Anything not listed in the catalog files is treated as always-available. A new weapon won't be locked, and a new cosmetic won't be blocked or have a challenge attached — new content stays fully usable and sits outside the progression until someone adds it.

To fold new content in, edit the catalog files in `configs/vietnam_progression/` (plain text, keep the format intact) and run `sm plugins reload progression`. Or regenerate them from the CSVs — see [tools/](tools/).

## Configuration

SourceMod generates `cfg/sourcemod/plugin_progression.cfg` on first run. A copy of the defaults is in [`cfg/sourcemod/plugin_progression.cfg.example`](cfg/sourcemod/plugin_progression.cfg.example).

| ConVar | Default | Meaning |
| --- | --- | --- |
| `sm_prog_enforce` | `2` | Weapon lock: 0 off, 1 dry-run (log only), 2 enforce |
| `sm_prog_enforce_cosmetic` | `2` | Cosmetic lock, same 0/1/2 scale |
| `sm_prog_enforce_skip_modes` | `7,10` | `game_mode` values where weapon lock is skipped (7 = Gun Game, 10 = Gun Game Deathmatch) |
| `sm_prog_xp_base` | `3000` | XP to go from level 1 to 2 |
| `sm_prog_xp_growth` | `1.0249` | Per-level growth (≈3.25× the cost at level 49→50 versus 1→2) |
| `sm_prog_xp_scoremul` | `1.0` | Class XP per 1 point of in-game score |
| `sm_prog_track` | `1` | XP/challenge tracking on or off |
| `sm_prog_multikill_window` | `1.5` | Seconds between kills to count as a Double Kill |
| `sm_prog_notify` | `2` | Level-up popup: 0 chat, 1 center screen, 2 top HUD |
| `sm_prog_notify_sound` | `ui/vietnam_panorama/mcv_mp_rankup_tonal.wav` | Rank-up / challenge sound (empty string turns it off) |
| `sm_prog_score_poll` | `2.0` | Seconds between score polls (reload to change) |
| `sm_prog_track_debug` | `0` | Verbose server logging — leave at 0 |

### Tuning the XP curve

Edit `sm_prog_xp_base` and `sm_prog_xp_growth`, then reload the plugin or change map. Existing players' levels recompute from their stored XP automatically, and they only ever level **up**, so nobody loses progress.

If you change a default in the source and recompile, delete `plugin_progression.cfg` so it regenerates — otherwise the old cfg keeps overriding your new default.

## Commands

| Command | Access | What it does |
| --- | --- | --- |
| `!rank` / `sm_rank` / `sm_progression` | everyone | Open the menu |
| `!sheet` / `sm_sheet` / `sm_prog_sheet` | everyone | Full sheet to console |
| `sm_prog_prestige` | everyone (self) | Prestige yourself. From the **server console** only, `sm_prog_prestige <player>` targets someone else |
| `sm_prog_me [player]` | ROOT | Quick status to console |
| `sm_prog_wipe [player]` | ROOT | Reset a player's progress |
| `sm_prog_setclasslevel <team> <class> <level> [player]` | ROOT | Set a class level |
| `sm_prog_setchallenge <id> <progress> [player]` | ROOT | Set challenge progress |

In-game players can only ever affect their own progression — the optional player argument resolves to yourself unless the command comes from the server console.

## Player data

Progress is stored by SourceMod in `addons/sourcemod/data/sqlite/storage-local.sq3`, created automatically and keyed by SteamID64. Three tables persist: the player row (prestige counter), per-class XP and levels, and per-challenge progress. It saves on level-up, challenge completion, prestige, disconnect, map end, and a repeating autosave.

- **Reset one player:** `sm_prog_wipe <player>`
- **Reset everyone:** stop the server and delete `storage-local.sq3` — it's recreated empty
- **Back it up:** copy that file with the server stopped. It contains players' SteamID64s, so treat it as personal data and never commit it

`storage-local` is SourceMod's shared database; this mod's tables are `vietnam_`-prefixed to stay out of other plugins' way.

## Troubleshooting

**"The progression menu is available to in-game players"** — you ran `sm_rank` from the server console. Use `!rank` in chat, or bind a key.

**No rank-up sound** — check `sm_prog_notify_sound` points at a real sound (test with `play ui/vietnam_panorama/mcv_mp_rankup_tonal.wav` in console) and that game sound isn't muted.

**The level-up popup doesn't appear** — try `sm_prog_notify 1` (center screen) or `0` (chat); display styles vary by client.

**A curve change didn't take** — reload the plugin or change map.

**Locked weapons still appear in the loadout menu** — expected. They're removed when you spawn, not hidden from the menu.

**A cvar reset itself** — on a full server restart every cvar reverts to its compiled default unless `plugin_progression.cfg` sets it. That file is generated on first run.

## Building from source

Compile `addons/sourcemod/scripting/progression.sp` with the SourceMod compiler (`spcomp`); the `.inc` files resolve automatically from the same folder. Copy the resulting `progression.smx` into `addons/sourcemod/plugins/`.

Releases are built automatically by [GitHub Actions](.github/workflows/release.yml) on tag push, so the published binary always matches the tagged source.

## Regenerating the catalogs

The five `catalog_*.txt` files are generated from the CSVs in `tools/csv/` by the scripts in `tools/build/`. See [tools/README.md](tools/README.md) before editing them by hand — some catalog entries carry deliberate corrections that a naive regeneration would overwrite.

## License

GPLv3 — see [LICENSE](LICENSE). SourceMod is itself GPLv3 and requires derivative works to be GPLv3.

---

Enjoy the grind. See you in 'Nam.

— cherev_arucha
