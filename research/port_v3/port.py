import re,sys,json,glob,struct
from capstone import *
from capstone.x86 import *
NEW=open('/mnt/user-data/uploads/Nioh3/Nioh3_v6B1FC343_image.bin','rb').read()
OLD=open('/mnt/user-data/uploads/Nioh3/Nioh3_text_dump.bin','rb').read()   # old rva = off+0x1000
OLDTEXT_END=0x1000+len(OLD)
NEWTEXT_END=0x3bed91b
md=Cs(CS_ARCH_X86,CS_MODE_64); md.detail=True
def oldb(rva,n): return OLD[rva-0x1000:rva-0x1000+n]
def mask(rva,n):
    code=oldb(rva,n+16); m=[1]*len(code); ok=0
    for ins in md.disasm(code,0x140000000+rva):
        o=ins.address-0x140000000-rva
        if o>=n: break
        if ins.disp_offset and ins.disp_size==4 and any(op.type==X86_OP_MEM and op.mem.base==X86_REG_RIP for op in ins.operands):
            for k in range(ins.disp_offset,ins.disp_offset+4): m[o+k]=0
        elif (ins.mnemonic in('call','jmp') and ins.size==5) or (ins.mnemonic.startswith('j') and ins.size==6):
            for k in range(ins.size-4,ins.size): m[o+k]=0
        ok=o+ins.size
    return code[:ok],m[:ok]
def search(pat,m,lo=0x10000,hi=NEWTEXT_END):
    rx=b''.join(re.escape(bytes([b])) if k else b'.' for b,k in zip(pat,m))
    r=re.compile(rx,re.S)
    out=[];pos=lo
    while len(out)<3:
        x=r.search(NEW,pos,hi)
        if not x: break
        out.append(x.start()); pos=x.start()+1
    return out
def port(rva):
    if rva<0x10000 or rva>=OLDTEXT_END: return None,'out of dump'
    for n in (200,128,80,56,40,28):
        pat,m=mask(rva,n)
        if sum(m)<14: continue
        r=search(pat,m)
        if len(r)==1: return r[0],'n%d'%n
    return None,'none/ambig'
if __name__=='__main__':
    rv=json.load(open('/tmp/m3/mod/Nioh3Training/rvas.json'))['rvas']
    vals=sorted({int(e['rva'],16) for e in rv})
    ok=0;res={}
    for v in vals:
        r,why=port(v); res[v]=(r,why)
        if r is not None: ok+=1
    print(len(vals),ok)
    json.dump({hex(k):[hex(v[0]) if v[0] else None,v[1]] for k,v in res.items()},open('/tmp/re/port_rvas.json','w'),indent=0)
