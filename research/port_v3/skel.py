import re,sys,json,capstone
from rd import OLD,NEW
cs=capstone.Cs(capstone.CS_ARCH_X86,capstone.CS_MODE_64); cs.detail=True
def skel(o,maxb=64,minins=6,mask_imm=True):
    data=OLD[o-0x1000:o-0x1000+160]
    pat=b''; n=0; tot=0
    for i in cs.disasm(data,o):
        enc=i.encoding if hasattr(i,'encoding') else None
        b=bytes(i.bytes); m=bytearray(b'\x01'*len(b))
        de=i.disp_offset; ds=i.disp_size
        if ds>=4 or any(op.type==capstone.x86.X86_OP_MEM and op.mem.base==capstone.x86.X86_REG_RIP for op in i.operands):
            for k in range(de,de+ds): m[k]=0
        if i.imm_size>=4 and mask_imm:
            for k in range(i.imm_offset,i.imm_offset+i.imm_size): m[k]=0
        if i.mnemonic in('call','jmp') and len(b)==5 or (i.mnemonic.startswith('j') and len(b)==6):
            for k in range(1 if len(b)==5 else 2,len(b)): m[k]=0
        for x,mm in zip(b,m): pat+= re.escape(bytes([x])) if mm else b'.'
        n+=1; tot+=len(b)
        if tot>=maxb and n>=minins: break
        if i.mnemonic in('ret',): break
    return re.compile(pat,re.S),n,tot
def search(o,maxb=64):
    r,n,tot=skel(o,maxb)
    hits=[m.start() for m in r.finditer(NEW,0x1000,0x3bed91b)]
    return hits,n,tot
if __name__=='__main__':
    for a in sys.argv[1:]:
        h,n,t=search(int(a,16)); print(a,n,'ins',t,'bytes ->',len(h),[hex(x) for x in h[:6]])
