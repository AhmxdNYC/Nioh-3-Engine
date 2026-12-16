import pickle,bisect,json,re,glob,numpy as np,collections,zlib
from gram3 import *
GH=np.load('/tmp/re/gH3.npy');GF=np.load('/tmp/re/gF3.npy')
OLDEND=0x1000+len(OLD)
def old_fn(v):
    i=bisect.bisect_right(os_,v)-1; return os_[i], (os_[i+1] if i+1<len(os_) else OLDEND)
def new_fn(c):
    i=bisect.bisect_right(ns_,c)-1; return ns_[i], (ns_[i+1] if i+1<len(ns_) else 0x3bed91b)
def insns(buf,base,s,e,limit=0x6000):
    return list(md.disasm(bytes(buf[s-base:min(e,s+limit)-base]),s))
def gramlist(ins):
    toks=[norm(i.mnemonic,i.op_str) for i in ins]
    return [zlib.crc32('|'.join(toks[k:k+G]).encode())|(zlib.crc32(('|'.join(toks[k:k+G])+'#').encode())<<32) for k in range(len(toks)-G+1)]
cache={}
def match_function(os,oe):
    ins=insns(OLD,0x1000,os,oe); g=gramlist(ins)
    if len(g)<3: return None
    arr=np.array(g,dtype=np.uint64)
    lo=np.searchsorted(GH,arr,'left'); hi=np.searchsorted(GH,arr,'right')
    cnt=hi-lo
    score=collections.Counter()
    for a,b,c in zip(lo,hi,cnt):
        if 0<c<=40:
            for f in set(GF[a:b].tolist()): score[f]+=1.0/c
    if not score: return None
    import difflib
    otok=[norm(i.mnemonic,i.op_str) for i in ins]
    cands=[]
    for f,sc in score.most_common(6):
        s0=int(ns_[f]); e0=ns_[f+1] if f+1<len(ns_) else 0x3bed91b
        nin=insns(NEW,0,s0,e0); ntok=[norm(i.mnemonic,i.op_str) for i in nin]
        r=difflib.SequenceMatcher(None,otok,ntok,autojunk=False).ratio() if len(otok)*len(ntok)<4e6 else 0
        cands.append((r,s0,sc))
    cands.sort(reverse=True)
    r1=cands[0]; r2=cands[1][0] if len(cands)>1 else 0
    return dict(fn=r1[1],score=r1[0],margin=r1[0]-r2,ng=len(g),ins=ins)
def map_target(v,m):
    ins=m['ins']; ns=m['fn']; ne=ns_[bisect.bisect_left(ns_,ns)+1] if ns!=ns_[-1] else 0x3bed91b
    nins=insns(NEW,0,ns,ne)
    og=gramlist(ins); ng=gramlist(nins)
    idx_new=collections.defaultdict(list)
    for k,h in enumerate(ng): idx_new[h].append(k)
    pairs=[(k,idx_new[h][0]) for k,h in enumerate(og) if len(idx_new.get(h,[]))==1 and og.count(h)==1]
    ti=next((k for k,i in enumerate(ins) if i.address<=v<i.address+i.size),None)
    if ti is None or not pairs: return None
    # nearest pair
    k,n=min(pairs,key=lambda p:abs(p[0]-ti))
    nt=n+(ti-k)
    if 0<=nt<len(nins) and abs(nt-ti)<400:
        # check mnemonic agrees
        return nins[nt].address, ins[ti].mnemonic==nins[nt].mnemonic
    return None
if __name__=='__main__':
    p=json.load(open('/tmp/re/port4.json'))
    out={};fmatch={}
    for k in p:
        v=int(k,16)
        if v<0x10000 or v>=0x3bef000 or v>=OLDEND: continue
        os,oe=old_fn(v)
        if os not in fmatch: fmatch[os]=match_function(os,oe)
        m=fmatch[os]
        if not m: out[k]=None; continue
        t=map_target(v,m)
        out[k]=dict(fn_old=hex(os),fn_new=hex(m['fn']),score=round(m['score'],2),margin=round(m['margin'],2),new=hex(t[0]) if t else None,mn=t[1] if t else None,ng=m['ng'])
    json.dump(out,open('/tmp/re/match4.json','w'),indent=0)
    c=collections.Counter()
    for k,r in out.items():
        if not r: c['nomatch']+=1
        elif r['score']>=.6 and r['margin']>=.3 and r['new']: c['good']+=1
        elif r['new']: c['weak']+=1
        else: c['nooffset']+=1
    print(c)
