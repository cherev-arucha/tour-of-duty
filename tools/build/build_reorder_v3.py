#!/usr/bin/env python3
import csv, re, collections

SRC='/mnt/user-data/uploads/progression_database_fixed.csv'
def wbc(path):
    txt=open(path,encoding='utf-8',errors='ignore').read()
    toks=re.findall(r'"((?:[^"\\]|\\.)*)"|(\{)|(\})',txt)
    stack=[];res=collections.defaultdict(set);pend=None;i=0
    while i<len(toks):
        s,ob,cb=toks[i]
        if ob=='{':stack.append(pend if pend is not None else "?");pend=None;i+=1;continue
        if cb=='}':
            if stack:stack.pop()
            i+=1;continue
        nx=toks[i+1] if i+1<len(toks) else ("","","")
        if nx[1]=='{':pend=s;i+=1;continue
        if s.startswith("weapon_") and len(stack)>=4:res[(stack[2].upper(),stack[3].lower())].add(s)
        i+=2
    return res
std_l=wbc('/mnt/user-data/uploads/vietnam_loadout.txt');spc_l=wbc('/mnt/user-data/uploads/vietnam_loadout_special.txt')
SPEC={k:spc_l.get(k,set())-std_l.get(k,set()) for k in set(list(std_l)+list(spc_l))}
def isspec(t,c,wid,g,d):
    if 'crossbow' in wid.lower() or g.lower()=='crossbow' or 'crossbow' in d.lower():return True
    return wid in SPEC.get((t.upper(),c.lower()),set())

_rdr=csv.DictReader(open(SRC)); FIELDS=list(_rdr.fieldnames)
rows=[r for r in _rdr if r['Enabled'].strip().upper()=='TRUE' and 'fist' not in r['Weapon_ID'].lower()]
TEAMS=["US","VC"];CLS=["Assault","Medic","Engineer","Radioman","Gunner","Sniper"]
OTHERCYCLE=["Secondary","Grenade","Melee","Launcher","Smoke","Accessory"]
def yr(r):
    try:
        y=int(r["Year"]);return y if y>0 else 99999
    except:return 99999

def rotate_others(by_type):
    q={t:list(by_type[t]) for t in by_type if t!="Primary" and by_type[t]}
    order=[t for t in OTHERCYCLE if t in q]+[t for t in q if t not in OTHERCYCLE]
    seq=[]
    while any(q[t] for t in order):
        for t in order:
            if q[t]: seq.append(t); q[t].pop(0)
    return seq

def merge_labels(nP, others, first_primary):
    # even fractional interleave of nP 'Primary' with the 'others' label list
    res=[]; 
    if first_primary and nP>0:
        res.append("Primary"); nP-=1
    nO=len(others); io=0; ip=0
    total=nP+nO
    while ip<nP or io<nO:
        rp=(ip+0.5)/nP if nP else 2
        ro=(io+0.5)/nO if nO else 2
        if ip<nP and (rp<=ro or io>=nO):
            res.append("Primary"); ip+=1
        else:
            res.append(others[io]); io+=1
    return res

# build per-class layout + per-type year-sorted queues (per block)
layout={}; queues={}
for t in TEAMS:
    for c in CLS:
        key=(t,c); tc=[r for r in rows if r['Team']==t and r['Class']==c]
        defs=sorted([r for r in tc if r['Default'].strip().upper()=='TRUE'],key=lambda r:int(r['Sort_Order']))
        blocks={'std':collections.defaultdict(list),'spc':collections.defaultdict(list)}
        for r in tc:
            if r['Default'].strip().upper()=='TRUE':continue
            b='spc' if isspec(t,c,r['Weapon_ID'],r['Group'],r['Display_Name']) else 'std'
            blocks[b][r['Slot']].append(r)
        for b in blocks:
            for s in blocks[b]: blocks[b][s].sort(key=lambda r:(yr(r),r['Display_Name']))
        full=[]
        for b,first in (('std',True),('spc',False)):
            nP=len(blocks[b].get('Primary',[]))
            others=rotate_others(blocks[b])
            for lab in merge_labels(nP,others,first): full.append((b,lab))
        layout[key]=full
        queues[key]={b:{s:list(v) for s,v in blocks[b].items()} for b in blocks}
        queues[key]['_def']=defs

# global fill with rule-2 (same weapon >=4 levels apart across classes)
assign=collections.defaultdict(dict); wlevels=collections.defaultdict(list); flags=[]
MAXL={k:1+len(layout[k]) for k in layout}
def ok(wid,key,lvl): return all(k2==key or abs(lvl-l2)>=4 for k2,l2 in wlevels[wid])
for level in range(2,max(MAXL.values())+1):
    for t in TEAMS:
        for c in CLS:
            key=(t,c); idx=level-2
            if idx>=len(layout[key]): continue
            b,typ=layout[key][idx]; q=queues[key][b][typ]
            pick=next((w for w in q if ok(w['Weapon_ID'],key,level)),None)
            flagged=pick is None
            if pick is None: pick=q[0]
            q.remove(pick); assign[key][level]=pick
            wlevels[pick['Weapon_ID']].append((key,level))
            if flagged: flags.append((key,level))

TAG={"Primary":"P","Secondary":"S","Grenade":"G","Melee":"M","Launcher":"L","Smoke":"Sm","Accessory":"A"}
# write corrected source-of-truth CSV (fists dropped; Unlock_Level + Sort_Order rewritten)
out_rows=[]
for t in TEAMS:
    for c in CLS:
        key=(t,c); so=1
        for r in queues[key]['_def']:
            r['Unlock_Level']='1'; r['Sort_Order']=str(so); so+=1; out_rows.append(r)
        for lvl in sorted(assign[key]):
            r=assign[key][lvl]; r['Unlock_Level']=str(lvl); r['Sort_Order']=str(so); so+=1; out_rows.append(r)
with open('progression_database_fixed.csv','w',newline='') as f:
    w=csv.DictWriter(f,fieldnames=FIELDS); w.writeheader(); w.writerows(out_rows)
print("Wrote progression_database_fixed.csv rows:",len(out_rows))
def show(key):
    t,c=key
    print(f"\n=== {t} {c}  (L1 defaults: {', '.join(r['Display_Name'] for r in queues[key]['_def'])}) ===")
    line=[]; last_block='std'
    for lvl in sorted(assign[key]):
        r=assign[key][lvl]
        b='spc' if isspec(t,c,r['Weapon_ID'],r['Group'],r['Display_Name']) else 'std'
        if b!=last_block:
            if line: print("  "+"   ".join(line)); line=[]
            print("  --- specialty ---"); last_block=b
        line.append(f"L{lvl} {r['Display_Name']}({TAG.get(r['Slot'],'?')})")
        if len(line)==3: print("  "+"   ".join(line)); line=[]
    if line: print("  "+"   ".join(line))

print("Rule-2 forced clashes (all 12 tracks):",len(flags))
for key in [("US","Assault"),("US","Medic"),("US","Engineer")]:
    show(key)
