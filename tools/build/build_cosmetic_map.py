#!/usr/bin/env python3
"""Generate catalog_cosmetic_map.txt: maps a cosmetic SELECTION (as sent by
set_hat/set_glasses/set_facepaint or the camo netprop) to a catalog Item_ID.
Keys: "hat|TEAM|model.mdl|skin", "glasses|TEAM|model.mdl|idx",
      "facepaint|TEAM|idx", "camo|TEAM|idx".  Value: Item_ID.
Sources: vietnam_loadout.txt (hats/glasses authoritative) + wearable_reference.csv
(facepaint/camo indices)."""
import re, csv, sys, os
UP="/mnt/user-data/uploads"
raw=open(f"{UP}/vietnam_loadout.txt",encoding="utf-8",errors="replace").read().replace("\r","")
raw=re.sub(r"//[^\n]*","",raw)  # strip KV line comments (e.g. inline // on hat_nva5)

def block(text, key):
    i=text.find('"%s"'%key)
    if i<0: return ""
    b=text.find('{',i); d=0; j=b
    while j<len(text):
        if text[j]=='{': d+=1
        elif text[j]=='}':
            d-=1
            if d==0: return text[b:j+1]
        j+=1
    return text[b:]

wear=block(raw,"wearables")
entries={}   # key -> item_id

# ---- hats: wearables->hats->TEAM->item{ model, skins } ----
hats=block(wear,"hats")
for team in ("US","VC"):
    tb=block(hats,team)
    for m in re.finditer(r'"(hat_[^"]+)"\s*\{([^}]*)\}', tb):
        name=m.group(1); body=m.group(2)
        mod=re.search(r'"model"\s*"([^"]+)"',body); sk=re.search(r'"skins"\s*"([^"]+)"',body)
        if not (mod and sk): continue
        base=mod.group(1).split("\\")[-1].lower()
        vals=[v.strip() for v in sk.group(1).split(",") if v.strip()!=""]
        for v in set(vals):
            entries[f"hat|{team}|{base}|{v}"]=name

# ---- glasses: wearables->glasses->TEAM->{ item "model" } order = index ----
gl=block(wear,"glasses")
for team in ("US","VC"):
    tb=block(gl,team)
    idx=0
    for m in re.finditer(r'"([a-z_]+)"\s+"([^"]+\.mdl)"', tb):
        name=m.group(1); base=m.group(2).split("\\")[-1].lower()
        entries[f"glasses|{team}|{base}|{idx}"]=name
        idx+=1

# ---- facepaint + camo: indices from wearable_reference notes (team-aware) ----
ref=list(csv.DictReader(open(f"{UP}/wearable_reference.csv",newline="",encoding="utf-8-sig")))
for r in ref:
    note=r["Notes"]; team=r["Team"]
    if r["Category"]=="Facepaint":
        mi=re.search(r'paint\s*index\s*=\s*(-?\d+)',note)
        if mi: entries[f"facepaint|{team}|{mi.group(1)}"]=r["Item_ID"]
    elif r["Category"]=="Camouflage":
        mi=re.search(r'skin\s*index\s*=\s*(-?\d+)',note)
        if mi: entries[f"camo|{team}|{mi.group(1)}"]=r["Item_ID"]

# ---- write KV ----
def esc(s): return s
out=['"cosmetic_map"','{']
for k in sorted(entries):
    out.append('\t"%s"\t"%s"'%(k,entries[k]))
out.append('}')
open("catalog_cosmetic_map.txt","w",encoding="utf-8",newline="\n").write("\n".join(out))
print("entries:",len(entries))
for probe in ["hat|US|hat_helmetuscovered.mdl|1","hat|US|hat_helmetuscovered.mdl|3",
              "hat|US|hat_helmetuscovered.mdl|4","glasses|US|glasses_us.mdl|0",
              "glasses|US|glasses_us.mdl|1","facepaint|US|1","camo|US|3","camo|VC|0"]:
    print(f"  {probe:38} -> {entries.get(probe,'(none)')}")
