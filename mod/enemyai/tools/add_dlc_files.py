r"""add_dlc_files.py - put move files that are NOT in Nioh3_Enemy_Move_Profiles.xlsx (the DLC files) into the mod's data inputs.

    py -I mod/enemyai/tools/add_dlc_files.py <Nioh3-Modding-Local> <unpacked archive_01 dir> <Nioh3_RX_linkdata.lua>

Updates ai_pools/enemy_safe_pools.json + summary.tsv + enemy_move_buckets_research.json (moves classified straight from the
game files, pooled by the unchanged build_safe_pools.py / build_move_buckets.py) and writes ai_pools/Nioh3_RX_linkdata_dlc.lua
(the given linkdata with the files appended at the END, so existing file indices do not move). Then run the usual generators:
gen_rx_header (on the _dlc lua), gen_sq_header, gen_cancel_header, gen_roles_header, gen_fast_poke. Safe to run again.
Classifier checked 2026-12-21 against the 299 spreadsheet files whose move ids are unchanged: opener counts 99.97 %, first hit
99.2 %, last active 99.0 %, max damage 99.8 %, unblockable 100 %, spawns 99.95 %; kind differs only in naming and on
element-only "non-damage hit" rows (reported here as no hitbox).
"""
import collections, json, os, re, struct, sys, tempfile, pathlib
import openpyxl
def _blocks(s,p,lsz,nhit,ntr):
    hl=[];tl=[]
    for sz in lsz:
        nh=struct.unpack_from('<H',s,p)[0]
        if nh>nhit: return None
        hi=list(struct.unpack_from('<%dH'%nh,s,p+2)); q=p+2+2*nh
        nt=struct.unpack_from('<H',s,q)[0]
        if nt>ntr or 4+2*(nh+nt)>sz+2: return None
        ti=list(struct.unpack_from('<%dH'%nt,s,q+2))
        if any(x>=nhit for x in hi) or any(x>=ntr for x in ti): return None
        hl.append(hi); tl.append(ti); p+=sz
    return hl,tl
def parse(path):
    s=open(path,'rb').read()
    w=struct.unpack_from('<4I',s,0); H=w[1]; rows_off=w[3]
    nrow=struct.unpack_from('<H',s,H+4)[0]
    sz=[struct.unpack_from('<II',s,16+8*i) for i in range(6)]
    sec=[(e-z,e) for z,e in sz]
    hits_off=sec[1][0]; trans_off=sec[2][0]
    nhit=(sec[1][1]-sec[1][0])//0xC0; ntr=(sec[2][1]-sec[2][0])//0x80
    szt=H+0x40; lsz=struct.unpack_from('<%dH'%nrow,s,szt)
    r=None; best=-1
    for p in range(szt+2*nrow, szt+2*nrow+40, 2):   # 2026-12-18 21:55 fix: zero padding also validates (empty lists); take the start with the most entries
        q=_blocks(s,p,lsz,nhit,ntr)
        if q:
            n=sum(len(x) for x in q[0])+sum(len(x) for x in q[1])
            if n>best: best=n; r=q
    if not r: raise ValueError('blocks')
    hl,tl=r
    rows=[s[rows_off+i*0x150:rows_off+(i+1)*0x150] for i in range(nrow)]
    hits=[s[hits_off+i*0xC0:hits_off+(i+1)*0xC0] for i in range(nhit)]
    trans=[s[trans_off+i*0x80:trans_off+(i+1)*0x80] for i in range(ntr)]
    return dict(s=s,rows=rows,hl=hl,tl=tl,hits=hits,trans=trans,byid={struct.unpack_from('<H',r,0xC)[0]:i for i,r in enumerate(rows)})
def u16(b,o): return struct.unpack_from('<H',b,o)[0]
def s16(b,o): return struct.unpack_from('<h',b,o)[0]
def tr(t):
    return dict(tgt=u16(t,0),f0=s16(t,0xC),f1=s16(t,0xE),in1=u16(t,0x10),in2=u16(t,0x12),in3=u16(t,0x14),ty=t[0x16:0x1A].hex(),held=t[0x1A],cond=[u16(t,0x20+2*k) for k in range(4)],start=s16(t,0x42),blend=(t[0x44],t[0x45]))
