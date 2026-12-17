#!/usr/bin/env python3
"""
build_catalog.py  --  Tour of Duty (Military Conflict: Vietnam)
------------------------------------------------------------------
Converts the source-of-truth CSVs into SourceMod KeyValues (.txt) catalog
files that the SourcePawn plugin loads at startup. Re-run this whenever you
edit any CSV; the CSVs remain the thing you hand-edit, the .txt files are
generated artifacts.

Inputs  (same directory, or pass --src):
    progression_database_fixed.csv   weapons/equipment/melee/grenades, 12 class tracks
    wearable_progression.csv         challenge-gated cosmetics
    default_loadouts.csv             starting items per class track

Outputs (--out, default ./):
    catalog_progression.txt          "progression" { team { class { rank {...} } } }
    catalog_wearables.txt            "wearables"   { challengeID {...} }
    catalog_defaults.txt             "defaults"    { team { class {...} } }

KV formatting mirrors the hand-verified catalog_progression.txt exactly:
LF endings, tab indent, tab-aligned key/value columns, no trailing newline.
"""
import csv, os, argparse, io

TEAM_ORDER  = ["US", "VC"]
CLASS_ORDER = ["Assault", "Medic", "Engineer", "Radioman", "Gunner", "Sniper"]

def read_csv(path):
    with open(path, newline='', encoding='utf-8-sig') as f:
        return list(csv.DictReader(f))

# --- KeyValues writer -------------------------------------------------------
class KV:
    """Emits Valve KV1 with tab indent and a fixed key column (2 tab stops)."""
    def __init__(self):
        self.buf = io.StringIO()
    def _pad(self, key):
        # Quoted key; pad with tabs so the value starts at tab-stop 2 (8-col tabs).
        # "level"=7 chars -> 2 tabs; 9-char keys -> 1 tab. Matches source file.
        qk = f'"{key}"'
        return qk + ("\t\t" if len(qk) <= 8 else "\t")
    def kv(self, depth, key, value):
        self.buf.write("\t"*depth + self._pad(key) + f'"{value}"\n')
    def open(self, depth, name):
        self.buf.write("\t"*depth + f'"{name}"\n' + "\t"*depth + "{\n")
    def close(self, depth):
        self.buf.write("\t"*depth + "}\n")
    def getvalue(self):
        # strip the single trailing newline to match source file exactly
        return self.buf.getvalue().rstrip("\n")

# --- progression ------------------------------------------------------------
def build_progression(rows):
    # group by (team, class), order within track by Sort_Order
    tracks = {}
    for r in rows:
        tracks.setdefault((r["Team"], r["Class"]), []).append(r)
    for k in tracks:
        tracks[k].sort(key=lambda r: int(r["Sort_Order"]))

    kv = KV()
    kv.open(0, "progression")
    for team in TEAM_ORDER:
        kv.open(1, team)
        for cls in CLASS_ORDER:
            rows_tc = tracks.get((team, cls))
            if not rows_tc:
                continue
            kv.open(2, cls)
            for i, r in enumerate(rows_tc, start=1):
                kv.open(3, str(i))
                kv.kv(4, "level",   r["Unlock_Level"])
                kv.kv(4, "default", "1" if r["Default"].strip().upper() == "TRUE" else "0")
                kv.kv(4, "display", r["Display_Name"])
                kv.kv(4, "weapons", r["Weapon_ID"])
                kv.close(3)
            kv.close(2)
        kv.close(1)
    kv.close(0)
    return kv.getvalue()

# --- wearables (challenge-gated cosmetics) ---------------------------------
def build_wearables(rows):
    kv = KV()
    kv.open(0, "wearables")
    for r in rows:
        cid = r["ChallengeID"].strip()
        kv.open(1, cid)
        kv.kv(2, "item",     r["Item_ID"])
        kv.kv(2, "display",  r["Display_Name"])
        kv.kv(2, "category", r["Category"])
        kv.kv(2, "team",     r["Team"])
        is_default = r["Default"].strip().upper() == "TRUE"
        kv.kv(2, "default",  "1" if is_default else "0")
        if not is_default:
            kv.kv(2, "stat",        r["Stat_Type"])
            kv.kv(2, "scope_type",  r["Scope_Type"])
            kv.kv(2, "scope_value", r["Scope_Value"])
            kv.kv(2, "threshold",   r["Threshold"])
        kv.close(1)
    kv.close(0)
    return kv.getvalue()

# --- defaults (starting loadout per track) ---------------------------------
def build_defaults(rows):
    slot_cols = [("primary","Primary"),("secondary","Secondary"),
                 ("melee","Melee_Bayonet"),("grenade","Grenade"),
                 ("smoke","Smoke"),("equipment","Equipment"),("launcher","Launcher")]
    by = {(r["Team"], r["Class"]): r for r in rows}
    kv = KV()
    kv.open(0, "defaults")
    for team in TEAM_ORDER:
        kv.open(1, team)
        for cls in CLASS_ORDER:
            r = by.get((team, cls))
            if not r:
                continue
            kv.open(2, cls)
            for key, col in slot_cols:
                val = (r.get(col) or "").strip()
                if val:
                    kv.kv(3, key, val)
            kv.close(2)
        kv.close(1)
    kv.close(0)
    return kv.getvalue()

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--src", default=".")
    ap.add_argument("--out", default=".")
    a = ap.parse_args()
    os.makedirs(a.out, exist_ok=True)

    prog = build_progression(read_csv(os.path.join(a.src, "progression_database_fixed.csv")))
    wear = build_wearables(read_csv(os.path.join(a.src, "wearable_progression.csv")))
    defs = build_defaults(read_csv(os.path.join(a.src, "default_loadouts.csv")))

    for name, data in [("catalog_progression.txt", prog),
                       ("catalog_wearables.txt",   wear),
                       ("catalog_defaults.txt",    defs)]:
        with open(os.path.join(a.out, name), "w", encoding="utf-8", newline="\n") as f:
            f.write(data)
        print(f"wrote {name}  ({data.count(chr(10))+1} lines)")

if __name__ == "__main__":
    main()
