# Maintainer tools

The five `catalog_*.txt` files the plugin reads at runtime are **generated** from the CSVs here. Nothing in this folder ships to servers — it exists so the progression can be regenerated and re-balanced rather than hand-edited.

## Layout

```
csv/              the source of truth for the progression data
  progression_database_fixed.csv   652 weapon unlocks, 12 tracks
  wearable_progression.csv         88 cosmetic challenges
  default_loadouts.csv             level-1 loadout per class
  weapon_reference_fixed.csv       weapon ids, slots, groups, families, years
  wearable_reference.csv           cosmetic ids, models, skin indices

build/            generators (run with python3)
  build_catalog.py        -> catalog_progression.txt, catalog_defaults.txt
  build_weapon_attrs.py   -> catalog_weapon_attrs.txt
  build_cosmetic_map.py   -> catalog_cosmetic_map.txt
  build_reference_xlsx.py -> the reference workbook in docs/
  build_reorder_v3.py     re-derives the unlock ORDER (see below)

game_reference/   extracted from the game, for reference only
  vietnam_loadout.txt
  vietnam_loadout_special.txt
```

## Read this before regenerating

`catalog_wearables.txt` carries **two deliberate corrections** that were applied after generation. A naive regeneration from an older CSV will reintroduce both bugs:

1. **Challenge 27 — ANZAC Beret (SASR)** is *25 melee kills*. An earlier draft had it as *200 hipfire kills*. Hipfire is not detectable by the tracking layer (see the comment in `progression_tracking.inc`), so that challenge would be permanently unearnable.
2. **The "Short" jacket (`vietnam_jacket_1`) has no challenge.** Jackets could not be enforced, so only the default `vietnam_jacket_0` remains.

The CSV in `csv/wearable_progression.csv` already reflects both corrections. It has **88 challenges**, not 89. If you find a copy with 89 rows or containing the word `hipfire`, it is the stale draft — discard it.

## Unlock ordering

The unlock order in `progression_database_fixed.csv` is the output of an even-spread pass: the weapon *type* is pinned at each level so each class ladder rotates through categories, with year ordering within a type. Level 2 is always a primary.

This deliberately accepts **66 cross-class clashes** (the same weapon unlocking within 4 levels on two different classes), which rose from 37 when even-spread was prioritised. That was a conscious trade — players grind one class at a time, so few will notice — but it means re-running `build_reorder_v3.py` with different weights will change the whole table.

## Validating a regeneration

Before shipping regenerated catalogs, confirm:

- 652 unlock rows across 12 tracks, levels contiguous from 1 with no gaps
- every weapon id in `catalog_progression.txt` resolves to an entry in `catalog_weapon_attrs.txt`
- 88 challenge blocks, ids 1–88 contiguous, 4 marked `"default" "1"`
- every item referenced by `catalog_cosmetic_map.txt` has a challenge entry, except the default jacket

Anything not present in the catalogs is treated as always-available by the plugin, so a dropped row fails open rather than locking players out — which also means a dropped row is easy to miss.
