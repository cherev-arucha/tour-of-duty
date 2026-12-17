#!/usr/bin/env python3
"""catalog_weapon_attrs.txt: short weapon name (Weapon_ID minus 'weapon_') ->
"Slot|Group|Family", for kill->scope classification. Source: weapon_reference_fixed.csv."""
import csv
UP="/mnt/user-data/uploads"
wep=list(csv.DictReader(open(f"{UP}/weapon_reference_fixed.csv",newline='',encoding='utf-8-sig')))
out=['"weapon_attrs"','{']
n=0
for w in wep:
    wid=w['Weapon_ID'].strip()
    if not wid.startswith('weapon_'): continue
    short=wid[7:]
    val="%s|%s|%s" % (w['Slot'].strip(), w['Group'].strip(), w['Family'].strip())
    out.append('\t"%s"\t"%s"' % (short, val))
    n+=1
out.append('}')
open("catalog_weapon_attrs.txt","w",encoding="utf-8",newline="\n").write("\n".join(out))
print("weapon_attrs entries:",n)
