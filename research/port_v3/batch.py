import sys
from al import *
def run(addrs,k=7):
    for o in addrs:
        r=align(o)
        if not r: print('%x: NO MATCH'%o); continue
        m,pairs=r
        first=[(a,b) for a,b in pairs if a.address>=o][:k]
        na=first[0][1].address if first and first[0][0].address==o else None
        print('%x -> fn %x  entry %s  score %.2f margin %.2f oldlen %d'%(o,m['fn'],hex(na) if na else '??',m['score'],m['margin'],old_fn(o)[1]-o))
        for a,b in first[:k]:
            print('     %-5s %-30s | %-5s %s'%(a.mnemonic,a.op_str[:30],b.mnemonic,b.op_str[:40]))
if __name__=='__main__':
    run([int(x,16) for x in sys.argv[1:]],6)
