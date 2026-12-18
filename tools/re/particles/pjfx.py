import sys,struct,re,collections
pj=open(sys.argv[1],'rb').read()
fxdig=set()
for path in sys.argv[2:]:
    x=open(path,'rb').read()
    for m in re.finditer(b'DXBC',x):
        fxdig.add(x[m.start()+4:m.start()+20])
print('fx digests',len(fxdig))
off=48; recs=[]; shaders={}
while off+16<=len(pj):
    tag,ln=struct.unpack_from('<II',pj,off)
    body=pj[off+16:off+16+ln]
    if tag==0x314F5350: recs.append(body)
    elif tag==0x52444853: shaders[body[:16]]=body[16:]
    elif tag==0x47495352: pass
    else: break
    off+=16+ln
print('recs',len(recs),'shaders',len(shaders))
B={1:'0',2:'1',3:'SC',4:'ISC',5:'SA',6:'ISA',7:'DA',8:'IDA',9:'DC',10:'IDC',11:'SAS',14:'BF',15:'IBF'}
stats=collections.Counter(); rows=[]
for r in recs:
    kind,_,nsh,hil,fsz,rsoff,_z=struct.unpack_from('<BBBBIII',r,0)
    if kind!=1: continue
    fixed=r[32:32+fsz]; p=32+fsz; refs={}
    for i in range(nsh):
        o,l=struct.unpack_from('<II',r,p); k=r[p+8:p+24]; refs[o]=k; p+=24
    ps=refs.get(24); vs=refs.get(8)
    isfx = (ps in fxdig) or (vs in fxdig)
    rt0=struct.unpack_from('<10I',fixed,128)
    de,dw,df=struct.unpack_from('<III',fixed,496)
    nrt=struct.unpack_from('<I',fixed,576)[0]; fmts=struct.unpack_from('<8I',fixed,580)[:max(nrt,1)]
    blend = 'opaque' if not rt0[0] else '%s/%s op%d'%(B.get(rt0[2],rt0[2]),B.get(rt0[3],rt0[3]),rt0[4])
    stats[(isfx,blend,'D%d W%d'%(de,dw),nrt,fmts[0])]+=1
for k,v in sorted(stats.items(),key=lambda kv:(-kv[0][0],-kv[1]))[:60]: print(v,k)
