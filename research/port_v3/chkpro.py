import re,glob,json,sys
from rd import NEW
import port_map
def curmap():
    import importlib; importlib.reload(port_map)
    return {o:n for o,n,_ in port_map.MAP}
extra=json.load(open('add2.json')); 
mp=curmap()
for k,(n,t) in extra.items(): mp[int(k,16)]=n
src={}
for f in glob.glob('/tmp/m3/mod/Nioh3Training/src/*.[ch]'): src[f]=open(f,errors='ignore').read()
alltext='\n'.join(src.values())
def arr(name):
    m=re.search(r'\b'+re.escape(name)+r'\s*\[[^\]]*\]\s*=\s*\{([^}]*)\}',alltext)
    if m: return bytes(int(x,16) for x in re.findall(r'0x([0-9A-Fa-f]{1,2})',m.group(1)))
    m=re.search(r'\b'+re.escape(name)+r'\s*\[[^\]]*\]\s*=\s*"((?:[^"\\]|\\.)*)"',alltext)
    if m: return lit(m.group(1))
def lit(s): 
    out=bytearray(); i=0
    while i<len(s):
        if s[i:i+2]=='\\x': out.append(int(s[i+2:i+4],16)); i+=4
        else: out.append(ord(s[i])); i+=1
    return bytes(out)
res=[]
for f,t in src.items():
    for m in re.finditer(r'memcmp\(\s*\(?(?:void\s*\*|const\s+uint8_t\s*\*)?\)?\s*\(?B \+ Grva\((0x[0-9A-Fa-f]+)\)\)?\s*,\s*("(?:[^"\\]|\\.)*"|[A-Za-z_]\w*)\s*,\s*(\d+|sizeof [\w]+)',t):
        rva=int(m.group(1),16); a=m.group(2); 
        b=lit(a[1:-1]) if a.startswith('"') else arr(a)
        n=mp.get(rva)
        if b is None: res.append((f.split('/')[-1],hex(rva),'?bytes',a)); continue
        if n is None: res.append((f.split('/')[-1],hex(rva),'UNMAPPED',len(b))); continue
        got=NEW[n:n+len(b)]
        st='MATCH' if got==b else 'DIFF'
        res.append((f.split('/')[-1],hex(rva),hex(n),st,b.hex()[:40],got.hex()[:40]))
for r in sorted(set(res)): print(*r)
