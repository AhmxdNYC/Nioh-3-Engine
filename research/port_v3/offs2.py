import json,difflib,collections,re,sys
from match4 import *
import port_map
acc=json.load(open('acc.json'))
pairs=[(o,n) for o,n,_ in port_map.MAP]+[(int(k,16),int(v[0],16)) for k,v in acc.items()]
extra=[(0x66C4A8,0x70D0F0)]
seen=set(); hist=collections.defaultdict(collections.Counter)
def disps(i):
    out=[]
    for mo in re.finditer(r'\[([^\]]*)\]',i.op_str):
        for h in re.findall(r'(?:\+|-) ?0x([0-9a-f]+)',mo.group(1)): out.append(int(h,16))
    return out
nf=0
for o,n in pairs+extra:
    if o<0x10000 or o>=OLDEND or n>=0x3bef000: continue
    if o in seen: continue
    seen.add(o)
    oe=min(old_fn(o)[1],o+1400); ne=min(new_fn(n)[1],n+1400)
    if oe<=o+12 or ne<=n+12: continue
    oi=insns(OLD,0x1000,o,oe); ni=insns(NEW,0,n,ne)
    ot=[norm(i.mnemonic,i.op_str) for i in oi]; nt=[norm(i.mnemonic,i.op_str) for i in ni]
    if len(ot)>1500 or len(nt)>1500: continue
    sm=difflib.SequenceMatcher(None,ot,nt,autojunk=False)
    if sm.ratio()<0.5: continue
    nf+=1
    for tag,a,b,c,d in sm.get_opcodes():
        if tag not in('equal','replace') or (b-a)!=(d-c): continue
        for x,y in zip(oi[a:b],ni[c:d]):
            if x.mnemonic!=y.mnemonic: continue
            dx,dy=disps(x),disps(y)
            if len(dx)==len(dy):
                for p,q in zip(dx,dy):
                    if p>=0x40: hist[p][q]+=1
print('functions used',nf)
json.dump({hex(p):{hex(q):n for q,n in c.items()} for p,c in hist.items()},open('offset_hist2.json','w'))
if len(sys.argv)>1:
    for a in sys.argv[1:]:
        p=int(a,16); print(a,[(hex(q),n) for q,n in hist[p].most_common(5)])
