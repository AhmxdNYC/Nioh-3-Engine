import re,json
from rd import NEW
src=open('/tmp/m3/mod/Nioh3Training/src/rvas_gen.h').read()
rows=re.findall(r'\{(0x[0-9A-Fa-f]+), (GRV_\w+), "([^"]*)", (-?\d+), (0x[0-9A-Fa-f]+),[^}]*\}',src)
sk=json.load(open('skel_all.json')); m4=json.load(open('match4.json'))
out={}
for rva,kind,pat,off,anc in rows:
    if kind!='GRV_CODE': continue
    toks=pat.split()
    rx=b''.join(b'.' if t in('?','??') else re.escape(bytes([int(t,16)])) for t in toks)
    hits=[m.start()-int(off) for m in re.finditer(rx,NEW[0x1000:0x3bed91b],re.S)] if False else None
    r=re.compile(rx,re.S); h=[m.start()+0x0 for m in r.finditer(NEW,0x1000,0x3bed91b)]
    h=[x-int(off) for x in h]
    k=hex(int(rva,16))
    s=sk.get(k); skh=s['hits'] if s and s['nh']==1 else None
    mm=m4.get(k); mh=mm['new'] if mm and mm.get('new') and mm['score']>=0.7 else None
    out[k]={'pat':h[:5],'npat':len(h),'skel':skh[0] if skh else None,'m4':mh}
json.dump(out,open('cand.json','w'))
import collections
c=collections.Counter()
for k,v in out.items():
    p=hex(v['pat'][0]) if v['npat']==1 else None
    votes=[x for x in (p,v['skel'],v['m4']) if x]
    agree=max(collections.Counter(votes).values()) if votes else 0
    c[agree]+=1
print(c, len(out))
