import sys,struct
d=open(sys.argv[1],'rb').read()
def cstr(b,o):
    e=b.index(b'\0',o); return b[o:e].decode('latin1')
def rdef(s):
    n=struct.unpack_from('<I',d,s+28)[0]; offs=struct.unpack_from('<%dI'%n,d,s+32)
    for o in offs:
        if d[s+o:s+o+4]==b'RDEF':
            b=d[s+o+8:s+o+8+struct.unpack_from('<I',d,s+o+4)[0]]; break
    ncb,cbo,nrb,rbo=struct.unpack_from('<IIII',b,0)
    out=[]
    for i in range(nrb):
        no,typ,ret,dim,ns,bp,bc,fl=struct.unpack_from('<8I',b,rbo+i*32)
        out.append('res %s type%d slot%d'%(cstr(b,no),typ,bp))
    def tdesc(to,ind):
        cls,typ,rows,cols,elems,members,moff=struct.unpack_from('<HHHHHHI',b,to)
        r=[]
        for m in range(members):
            mn,mt,mo=struct.unpack_from('<III',b,moff+m*12)
            r.append(' '*ind+'%s @%d (r%d c%d)'%(cstr(b,mn),mo,*struct.unpack_from('<HH',b,mt+4)))
            r+=tdesc(mt,ind+2)
        return r
    for i in range(ncb):
        no,nv,vo,sz,fl,ty=struct.unpack_from('<6I',b,cbo+i*24)
        out.append('cb %s size%d type%d'%(cstr(b,no),sz,ty))
        for v in range(nv):
            vn,vo2,vs,vf,vt,dv=struct.unpack_from('<6I',b,vo+v*(40 if True else 24))[:6]
            out.append('  var %s @%d size%d'%(cstr(b,vn),vo2,vs))
            out+=tdesc(vt,6)
    return out
for a in sys.argv[2:]:
    print('====',a); print('\n'.join(rdef(int(a,16))[:120]))
