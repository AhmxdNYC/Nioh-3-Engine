r"""gen_solo_spots.py - ai/solo_spots_gen.h: weak enemies of the open field who stand all alone: bait or an empty spot for an ambush (ai/solo.h).

    python3 gen_solo_spots.py <dir with the unpacked archive_03 files> <ai folder>      (after gen_ambush_zones.py and gen_spawn_seed.py)

One of them: an ordinary enemy (no quest, event, mission, base, crucible or hard-mode-only placement, no NPC, nobody on the never list), at most HP_MAX hit points in the character table, no other enemy of the
same placement table (= the same state of the map) within 25 m (a fight of ours keeps the groups round it without added enemies), not where ambush_zones_gen.h forbids an ambush (shrine, base, NPC, boss, lesser crucible) nor within 40 m of an arena, and level ground as far as the places around him tell (whatever the game
puts down within 15 m stands within 3 m of his height). The ground itself is tested in the game before anything happens there."""
import sys, os, re, math, struct, collections
import numpy as np
from scipy.spatial import cKDTree
A3, AI = sys.argv[1:3]; HP_MAX, ALONE, LEVEL, LEVEL_R = 1800, 2500, 300, 1500
rd = lambda n: open(os.path.join(AI, n), encoding='utf-8').read()
REG = [('Sengoku', 0x96, r'CH02_WORLD_SENGOKU|CH02_MAIN0[2-7]|S01_MAIN04|CH02_TOMATO|CH02_KOTARO'), ('Heian', 0xB1, r'CH02_WORLD_HEIAN|CH03_WORLD|CH03_HEI|HEI_|CH03_MAIN'), ('Edo', 0x35, r'CH08_WORLD|CH08_MAIN'),
       ('Bakumatsu', 0xE0, r'CH06_WORLD|CH06_BAKU|CH06_MAIN'), ('Shimabara', 0xEA, r'CH09_WORLD|CH09_MAIN')]
