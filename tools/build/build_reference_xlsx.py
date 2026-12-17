#!/usr/bin/env python3
import re
from openpyxl import Workbook
from openpyxl.styles import Font, PatternFill, Alignment, Border, Side
from openpyxl.utils import get_column_letter

def tokenize(text):
    return re.findall(r'"((?:[^"\\]|\\.)*)"|(\{)|(\})', text)
def parse_kv(text):
    toks = tokenize(text); pos = 0
    def block():
        nonlocal pos; d = {}
        while pos < len(toks):
            s, ob, cb = toks[pos]
            if cb == '}': pos += 1; return d
            key = s; pos += 1
            s2, ob2, cb2 = toks[pos]
            if ob2 == '{': pos += 1; d[key] = block()
            else: d[key] = s2; pos += 1
        return d
    result = {}
    while pos < len(toks):
        s, ob, cb = toks[pos]; key = s; pos += 1
        s2, ob2, cb2 = toks[pos]
        if ob2 == '{': pos += 1; result[key] = block()
        else: result[key] = s2; pos += 1
    return result
def load(p):
    with open(p, encoding='utf-8') as f: return parse_kv(f.read())

prog = load('catalog_progression.txt')['progression']
wear = load('catalog_wearables.txt')['wearables']
attr = load('catalog_weapon_attrs.txt')['weapon_attrs']

BASE, GROWTH = 3000, 1.0249
def xp_to_reach(level):
    return 0 if level <= 1 else round(BASE*(GROWTH**(level-1)-1)/(GROWTH-1))
def attrs_of(weapons):
    if not weapons: return ("", "")
    first = weapons.split(';')[0].strip()
    key = first[7:] if first.startswith("weapon_") else first
    parts = attr.get(key, "").split('|')
    return (parts[0] if len(parts) >= 1 else "", parts[1] if len(parts) >= 2 else "")

TEAMS = [("US", "U.S. ARMY"), ("VC", "VIỆT CỘNG")]
CLASSES = ["Assault", "Medic", "Engineer", "Radioman", "Gunner", "Sniper"]
SLOT_COLS = ["Primary", "Secondary", "Melee", "Grenade", "Smoke", "Launcher", "Equipment"]

A = "Arial"
TITLE = Font(name=A, bold=True, size=16, color="1F3864")
SUB   = Font(name=A, italic=True, size=10, color="555555")
HDRF  = Font(name=A, bold=True, color="FFFFFF", size=10)
HDRFILL = PatternFill("solid", fgColor="1F3864")
BODY  = Font(name=A, size=10)
BOLD  = Font(name=A, bold=True, size=10)
US_BAND = PatternFill("solid", fgColor="2E5496"); VC_BAND = PatternFill("solid", fgColor="9C2B2B")
US_FILL = PatternFill("solid", fgColor="DCE6F5"); VC_FILL = PatternFill("solid", fgColor="F6DEDE")
BOTH_FILL = PatternFill("solid", fgColor="EFE8D8")
DEF_FILL = PatternFill("solid", fgColor="E9E9E9")
CLASSBANDF = Font(name=A, bold=True, size=11, color="FFFFFF")
BANDFONT = Font(name=A, bold=True, size=13, color="FFFFFF")
thin = Side(style="thin", color="D0D0D0")
BORDER = Border(left=thin, right=thin, top=thin, bottom=thin)
C = Alignment(horizontal="center", vertical="center")
L = Alignment(horizontal="left", vertical="center")
def teamfill(t): return US_FILL if t == "US" else VC_FILL if t == "VC" else BOTH_FILL
def teamband(t): return US_BAND if t == "US" else VC_BAND
def hdr_row(ws, row, headers):
    for i, h in enumerate(headers):
        c = ws.cell(row=row, column=1+i, value=h)
        c.fill = HDRFILL; c.font = HDRF; c.alignment = C; c.border = BORDER

wb = Workbook()

# --- Read Me ---
ws = wb.active; ws.title = "Read Me"; ws.sheet_view.showGridLines = False
ws["A1"] = "TOUR OF DUTY — Progression Reference"; ws["A1"].font = TITLE
ws["A2"] = "Companion reference for Tour of Duty, a progression mod for Military Conflict: Vietnam."; ws["A2"].font = SUB
lines = [
    "", ("Tabs in this workbook", True),
    "• Default Loadouts — the weapons every class starts with at level 1, split by slot.",
    "• US Progression / VC Progression — every weapon unlock for each side's six classes,",
    "   the level it unlocks at, and the XP needed to reach that level.",
    "• Challenges — every cosmetic (hat / camo / glasses / facepaint) you can earn and its requirement.",
    "", ("Color key", True),
    "• Blue = U.S. Army.   Red = Việt Cộng.   Tan = available to both sides.",
    "• Grey rows in the progression tabs = your level-1 default loadout (not an unlock).",
    "", ("About the XP numbers", True),
    "• 'XP to reach' assumes the default curve: base 3,000 XP for level 1→2, growing ~2.49%/level",
    "   (level 49→50 costs about 3.25× the first level). Server owners can retune this — see the README.",
    "• XP is your in-game match score, so kills, assists, headshots, spots, heals, resupplies and",
    "   objective play all feed your current class's rank.",
    "", ("Good to know", True),
    "• Progress is per class per team (12 tracks) and is saved on the server across matches and restarts.",
    "• Earned cosmetics are kept forever, even through Prestige.",
    "• This is a snapshot of the catalog; the live mod is the source of truth if they ever differ.",
]
r = 4
for it in lines:
    if isinstance(it, tuple):
        ws.cell(row=r, column=1, value=it[0]).font = Font(name=A, bold=True, size=12, color="1F3864")
    else:
        ws.cell(row=r, column=1, value=it).font = BODY
    r += 1