def fmt(d):
    c=' '.join('%04X'%x for x in d['cond'] if x!=0xFFFF) or '-'
    ins='/'.join('%04X'%x for x in (d['in1'],d['in2'],d['in3']) if x!=0xFFFF) or 'none'
    return '-> %04X  f %-13s in %-14s ty %s cond[%s] start %d blend %d/%d'%(d['tgt'],'%d..%d'%(d['f0'],d['f1']),ins,d['ty'],c,d['start'],d['blend'][0],d['blend'][1])
u=lambda h,o:struct.unpack_from('<H',h,o)[0]; s=lambda h,o:struct.unpack_from('<h',h,o)[0]
def ev(r):
    for i in range(16):
        a,f=struct.unpack_from('<Hh',r,0x40+6*i)
        if a!=0xFFFF and a>>8==0x4E: yield a,f
def classify(path):
    p=parse(path)
    op=collections.Counter()
    for t in p['trans']:
        if s(t,0xC)<=0 and t[0x19]!=255:
            for x in set(struct.unpack_from('<6H',t,0)):
                if x!=0xFFFF: op[x]+=1
    f0=collections.Counter(a for r in p['rows'] for a,f in set(ev(r)) if f==0)
    body={a for a,c in f0.items() if c>=0.8*len(p['rows'])}
    out={}
    for i,r in enumerate(p['rows']):
        aid=u(r,0xC); mot=u(r,0x20)
        T=[p['hits'][h] for h in p['hl'][i] if s(p['hits'][h],8)>=0]
        dm=[h for h in T if u(h,0x10)>0]
        grab=bool(T) and all(u(h,0x14)==0xFFFF for h in T)
        spawn=any(f>0 for a,f in ev(r))
        if aid==2 or mot==2: k='Idle'
        elif mot>=30000: k='Reaction / status'
        elif grab: k='Throw (grab damage)' if dm else 'Grab catch'
        elif dm: k='Attack'
        elif spawn: k='Projectile / summon'
        elif aid<0x4E20 and not T: k='Movement / system'
        else: k='No hitbox'
        out[aid]={'Action ID':'0x%X'%aid,'Motion':mot,'Motion family':mot//10,'Kind':k,'As opener':op[aid],
          'First hit frame':min((s(h,8) for h in dm),default=None),
          'Last active frame':max((s(h,8)+u(h,0xC) for h in dm),default=None),
          'Hits':len({s(h,8) for h in dm}),'Max damage per hit':max((u(h,0x10) for h in dm),default=None),
          'Unblockable':'Yes' if r[5]&0x20 else 'No','Spawns object mid-move':'Yes' if spawn else 'No','Next on finish':None}
    return out,p

# (file key, character label, group, role override or None)
FILES = [("38CE6BC7", "CE_ABURASUMASHI_00", "Yokai / creature", None),
         ("A204F078", "DLC_ALCHEMIST_00", "Humanoid (weapon set)", "Ranged"),
         ("28900D68", "CE_DORONYUDO_00", "Yokai / creature", None),
         ("FD292269", "CE_GARAPPA_00", "Yokai / creature", None),
         ("9EC60595", "CE_GARAPPA_01", "Yokai / creature", None),
         ("88643664", "CE_TAKUROBI_00", "Yokai / creature", "Ranged")]

