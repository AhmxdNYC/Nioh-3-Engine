import sys,zlib,re
b=open(sys.argv[1],'rb').read(); out=[]; i=0
for m in re.finditer(rb'\x78[\x01\x5e\x9c\xda]',b):
    if m.start()<i: continue
    try:
        d=zlib.decompressobj(); x=d.decompress(b[m.start():])
        if len(x)>64: out.append(x); i=len(b)-len(d.unused_data)
    except Exception: pass
open(sys.argv[2],'wb').write(b''.join(out))
