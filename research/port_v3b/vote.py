import pickle,collections,re
from skel import *
ent,res=pickle.load(open('res.pkl','rb'))
pairs=[(n,res[n][1][0]) for o,n,_ in ent if res[n][0]=='ok']
def ripT(img,rva,nb):
    out=[]
    for ins in md.disasm(img[rva:rva+nb+16],rva):
        if (ins.address-rva)>=nb: break
        t=None
        for o in ins.operands:
            if o.type==X86_OP_MEM and o.mem.base==X86_REG_RIP: t=ins.address+ins.size+o.mem.disp
        if ins.mnemonic in('call','jmp') and ins.operands and ins.operands[0].type==X86_OP_IMM: t=ins.operands[0].imm
        out.append((ins.address-rva,ins.mnemonic,t))
    return out
vote=collections.defaultdict(collections.Counter)
for a,b in pairs:
    x=ripT(A,a,300); y=ripT(B,b,300)
    if [i[1] for i in x[:12]]!=[i[1] for i in y[:12]]: continue
    for i,j in zip(x,y):
        if i[1]!=j[1]: break
        if i[2] and j[2]: vote[i[2]][j[2]]+=1
pickle.dump(dict(vote),open('vote.pkl','wb'))
miss=[n for o,n,_ in ent if res[n][0]!='ok']
for n in miss:
    v=vote.get(n); print(hex(n), {hex(k):c for k,c in v.most_common(3)} if v else None)
# also stats: do votes for matched code agree with res?
bad=0
for o,n,_ in ent:
    if res[n][0]=='ok' and n in vote:
        top=vote[n].most_common(1)[0][0]
        if top!=res[n][1][0]: bad+=1; print('disagree',hex(n),hex(res[n][1][0]),hex(top))
print('bad',bad)