def main(root, arcdir, lua_in):
    root = pathlib.Path(root)
    sys.path.insert(0, str(root / "tools"))
    import build_safe_pools, build_move_buckets
    paths = {n[:8].upper(): os.path.join(arcdir, n) for n in os.listdir(arcdir)}
    cols = ["Character", "Group", "AI file", "Action ID", "Motion", "Motion family", "Kind", "Unblockable", "First hit frame",
            "Last active frame", "Hits", "Max damage per hit", "Spawns object mid-move", "Next on finish", "As opener"]
    data = {k: classify(paths[k]) for k, *_ in FILES}
    with tempfile.TemporaryDirectory() as tmp:
        tmp = pathlib.Path(tmp); (tmp / "ai_pools").mkdir()
        wb = openpyxl.Workbook(); ws = wb.active; ws.title = "Moves"; ws.append(cols)
        for k, char, group, _ in FILES:
            for aid, m in sorted(data[k][0].items()):
                ws.append([char, group, k, m["Action ID"], m["Motion"], m["Motion family"], m["Kind"], m["Unblockable"], m["First hit frame"],
                           m["Last active frame"], m["Hits"], m["Max damage per hit"], m["Spawns object mid-move"], None, m["As opener"]])
        wb.save(tmp / "Nioh3_Enemy_Move_Profiles.xlsx")
        build_safe_pools.main(str(tmp / "Nioh3_Enemy_Move_Profiles.xlsx"), str(tmp / "ai_pools"))
        build_move_buckets.main(str(tmp), str(tmp / "ai_pools"))
        new = json.load(open(tmp / "ai_pools" / "enemy_safe_pools.json", encoding="utf-8"))["files"]
        res = json.load(open(tmp / "ai_pools" / "enemy_move_buckets_research.json", encoding="utf-8"))["files"]
        summ = open(tmp / "ai_pools" / "enemy_safe_pools_summary.tsv", encoding="utf-8").read().splitlines()
    head = summ[0].split("\t")
    rows = {}
    for line in summ[1:]:
        r = dict(zip(head, line.split("\t"))); rows[r["ai_file"]] = r
    for k, _, _, role in FILES:
        b = new[k]["buckets"]
        # no grab-initiator data for these files: a throw forced on its own plays half an animation, so never offer throws
        if "GUARD_BREAKER" in b:
            b["GUARD_BREAKER"] = [e for e in b["GUARD_BREAKER"] if e["kind"] != "Throw (grab damage)"]
        if role:
            new[k]["roles"] = rows[k]["roles"] = role
    ap = root / "ai_pools"
    pools = json.load(open(ap / "enemy_safe_pools.json", encoding="utf-8")); pools["files"].update(new)
    (ap / "enemy_safe_pools.json").write_text(json.dumps(pools, indent=1), encoding="utf-8")
    research = json.load(open(ap / "enemy_move_buckets_research.json", encoding="utf-8")); research["files"].update(res)
    (ap / "enemy_move_buckets_research.json").write_text(json.dumps(research, indent=1), encoding="utf-8")
    old = open(ap / "enemy_safe_pools_summary.tsv", encoding="utf-8").read().splitlines()
    old = [old[0]] + [l for l in old[1:] if l.split("\t")[0] not in rows] + ["\t".join(rows[k][c] for c in old[0].split("\t")) for k, *_ in FILES]
    (ap / "enemy_safe_pools_summary.tsv").write_text("\n".join(old) + "\n", encoding="utf-8")

    # ---- link data (same tables as build_rx_linkdata.py), appended ----
    src = open(lua_in, encoding="utf-8").read()
    tab = {n: re.search(r"^%s=\{(.*)\}\s*$" % n, src, re.M).group(1) for n in ("RX_FILES", "RX_FPOKES", "RX_HASH", "RX_NROWS", "RX_BUSY")}
    have = re.findall(r'"([0-9A-F]{8})"', tab["RX_FILES"])
    hmap = {int(h, 16): [int(x) for x in v.split(",")] for h, v in re.findall(r"\[0x([0-9A-F]{8})\]=\{([0-9,]*)\}", tab["RX_HASH"])}
    kinds = {"Attack", "Throw (grab damage)", "Grab catch", "Projectile / summon"}
    for k, *_ in FILES:
        if k in have:
            continue
        moves, p = data[k]
        have.append(k); idx = len(have)
        for r in p["rows"]:
            h = struct.unpack_from("<I", r, 0xF0)[0]
            if idx not in hmap.setdefault(h, []):
                hmap[h].append(idx)
        poke = sorted({int(e["id"], 16) for b in ("FAST_POKE", "SAFE_FILLER") for e in new[k]["buckets"].get(b, [])})
        busy = {a: (-1 if m["Last active frame"] is None else m["Last active frame"]) for a, m in moves.items() if m["Kind"] in kinds}
        tab["RX_FILES"] += ',"%s"' % k
        tab["RX_FPOKES"] += ",{%s}" % ",".join(map(str, poke))
        tab["RX_NROWS"] += ",%d" % len(p["rows"])
        tab["RX_BUSY"] += ",{%s}" % ",".join("[%d]=%d" % kv for kv in sorted(busy.items()))
    tab["RX_HASH"] = ",".join("[0x%08X]={%s}" % (h, ",".join(map(str, sorted(v)))) for h, v in hmap.items())
    (ap / "Nioh3_RX_linkdata_dlc.lua").write_text("".join("%s={%s}\n" % kv for kv in tab.items()), encoding="utf-8")
    print(len(have), "files,", len(hmap), "hashes")


if __name__ == "__main__":
    if len(sys.argv) != 4:
        sys.exit(__doc__)
    main(*sys.argv[1:])
