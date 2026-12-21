import pickle,numpy as np,re,collections
from skel import A,B
ent,res=pickle.load(open('res.pkl','rb')); vote=pickle.load(open('vote.pkl','rb'))
TEXT=0x38E0000
a=np.frombuffer(A,np.uint8)
def sites(T):
    out=[]
    for ext in (0,1,4):
        # disp at p: target=p+4+ext+disp
        # use int32 view for each alignment
        for al in range(4):
            v=np.frombuffer(A[al:al+((TEXT-al)//4)*4],dtype='<i4')
            p=al+4*np.arange(len(v),dtype=np.int64)
            tgt=p+4+ext+v.astype(np.int64)
            idx=np.nonzero(tgt==T)[0]
            out+= [(int(p[i]),ext) for i in idx]
    return out
miss=[n for o,n,_ in ent if res[n][0]!='ok']
final={}
for T in miss:
    if T in vote and sum(vote[T].values())>=2: final[T]=(vote[T].most_common(1)[0][0],'vote%d'%sum(vote[T].values())); continue
    ss=sites(T); votes=collections.Counter(); 
    for p,ext in ss[:60]:
        pre=A[p-20:p]; post=A[p+4:p+4+ext+8]
        # verify opcode looks like modrm rip-rel (mod=00 rm=101) at p-1
        if (A[p-1]&0xC7)!=0x05: continue
        pat=re.compile(re.escape(pre)+b'....'+re.escape(post),re.S)
        h=[m.start() for m in pat.finditer(B)]
        if len(h)==1:
            q=h[0]+20; d=int.from_bytes(B[q:q+4],'little',signed=True); votes[q+4+ext+d]+=1
    final[T]=(votes.most_common(1)[0][0],'xref%s'%dict(votes)) if votes else (None,'nosite %d sites'%len(ss))
for T,v in final.items(): print(hex(T),hex(v[0]) if v[0] else None,v[1] if len(str(v[1]))<80 else str(v[1])[:80])
pickle.dump(final,open('final.pkl','wb'))
