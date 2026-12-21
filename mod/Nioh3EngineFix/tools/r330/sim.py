import json, struct, re, sys
from pathlib import Path
EF = Path("D:/nioh3-wt/fix-subdir-asi/mod/Nioh3EngineFix")
NEW = Path("D:/nioh3-re/exe-dlc2-30002/Nioh3.dump.exe").read_bytes()
OLD = Path("D:/nioh3-re/exe-dlc2-day1/Nioh3.dump.exe").read_bytes()
def execs(img):
    pe = struct.unpack_from("<I", img, 0x3C)[0]; n = struct.unpack_from("<H", img, pe+6)[0]; sh = pe+24+struct.unpack_from("<H", img, pe+20)[0]
    out=[]
    for i in range(n):
        o=sh+40*i; vs,va=struct.unpack_from("<II", img, o+8); ch=struct.unpack_from("<I", img, o+36)[0]
        if ch & 0x20000000: out.append((va, va+vs))
    return out
EX = {id(NEW): execs(NEW), id(OLD): execs(OLD)}
def parse(p):
    toks=p.split(); return bytes(0 if t.startswith("?") else int(t,16) for t in toks), [not t.startswith("?") for t in toks]
_rx={}
def scan(img, pat, limit=2):
    if pat not in _rx:
        b,m=parse(pat)
        _rx[pat]=re.compile(b"".join(re.escape(bytes([x])) if k else b"." for x,k in zip(b,m)), re.S)
    rx=_rx[pat]; hits=[]
    for lo,hi in EX[id(img)]:
        for mm in rx.finditer(img, lo, hi):
            hits.append(mm.start())
            if len(hits)>=limit: return hits
    return hits
D=json.load(open(EF/"patches.json")); R=json.load(open(EF/"rvas.json"))
def site_unknown(img, s):
    if s.get("kind")=="vptr": return False, "vptr known-only"
    pat=s["pattern"]; off=s.get("offset",0); hits=scan(img,pat)
    if len(hits)!=1: return False, f"pattern hits {len(hits)}"
    a=hits[0]+off; b,m=parse(pat); orig=bytes.fromhex(s["orig"].replace(" ","")) if s.get("orig") else b""
    for k in range(len(orig)):
        if img[a+k]!=orig[k] and m[off+k]: return False, f"orig differs +{k}"
    return True, hex(a)
if __name__=="__main__":
    groups=sys.argv[1].split(",")
    for s in D["sites"]:
        if s["group"] in groups:
            okn,wn=site_unknown(NEW,s); oko,wo=site_unknown(OLD,s)
            print(f"SITE {s['group']:6} {s['id']:6} rva {s['rva']:>9} new {okn} {wn:10} old {oko} {wo}")
