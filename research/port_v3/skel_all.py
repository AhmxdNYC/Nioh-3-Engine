import json,re
from skel import *
m4=json.load(open('match4.json'))
res={}
import sys
codes=sorted(int(k,16) for k in m4)
for o in codes:
    out=None
    for mb in (64,96,140):
        try:
            h,n,t=search(o,mb)
        except Exception as e:
            h,n,t=[],0,0
        out=(mb,n,t,h)
        if len(h)==1: break
        if len(h)==0 and mb==64:  # try shorter
            pass
    res[hex(o)]={'maxb':out[0],'ins':out[1],'bytes':out[2],'hits':[hex(x) for x in out[3][:8]],'nh':len(out[3])}
json.dump(res,open('skel_all.json','w'))
import collections
c=collections.Counter(min(v['nh'],3) for v in res.values()); print(c)
