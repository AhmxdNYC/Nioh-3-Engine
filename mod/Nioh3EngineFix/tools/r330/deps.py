import json, struct, sys, importlib.util
from pathlib import Path
import capstone
REPO = Path("D:/nioh3-wt/fix-subdir-asi"); EF = REPO/"mod/Nioh3EngineFix"
spec = importlib.util.spec_from_file_location("ds", REPO/"mod/Nioh3BossRematch/tools/derive_sites.py"); ds = importlib.util.module_from_spec(spec); spec.loader.exec_module(ds)
NEW = Path("D:/nioh3-re/exe-dlc2-30002/Nioh3.dump.exe").read_bytes()
OLD = Path("D:/nioh3-re/exe-dlc2-day1/Nioh3.dump.exe").read_bytes()
SN, SO = ds.exec_sections(NEW), ds.exec_sections(OLD)
md = ds.md
def insns(img, a, end):
    out=[]
    while a < end:
        i = next(md.disasm(img[a:a+15], a), None)
        if i is None: return None
        out.append(i); a += i.size
    return out
def fields(img, a, end):
    """(field_off, kind, target) for rel32/disp32 in [a,end)"""
    out=[]
    for i in insns(img, a, end) or []:
        if i.disp_size and any(op.type==capstone.x86.X86_OP_MEM and op.mem.base==capstone.x86.X86_REG_RIP for op in i.operands):
            disp = struct.unpack_from("<i", img, i.address+i.disp_offset)[0]
            out.append((i.address+i.disp_offset, "data", i.address+i.size+disp))
        if (i.group(capstone.CS_GRP_CALL) or i.group(capstone.CS_GRP_JUMP)) and i.imm_size==4 and i.operands and i.operands[0].type==capstone.x86.X86_OP_IMM:
            out.append((i.address+i.imm_offset, "code", i.operands[0].imm))
    return out
def make_pattern(img, secs, rva, n):
    """unique wildcard pattern covering [rva, rva+n): grow forward, then backward"""
    for extra in range(0, 129, 8):
        for back in (0, 8, 16, 24, 32, 48, 64):
            s = rva - back
            if back:
                s = None
                for c in range(rva - back, rva):
                    ins = insns(img, c, rva)
                    if ins is not None and sum(x.size for x in ins) == rva - c: s = c; break
                if s is None: continue
            pat = ds.wild_mask(img, s, (rva - s) + n + extra)
            if not pat or len(pat) < (rva-s)+n: continue
            if sum(b is not None for b in pat) < 8: continue
            h = ds.count(img, secs, pat)
            if len(h)==1 and h[0]==s and len(ds.count(OLD, SO, pat))==1: return pat, rva - s
    return None, 0
_code={}
def code_peer(t):
    """where NEW code target t is in OLD: its own unique pattern; else (twin copies) the same copy index among an
    equal number of copies in both builds"""
    if t in _code: return _code[t]
    r=None
    for n in range(16, 161, 8):
        pat = ds.wild_mask(NEW, t, n)
        if not pat or sum(b is not None for b in pat) < 8: continue
        if len(ds.count(NEW, SN, pat)) != 1: continue
        h = ds.count(OLD, SO, pat)
        if len(h) == 1: r = h[0]
        break
    if r is None:
        pat = ds.wild_mask(NEW, t, 160)
        if pat:
            hn, ho = ds.count(NEW, SN, pat, 5), ds.count(OLD, SO, pat, 5)
            if 2 <= len(hn) == len(ho) <= 4 and t in hn: r = ho[hn.index(t)]
    _code[t]=r; return r
def data_peer(t, skip_lo, skip_hi):
    """where NEW data target t is in OLD, via an independent rip-relative reference outside the dep"""
    for p in ds.find_refs(NEW, SN, t)[:40]:
        if skip_lo <= p < skip_hi: continue
        i = ds.insn_at_disp(NEW, p)
        if not i: continue
        start = i.address
        a = code_peer(start)
        if a is None: continue
        disp = struct.unpack_from("<i", OLD, a + (p-start))[0]
        return a + (p-start) + 4 + disp
    return None
def sec_of(img, a):
    pe = struct.unpack_from("<I", img, 0x3C)[0]; n = struct.unpack_from("<H", img, pe+6)[0]; sh = pe+24+struct.unpack_from("<H", img, pe+20)[0]
    for i in range(n):
        o=sh+40*i; vs,va=struct.unpack_from("<II", img, o+8)
        if va <= a < va+vs: return img[o:o+8].rstrip(b"\0").decode()
    return None
def in_rdata(img, a): return sec_of(img, a) == ".rdata"
def analyze(dep):
    rva=int(dep["rva"],16)
    b = bytes.fromhex(dep["bytes"].replace(" ","")) if "bytes" in dep else NEW[rva:rva+int(dep["len"])]
    n=len(b)
    res={"group":dep["group"],"rva":rva,"len":n}
    if insns(NEW, rva, rva+n) is None: res["err"]="not decodable"; return res
    pat, off = make_pattern(NEW, SN, rva, n)
    if not pat: res["err"]="no unique pattern in 3.00.02"; return res
    res["pattern"]=ds.to_str(pat); res["offset"]=off
    h = ds.count(OLD, SO, pat)
    if len(h)!=1: res["err"]=f"3.00.01 hits {len(h)}"; return res
    o = h[0]+off; res["old"]=o
    # semantic: each wildcarded field inside the dep range must point at the same thing
    bad=[]
    for fo, kind, t in fields(NEW, rva, rva+n):
        if kind=="code" and rva <= t < rva+n: continue   # branch inside the dep: same relative
        ot_field = o + (fo-rva)
        if kind=="code":
            rel=struct.unpack_from("<i", OLD, ot_field)[0]
            # find insn end: same as NEW layout
            end = fo + 4 + (0)  # rel32 is last field for branches
            ot = o + (end - rva) + rel
            peer = (ot - (t - rva)) if False else code_peer(t)
            if peer is None or peer != ot: bad.append(f"code {t:X}->old {ot:X} peer {peer}")
        else:
            ins = [i for i in insns(NEW, rva, rva+n) if i.address <= fo < i.address+i.size][0]
            disp=struct.unpack_from("<i", OLD, ot_field)[0]
            ot = o + (ins.address+ins.size - rva) + disp
            peer = data_peer(t, rva, rva+n)
            if peer is None and in_rdata(NEW, t) and in_rdata(OLD, ot) and NEW[t:t+16] == OLD[ot:ot+16]:
                peer = ot   # read-only constant: the value is what the code relies on (16 bytes equal)
            if peer is None or peer != ot: bad.append(f"data {t:X}->old {ot:X} peer {peer}")
    if bad: res["err"]="semantic: "+"; ".join(bad)
    return res
if __name__=="__main__":
    D=json.load(open(EF/"patches.json"))
    groups=set(sys.argv[1].split(","))
    out=[]
    for dep in D["deps"]:
        if dep["group"] in groups:
            r=analyze(dep); out.append(r)
            print(f"{r['group']:6} {r['rva']:8X} len {r['len']:3} old {hex(r['old']) if 'old' in r else '-':10} {r.get('err','OK')}", flush=True)
    json.dump(out, open(sys.argv[2] if len(sys.argv)>2 else "D:/uo-scratch/r330/deps_out.json","w"), indent=1)
