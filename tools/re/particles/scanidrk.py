import sys,zlib,re,os,glob,collections
D=sys.argv[1]; keys=[k.encode() for k in sys.argv[2:]]
def data(b):
    out=[]; i=0
    for m in re.finditer(rb'\x78[\x01\x5e\x9c\xda]',b):
        if m.start()<i: continue
        try:
            d=zlib.decompressobj(); x=d.decompress(b[m.start():])
            if len(x)>64: out.append(x); i=len(b)-len(d.unused_data)
        except Exception: pass
    return b''.join(out)
hits=collections.defaultdict(list)
for f in sorted(glob.glob(os.path.join(D,'*.file'))):
    x=data(open(f,'rb').read())
    for k in keys:
        if k in x: hits[k].append(os.path.basename(f))
for k in keys: print(k.decode(), len(hits[k]), hits[k][:8])
