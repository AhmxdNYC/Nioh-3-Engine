import json, struct, sys
sys.path.insert(0, "D:/uo-scratch/r330")
import deps
ds=deps.ds; NEW=deps.NEW; OLD=deps.OLD; SN=deps.SN; SO=deps.SO
R=json.load(open(deps.EF/"rvas.json"))["rvas"]
def iat_slots(img):
    pe = struct.unpack_from("<I", img, 0x3C)[0]; imp = struct.unpack_from("<I", img, pe+24+112+8)[0]; out={}
    while imp:
        ilt,_,_,name,iat = struct.unpack_from("<IIIII", img, imp)
        if not name: break
        dll = img[name:img.index(b"\0", name)].decode("latin1"); src = ilt or iat; k=0
        while True:
            e = struct.unpack_from("<Q", img, src+8*k)[0]
            if not e: break
            fn = "#%d" % (e & 0xFFFF) if e >> 63 else img[(e & 0x7FFFFFFF)+2:img.index(b"\0",(e & 0x7FFFFFFF)+2)].decode("latin1")
            out["%s!%s" % (dll, fn)] = iat+8*k; k+=1
        imp += 20
    return out
IN, IO = iat_slots(NEW), iat_slots(OLD)
def resolve(img, secs, e, iat):
    k=e["kind"]
    if k=="iat":
        return next((v for n,v in iat.items() if n.lower()==e["iat"].lower()), None)
    if k=="none": return None
    pat=[None if t.startswith("?") else int(t,16) for t in e["pattern"].split()]
    h=ds.count(img, secs, pat)
    if len(h)!=1: return None
    site=h[0]+e.get("offset",0)
    if k=="code": return site
    a=site; disp=struct.unpack_from("<i", img, a+e["disp_off"])[0]
    return a+e["insn_len"]+disp+e.get("addend",0)
out=[]
for e in R:
    rva=int(e["rva"],16)
    n=resolve(NEW,SN,e,IN); o=resolve(OLD,SO,e,IO)
    sem=None
    if o is not None and e["kind"]=="code":
        p=deps.code_peer(rva); sem = (p==o) if p is not None else "nopeer"
    elif o is not None and e["kind"]=="global":
        p=deps.data_peer(rva, 0, 0)
        if p is None and deps.in_rdata(NEW,rva) and NEW[rva:rva+16]==OLD[o:o+16]: p=o
        sem = (p==o) if p is not None else "nopeer"
    elif o is not None: sem=True
    out.append({"rva":rva,"kind":e["kind"],"new_ok":n==rva,"old":o,"sem":sem,"used_in":e.get("used_in",[]),"what":e.get("what","")})
    if not (n==rva and o is not None and sem is True):
        print(f"{rva:8X} {e['kind']:6} new_ok={n==rva} old={hex(o) if o is not None else None} sem={sem} {','.join(e.get('used_in',[]))[:60]}", flush=True)
json.dump(out, open("D:/uo-scratch/r330/rvas_old.json","w"), indent=1)
print(len(out), "entries;", sum(1 for x in out if x["new_ok"] and x["old"] is not None and x["sem"] is True), "resolve + cross-check on 3.00.01")
