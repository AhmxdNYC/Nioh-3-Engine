import re,pickle,sys,numpy as np,zlib,bisect
from capstone import *
OLD=open('/mnt/user-data/uploads/Nioh3/Nioh3_text_dump.bin','rb').read()
NEW=open('/mnt/user-data/uploads/Nioh3/Nioh3_v6B1FC343_image.bin','rb').read()
os_,ns_,amap=pickle.load(open('/tmp/re/amap40.pkl','rb'))
md=Cs(CS_ARCH_X86,CS_MODE_64); md.detail=False
hexre=re.compile(r'0x[0-9a-f]+')
regre=re.compile(r'\b(r(?:ax|bx|cx|dx|si|di|bp|sp|8|9|1[0-5])[dwb]?|e(?:ax|bx|cx|dx|si|di|bp|sp)|[abcd][xlh]|[sd]il?|[sb]pl?|xmm\d+|ymm\d+)\b')
def norm(m,o):
    o=regre.sub('R',o)
    if m in('call','jmp') or (m[0]=='j'): return m+(' R' if o.startswith('r') else ' X' if o.startswith('0x') else ' '+o)
    o=re.sub(r'\[[^\]]*\]',lambda mo: hexre.sub('D',mo.group()),o)
    def f(mo):
        v=int(mo.group(),16); return mo.group() if v<0x10000 else 'X'
    return m+' '+hexre.sub(f,o)
G=3
def fgrams(code):
    toks=[norm(i.mnemonic,i.op_str) for i in md.disasm(code,0)]
    return [zlib.crc32('|'.join(toks[k:k+G]).encode())|(zlib.crc32(('|'.join(toks[k:k+G])+'#').encode())<<32) for k in range(len(toks)-G+1)]
if __name__=='__main__':
    H=[];F=[]
    for fi,s in enumerate(ns_):
        e=ns_[fi+1] if fi+1<len(ns_) else 0x3bed91b
        e=min(e,s+0x6000)
        g=fgrams(NEW[s:e]); H.extend(g); F.extend([fi]*len(g))
        if fi%20000==0: print(fi,len(H),flush=True)
    H=np.array(H,dtype=np.uint64);F=np.array(F,dtype=np.int32)
    o=np.argsort(H,kind='stable');np.save('/tmp/re/gH3.npy',H[o]);np.save('/tmp/re/gF3.npy',F[o])
    print('done',len(H))
