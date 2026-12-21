import re,sys,numpy as np
from capstone import *
from capstone.x86 import *
A=open('/mnt/user-data/uploads/Nioh3/Nioh3_v6B1FC343_image.bin','rb').read()
B=open('/mnt/user-data/uploads/Nioh3/Nioh3_v6B223E95_image.bin','rb').read()
md=Cs(CS_ARCH_X86,CS_MODE_64); md.detail=True
def skel(img,rva,nbytes=64):
    code=img[rva:rva+nbytes+16]; pat=b''; out=[]; used=0
    for ins in md.disasm(code,rva):
        if used>=nbytes: break
        raw=bytes(ins.bytes); m=bytearray(len(raw)); # 1 = wildcard
        d=ins.disp_offset; di=ins.disp_size
        if any(o.type==X86_OP_MEM and o.mem.base==X86_REG_RIP for o in ins.operands):
            for k in range(di): m[d+k]=1
        if ins.mnemonic in('call','jmp') or ins.mnemonic.startswith('j'):
            if ins.imm_size and len(raw)>=5: 
                for k in range(len(raw)-4,len(raw)): m[k]=1
        ioff=ins.imm_offset; isz=ins.imm_size
        if isz>=4 and ins.mnemonic not in('call','jmp') and not ins.mnemonic.startswith('j'):
            for k in range(isz): m[ioff+k]=1
        out.append((raw,m)); used+=len(raw)
    return out
def regex(sk):
    p=b''
    for raw,m in sk:
        for b,w in zip(raw,m): p+= b'.' if w else re.escape(bytes([b]))
    return re.compile(p,re.S)
def find(rva,nb=64):
    sk=skel(A,rva,nb); 
    if len(sk)<4: return None,[]
    r=regex(sk); hits=[m.start() for m in r.finditer(B)]
    return sk,hits
if __name__=='__main__':
    import ast
    src=open('/tmp/m4/mod/Nioh3Training/src/port_table_gen.h').read()
    ent=[(int(a,16),int(b,16),c) for a,b,c in re.findall(r'\{0x([0-9A-F]+)u, 0x([0-9A-F]+)u\},\s*//\s*(.*)',src)]
    print(len(ent))
    res={}
    for o,n,note in ent:
        sk,h=find(n,64)
        if sk is None: res[n]=('short',[]); continue
        if len(h)!=1:
            sk,h=find(n,160)
        res[n]=('ok' if len(h)==1 else ('multi' if h else 'none'),h)
    import collections
    print(collections.Counter(v[0] for v in res.values()))
    import pickle; pickle.dump((ent,res),open('res.pkl','wb'))
    for n,(s,h) in res.items():
        if s!='ok': print(hex(n),s,[hex(x) for x in h[:4]])
