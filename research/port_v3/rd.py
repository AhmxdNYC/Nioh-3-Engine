import sys,re,collections,capstone,mmap
def load(p,base):
    f=open(p,'rb'); return mmap.mmap(f.fileno(),0,access=mmap.ACCESS_READ)
OLD=load('/mnt/user-data/uploads/Nioh3/Nioh3_text_dump.bin',0)
NEW=load('/mnt/user-data/uploads/Nioh3/Nioh3_v6B1FC343_image.bin',0)
cs=capstone.Cs(capstone.CS_ARCH_X86,capstone.CS_MODE_64)
def scan(M,off,lo,hi,disp):
    pat=re.compile(rb'[\x80-\x8f\x40-\x4f]?.{0,2}'+re.escape(disp.to_bytes(4,'little')),re.S)
    out=collections.Counter(); ex=[]
    b=disp.to_bytes(4,'little')
    pos=lo
    while True:
        pos=M.find(b,pos,hi)
        if pos<0: break
        st=pos-3
        for back in range(2,8):
            s=pos-back
            ins=list(cs.disasm(M[s:s+16],s+off))
            if ins and ins[0].address==s+off and ins[0].size>=back+4 and hex(disp) in ins[0].op_str:
                i=ins[0]; nxt=list(cs.disasm(M[s+i.size:s+i.size+8],s+off+i.size))
                key=(i.mnemonic,i.op_str.split(',')[-1].strip() if i.mnemonic in('cmp','test') else '', nxt[0].mnemonic if nxt and nxt[0].mnemonic.startswith('j') else '')
                out[key]+=1; break
        pos+=1
    return out
if __name__=='__main__':
    which=sys.argv[1]; disp=int(sys.argv[2],16)
    if which=='old': r=scan(OLD,0x1000,0,len(OLD),disp)
    else: r=scan(NEW,0,0x1000,0x3bed91b,disp)
    for k,v in r.most_common(25): print(v,k)