NOT = re.compile(r'SUNEKOSURI|CROW|NPC|COOP|NIGI|SORANAKI|SHOP|EVENT|CHIJIKO|DEAD|SUDAMA|SHIEI|QUEST|ZUTSU_MOB|GUARDIAN|HARD|_H$|RETRY|POWERUP|ONLINE|2nd|2ND|SMALL_?HELL|HELL|WB_|WAVE|BOSS|AREA|KYOTEN|KITAN|_EV|RARE|NAMED|TARGET|DUEL|MASTER|KODAMA|TOKO|TUTO')
NOENEMY = re.compile(r'SUNEKOSURI|CROW|NPC|COOP|NIGI|SORANAKI|SHOP|EVENT|CHIJIKO|DEAD|SUDAMA|SHIEI|QUEST0|ZUTSU_MOB|GUARDIAN|IEYASU|NAOTORA|HANZOU|HONDA|TADAKATSU|KUSANAGI_|_EV\d')   # as in gen_ambush_zones.py
ELSE = re.compile(r'PARALLEL|SHURA|KITAN|TUT|TEST|TRAINING|STORY|CSTORY|CH0[01457]_|DUEL_QUEST')
seed = rd('spawn_seed_gen.h'); T = {int(k): (n, int(h)) for k, n, h in ((m[1], m[2], m[3]) for m in re.finditer(r'\{(\d+), [012], "([^"]*)"[^}]*?(\d+)\}', seed[seed.index('kSdType['):seed.index('kSdTable[')]))}
f = [x for x in os.listdir(A3) if x.startswith('C4E1CBAE')][0]; b = open(os.path.join(A3, f), 'rb').read(); HP = {}
for i in range((len(b) - 8) // 924): r = 8 + 924 * i; HP.setdefault(struct.unpack_from('<I', b, r + 0x64)[0], struct.unpack_from('<I', b, r + 0x18)[0])
names = {int(k): n for k, n in re.findall(r'\{(\d+), [012], "([^"]*)"', seed)}
deny = {int(x) for x in re.findall(r'^\s*(\d+)u,', rd('deny_keys.h'), re.M)}; t = rd('spawndeny.h'); deny |= {int(x) for x in re.findall(r'(\d+)u', t[t.index('d[] = {'):t.index('};', t.index('d[] = {'))])}
en, th = [], []
for f in sorted(os.listdir(A3)):
    b = open(os.path.join(A3, f), 'rb').read()
    if len(b) < 176: continue
    n, = struct.unpack_from('<I', b, 4)
    if not 0 < n < 5000 or 8 + n * 312 > len(b): continue
    nm = [s.decode('latin1') for s in b[8 + n * 312:].split(b'\0') if s]
    if len(nm) != n: continue
    for i in range(n):
        r = b[8 + 312 * i:8 + 312 * i + 312]; x, y, z = struct.unpack_from('<3f', r, 0x40); w = r[0x98:0xA4]; pid, key = struct.unpack_from('<2I', r)
        if not (1500 < x < 390000 and 1500 < z < 390000 and abs(y) < 60000) or ELSE.match(nm[i]): continue
        m = [q for _, q, rx in REG if re.match(rx, nm[i])]
        if not m: continue
        th.append((m[0], x, y, z)); foe = bool(w[0] & 3) and w[4] != 0x20 and not w[7] & 0x10
        if foe and not (NOENEMY.search(nm[i]) and 'KYOTEN' not in nm[i]): en.append((m[0], pid, key, x, y, z, nm[i], w.hex(), f))
g = rd('ambush_zones_gen.h'); keep = [tuple(int(v, 0) for v in m.groups()) for m in re.finditer(r'\{(0x[0-9A-Fa-f]+|\d+), (\d+), (\d+), (\d+)\}', g[g.index('kAbKeep['):])]
ar = [(int(m[1], 16), float(m[2]), float(m[4]), max(float(m[6]), float(m[8]))) for m in re.finditer(r'\{0x([0-9A-F]+), (-?\d+), (-?\d+), (-?\d+), ([\d.-]+)f, (\d+), (\d+), (\d+)\}', rd('arena_zones_gen.h'))]
assert len(keep) > 50 and len(ar) > 100 and len(names) > 200 and len(deny) > 500, (len(keep), len(ar), len(names), len(deny))
out = []; why = collections.Counter()
for nm, w, _ in REG:
    E = [e for e in en if e[0] == w]; tr = cKDTree([(e[3], e[5]) for e in E]); H = np.array([(q[1], q[3], q[2]) for q in th if q[0] == w]); ht = cKDTree(H[:, :2])
    for e in E:
        _, pid, key, x, y, z, s, fl, tab = e; other = [E[j] for j in tr.query_ball_point((x, z), ALONE) if E[j] is not e and E[j][8] == tab]
        if other: why[nm, 'not alone'] += 1; continue
        if key in deny or key not in names: why[nm, 'type'] += 1; print('   type', nm, s, key, HP.get(key)); continue
        if HP.get(key, 9e9) > HP_MAX: why[nm, 'strong'] += 1; continue
        if NOT.search(re.sub(r'CH0\d_|WORLD_', '', s)): why[nm, 'name'] += 1; print('   name', nm, s, names[key]); continue
        if any(k[0] == w and math.hypot(k[1] * 10 - x, k[2] * 10 - z) < k[3] * 100 for k in keep): why[nm, 'shrine, base, NPC, boss, crucible'] += 1; continue
        if any(a[0] in (0, w) and math.hypot(a[1] - x, a[2] - z) < a[3] + 4000 for a in ar): why[nm, 'arena'] += 1; continue
        if any(abs(H[j][2] - y) > LEVEL for j in ht.query_ball_point((x, z), LEVEL_R)): why[nm, 'uneven'] += 1; continue
        why[nm, 'OK'] += 1; out.append((w, pid, key, x, y, z, s))
for k, v in sorted(why.items()): print(k, v)
for o in out: print('%-9X %d %-20s %4d HP  %s  %.0f %.0f %.0f' % (o[0], o[1], names[o[2]], HP[o[2]], o[6], o[3], o[4], o[5]))
assert len({o[1] for o in out}) == len(out); out.sort(key=lambda o: ([r[1] for r in REG].index(o[0]), o[1]))
h = '// solo_spots_gen.h - generated by tools/gen_solo_spots.py: weak enemies of the open field who stand all alone. Do not edit.\n#pragma once\n#include <stdint.h>\n#define SO_NS %d\n// map (CurWorld), placement (= the low part of his handle), his type, his place\n' % len(out)
h += 'typedef struct { uint16_t map; uint32_t pid, key; int32_t x, y, z; } SoSpot;\nstatic const SoSpot kSoSpot[SO_NS] = {\n' + ''.join('    {0x%X, %d, %d, %d, %d, %d},   // %s, %s\n' % (o[0], o[1], o[2], round(o[3]), round(o[4]), round(o[5]), names[o[2]], o[6]) for o in out) + '};\n'
open(os.path.join(AI, 'solo_spots_gen.h'), 'w', encoding='utf-8', newline='\n').write(h)