ws.column_dimensions["A"].width = 108

# --- Default Loadouts ---
ws = wb.create_sheet("Default Loadouts"); ws.sheet_view.showGridLines = False
ws["A1"] = "Default Loadouts (Level 1)"; ws["A1"].font = TITLE
ncol = 1 + len(SLOT_COLS)
r = 3; other_report = []
for tk, tlabel in TEAMS:
    ws.merge_cells(start_row=r, start_column=1, end_row=r, end_column=ncol)
    b = ws.cell(row=r, column=1, value=tlabel); b.fill = teamband(tk); b.font = BANDFONT; b.alignment = L
    r += 1
    hdr_row(ws, r, ["Class"] + SLOT_COLS); r += 1
    for cls in CLASSES:
        buckets = {col: [] for col in SLOT_COLS}
        for idx in sorted(prog.get(tk, {}).get(cls, {}), key=lambda x: int(x)):
            e = prog[tk][cls][idx]
            if e.get("default") != "1": continue
            slot, _ = attrs_of(e.get("weapons", ""))
            col = slot if slot in SLOT_COLS else "Equipment"
            if slot not in SLOT_COLS and slot: other_report.append(f"{tk} {cls}: {e.get('display')} [{slot}]")
            buckets[col].append(e.get("display", "?"))
        ws.cell(row=r, column=1, value=cls).font = BOLD
        ws.cell(row=r, column=1).alignment = L
        for i, col in enumerate(SLOT_COLS, start=2):
            cell = ws.cell(row=r, column=i, value=", ".join(buckets[col])); cell.font = BODY; cell.alignment = L
        for cc in range(1, ncol+1):
            cell = ws.cell(row=r, column=cc); cell.fill = teamfill(tk); cell.border = BORDER
        r += 1
    r += 1
for i, w in enumerate([12, 22, 20, 16, 20, 14, 18, 22][:ncol]):
    ws.column_dimensions[get_column_letter(i+1)].width = w

# --- Progression tabs ---
def build_prog_tab(tk, tlabel):
    ws = wb.create_sheet(f"{tk} Progression"); ws.sheet_view.showGridLines = False
    ws.cell(row=1, column=1, value=f"{tlabel} — Class Progression").font = TITLE
    cols = ["Level", "Unlock", "Weapon Type", "XP to reach level", "Default?"]
    r = 3
    for cls in CLASSES:
        ws.merge_cells(start_row=r, start_column=1, end_row=r, end_column=len(cols))
        b = ws.cell(row=r, column=1, value=cls); b.fill = teamband(tk); b.font = CLASSBANDF; b.alignment = L
        r += 1
        hdr_row(ws, r, cols); r += 1
        entries = prog.get(tk, {}).get(cls, {})
        rows = []
        for idx in sorted(entries, key=lambda x: int(x)):
            e = entries[idx]; _, grp = attrs_of(e.get("weapons", ""))
            rows.append((int(e.get("level","1")), e.get("display","?"), grp, e.get("default")=="1"))
        rows.sort(key=lambda x: (x[0], not x[3]))
        for lvl, disp, typ, isdef in rows:
            ws.cell(row=r, column=1, value=lvl)
            ws.cell(row=r, column=2, value=disp)
            ws.cell(row=r, column=3, value=typ)
            ws.cell(row=r, column=4, value=(0 if isdef else xp_to_reach(lvl)))
            ws.cell(row=r, column=5, value="Default" if isdef else "")
            fill = DEF_FILL if isdef else teamfill(tk)
            for cc in range(1, len(cols)+1):
                cell = ws.cell(row=r, column=cc); cell.fill = fill; cell.font = BODY; cell.border = BORDER
                cell.alignment = L if cc == 2 else C
                if cc == 4: cell.number_format = "#,##0"
            r += 1
        r += 1
    for col, w in zip("ABCDE", [8, 28, 16, 18, 10]):
        ws.column_dimensions[col].width = w

for tk, tlabel in TEAMS:
    build_prog_tab(tk, tlabel)

# --- Challenges ---
ws = wb.create_sheet("Challenges"); ws.sheet_view.showGridLines = False
ws["A1"] = "Challenges — earnable cosmetics"; ws["A1"].font = TITLE
hdr_row(ws, 3, ["Category", "Reward", "Team", "Action", "Scope", "Target"])
CAT_ORDER = {"Hat":0, "Camouflage":1, "Glasses":2, "Facepaint":3}
chal = [w for w in wear.values() if w.get("default") != "1" and w.get("threshold")]
chal.sort(key=lambda w: (CAT_ORDER.get(w.get("category","zzz"),9), w.get("display","")))
r = 4
for w in chal:
    tm = w.get("team","")
    vals = [w.get("category",""), w.get("display",""), tm, w.get("stat",""),
            w.get("scope_value","") or "(any)", int(w.get("threshold","0"))]
    for i, v in enumerate(vals, 1):
        cell = ws.cell(row=r, column=i, value=v)
        cell.fill = teamfill(tm); cell.font = BODY; cell.border = BORDER
        cell.alignment = L if i == 2 else C
        if i == 6: cell.number_format = "#,##0"
    r += 1
for col, w in zip("ABCDEF", [14, 34, 9, 14, 18, 10]): ws.column_dimensions[col].width = w
ws.freeze_panes = "A4"; ws.auto_filter.ref = f"A3:F{r-1}"

wb.save("Tour_of_Duty_Progression_Reference.xlsx")
print("Saved. Sheets:", wb.sheetnames)
print("Challenges:", len(chal))
print("Items in 'Other' slot column:", other_report if other_report else "none")
