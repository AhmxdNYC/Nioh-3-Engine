from collections import defaultdict
import re,pickle,bisect
from port import *
def starts(buf,base,end):
    # function starts: 16-aligned offset preceded by >=1 CC byte (or 90) and not CC itself
    out=[]
    for m in re.finditer(rb'\xcc+(?=[^\xcc])',buf):
        s=m.end()
        if s%16==0 and s<end: out.append(s)
    return out
def key(buf,off,n=24):
    code=bytes(buf[off:off+n+16]); out=bytearray(code[:n]); 
    for ins in md.disasm(code,0):
        if ins.address>=n: break
        if ins.disp_offset and ins.disp_size==4 and any(op.type==X86_OP_MEM and op.mem.base==X86_REG_RIP for op in ins.operands):
            for k in range(ins.disp_offset,ins.disp_offset+4):
                if ins.address+k<n: out[ins.address+k]=0
        elif (ins.mnemonic in('call','jmp') and ins.size==5) or (ins.mnemonic.startswith('j') and ins.size==6):
            for k in range(ins.size-4,ins.size):
                if ins.address+k<n: out[ins.address+k]=0
    return bytes(out)
def build(n):
    os_=[s+0x1000 for s in starts(OLD,0,len(OLD))]
    ns_=[s for s in starts(NEW[:NEWTEXT_END],0,NEWTEXT_END) if s>=0x10000]
    kn=defaultdict(list); ko=defaultdict(list)
    for s in ns_: kn[key(NEW,s,n)].append(s)
    for s in os_: ko[key(OLD,s-0x1000,n)].append(s)
    amap={}
    for k,v in ko.items():
        if len(v)==1 and len(kn.get(k,[]))==1 and sum(1 for b in k if b)>10: amap[v[0]]=kn[k][0]
    return os_,ns_,amap
if __name__=='__main__':
    os_,ns_,amap=build(40)
    print(len(os_),len(amap))
    pickle.dump((os_,ns_,amap),open('/tmp/re/amap40.pkl','wb'))
