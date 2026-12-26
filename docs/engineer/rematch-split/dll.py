"""One-time comparison of the built Nioh3BossRematch.asi and its object files before and after rematch.cpp was split.
    py -I docs/engineer/rematch-split/dll.py <folder with the old .asi and rematch.obj> <new .asi> <folder of the new .obj files>
Texts: every string in the DLL (log and menu lines, site names, byte patterns, ini keys), old against new. Functions: the code size of each."""
import re
import struct
import sys
from collections import Counter
from pathlib import Path


def strings(path):
    d = Path(path).read_bytes()
    a = [m[0].decode() for m in re.finditer(rb'[\x20-\x7e]{5,}(?=\0)', d)]
    w = [m[0].decode('utf-16le') for m in re.finditer(rb'(?:[\x20-\x7e]\0){4,}(?=\0\0)', d)]
    return Counter(a), Counter(w)


def functions(obj):
    """{name: size} of the code sections; one per function (/Gy)"""
    d = Path(obj).read_bytes()
    _, nsec, _, symoff, nsym, opt, _ = struct.unpack_from('<HHIIIHH', d)
    strtab = symoff + nsym * 18
    sec = {}
    for i in range(nsec):
        o = 20 + opt + i * 40
        name = d[o:o + 8].rstrip(b'\0').decode()
        sec[i + 1] = (name, struct.unpack_from('<I', d, o + 16)[0])
    out, i = Counter(), 0
    while i < nsym:
        o = symoff + i * 18
        z, off = struct.unpack_from('<II', d, o)
        name = d[strtab + off:d.index(b'\0', strtab + off)].decode() if z == 0 else d[o:o + 8].rstrip(b'\0').decode()
        value, s, typ, _, aux = struct.unpack_from('<IhHBB', d, o + 8)
        if s in sec and sec[s][0].startswith('.text') and typ == 0x20 and value == 0 and 'rematch@addon' in name:
            m = re.match(r'\?+(\w+)@', name)
            if m:
                out[m[1]] += sec[s][1]
        i += 1 + aux
    return out


old, new, objs = sys.argv[1:4]
(oa, ow), (na, nw) = strings(old + '/Nioh3BossRematch.asi'), strings(new)
print('DLL: %d -> %d bytes' % (Path(old + '/Nioh3BossRematch.asi').stat().st_size, Path(new).stat().st_size))
print('texts: %d + %d wide -> %d + %d wide' % (len(oa), len(ow), len(na), len(nw)))
print('gone:', sorted(set(oa) - set(na)) + sorted(set(ow) - set(nw)))
print('new:', sorted(set(na) - set(oa)) + sorted(set(nw) - set(ow)))
f0, f1 = functions(old + '/rematch.obj'), Counter()
for p in [Path(objs) / 'rematch.obj', *sorted(Path(objs).glob('rm_*.obj'))]:
    f1 += functions(p)
same = [n for n in f0 if f1.get(n) == f0[n]]
print('functions with own code: %d -> %d; same size: %d; bytes in all: %d -> %d' % (len(f0), len(f1), len(same), sum(f0.values()), sum(f1.values())))
print('only before (now inlined or the other way round):', ' '.join(sorted(set(f0) - set(f1))))
print('only after:', ' '.join(sorted(set(f1) - set(f0))))
print('other size:')
for n in sorted(f0, key=lambda n: -abs(f1.get(n, f0[n]) - f0[n])):
    if n in f1 and f1[n] != f0[n]:
        print('  %-28s %6d -> %6d' % (n, f0[n], f1[n]))
