# gen_burst_acts.py - the burst attacks of every move file (the red ones a Burst Break answers) -> ai/burst_acts_gen.h (data of ai/burst.h).
# usage: python3 gen_burst_acts.py <dir with the unpacked archive_01 files> <ai folder>
# A move file: 4 dwords (+4 = offset of the act list, +12 = offset of the act rows), u16 number of rows at act list + 4, rows of 0x150 bytes: +4 flags (0x2000 = burst attack), +0xC act id.
import sys, os, re, struct
A1, AI = sys.argv[1:3]; t = open(os.path.join(AI, 'reactions_data_gen.h'), encoding='utf-8').read(); i = t.index('kRxFileKey['); key = [int(x, 16) for x in re.findall(r'0x([0-9A-F]{8})', t[i:t.index('};', i)])]
have = {int(f[:8], 16): f for f in os.listdir(A1) if re.match(r'[0-9A-F]{8}', f)}; out = []; files = 0
for n, k in enumerate(key):
    if k not in have: continue
    b = open(os.path.join(A1, have[k]), 'rb').read(); _, h, _, rows = struct.unpack_from('<4I', b, 0); q = []
    for r in range(struct.unpack_from('<H', b, h + 4)[0]):
        o = rows + r * 0x150
        if struct.unpack_from('<H', b, o + 4)[0] & 0x2000: q.append(n << 16 | struct.unpack_from('<H', b, o + 0xC)[0])
    files += bool(q); out += q
out = sorted(set(out))
with open(os.path.join(AI, 'burst_acts_gen.h'), 'w', encoding='utf-8', newline='\n') as o:
    o.write('// made by tools/gen_burst_acts.py: the burst attacks (red, unblockable, a Burst Break answers them), number of the move file (kRxFileKey) << 16 | act, sorted\n#pragma once\n#define BU_N %d\nstatic const uint32_t kBuAct[BU_N] = {\n' % len(out))
    for i in range(0, len(out), 12): o.write('    ' + ', '.join('0x%Xu' % x for x in out[i:i + 12]) + ',\n')
    o.write('};\n')
print(len(out), 'burst attacks in', files, 'of', len(key), 'move files')
