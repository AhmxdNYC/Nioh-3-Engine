import json,difflib,collections,re
from match4 import *
m=json.load(open('/tmp/re/match4.json'))
seen=set();hist=collections.defaultdict(collections.Counter)
def disps(i):
    out=[]
    for mo in re.finditer(r'\[([^\]]*)\]',i.op_str):
        for h in re.findall(r'(?:\+|-) ?0x([0-9a-f]+)',mo.group(1)): out.append(int(h,16))
    return out
for k,r in m.items():
    if not r or r['score']<0.6 or r['fn_old'] in seen: continue
    seen.add(r['fn_old'])
    os=int(r['fn_old'],16); oe=old_fn(os)[1]; ns=int(r['fn_new'],16); ne=new_fn(ns)[1]
    oi=insns(OLD,0x1000,os,oe); ni=insns(NEW,0,ns,ne)
    ot=[norm(i.mnemonic,i.op_str) for i in oi]; nt=[norm(i.mnemonic,i.op_str) for i in ni]
    sm=difflib.SequenceMatcher(None,ot,nt,autojunk=False)
    for tag,a,b,c,d in sm.get_opcodes():
        if tag!='equal': continue
        for x,y in zip(oi[a:b],ni[c:d]):
            dx,dy=disps(x),disps(y)
            if len(dx)==len(dy):
                for p,q in zip(dx,dy):
                    if p>=0x40: hist[p][q]+=1
tot=sum(sum(c.values()) for c in hist.values()); same=sum(c.get(p,0) for p,c in hist.items())
print('functions',len(seen),'disp pairs',tot,'unchanged',same)
ch=[(p,c.most_common(2)) for p,c in hist.items() if c.most_common(1)[0][0]!=p]
print(len(hist),'distinct old offsets;',len(ch),'with changed target')
json.dump({hex(p):{hex(q):n for q,n in c.items()} for p,c in hist.items()},open('/tmp/re/offset_hist.json','w'))
for p,c in sorted(ch)[:25]: print(hex(p),[(hex(q),n) for q,n in c])
