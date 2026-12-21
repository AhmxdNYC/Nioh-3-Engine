import pickle,re,numpy as np,collections
from skel import *
ent,res=pickle.load(open('res.pkl','rb')); final=pickle.load(open('final.pkl','rb'))
TEXT=0x38E0000
def code_map(r):
    sk,h=find(r,64)
    if sk is None or len(h)!=1:
        sk,h=find(r,200)
    return h
def data_map(T):
    out=collections.Counter()
    for ext in (0,1,4):
        for al in range(4):
            v=np.frombuffer(A[al:al+((TEXT-al)//4)*4],dtype='<i4'); p=al+4*np.arange(len(v),dtype=np.int64)
            for i in np.nonzero(p+4+ext+v.astype(np.int64)==T)[0][:40]:
                p0=int(p[i])
                if (A[p0-1]&0xC7)!=0x05: continue
                pat=re.compile(re.escape(A[p0-20:p0])+b'....'+re.escape(A[p0+4:p0+4+ext+8]),re.S)
                h=[m.start() for m in pat.finditer(B)]
                if len(h)==1:
                    q=h[0]+20; out[q+4+ext+int.from_bytes(B[q:q+4],'little',signed=True)]+=1
    return out
raw_code=[0x697134,0x697174,0x1195B2D,0x22C7534,0x4933E8,0x4934C8,0x49A440,0x158CD8,0x22D2138,0x262ADE8,0x18779C]
for r in raw_code: print('code',hex(r),[hex(x) for x in code_map(r)])
for T in (0x4EEB660,0x48EBA28): print('data',hex(T),{hex(k):v for k,v in data_map(T).items()})
