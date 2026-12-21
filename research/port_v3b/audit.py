import pickle,re
from skel import *
ent,res=pickle.load(open('res.pkl','rb')); final=pickle.load(open('final.pkl','rb'))
def seq(img,rva,nb):
    out=[]
    for ins in md.disasm(img[rva:rva+nb+16],rva):
        if ins.address-rva>=nb: break
        d=[(o.mem.disp if o.type==X86_OP_MEM and o.mem.base!=X86_REG_RIP else None) for o in ins.operands]
        imm=[o.imm for o in ins.operands if o.type==X86_OP_IMM] if not ins.mnemonic.startswith(('call','j')) else []
        out.append((ins.mnemonic,tuple(d),tuple(imm) if all(abs(i)<0x10000 for i in imm) else ()))
    return out
bad=0;chk=0
for o,n,_ in ent:
    s,h=res[n]
    if s!='ok': continue
    nn=h[0]
    if nn==n: 
        # unchanged address: compare bytes anyway
        pass
    x=seq(A,n,400); y=seq(B,nn,400)
    L=min(len(x),len(y)); chk+=1
    diffs=[(i,x[i],y[i]) for i in range(L) if x[i]!=y[i]]
    if diffs or len(x)!=len(y):
        bad+=1; print(hex(n),'->',hex(nn),'len',len(x),len(y),'first diffs',diffs[:2])
print('checked',chk,'with differences',bad)
