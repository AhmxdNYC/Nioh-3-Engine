r"""gen_jailer_swap.py - ai/jailer_gen.h: who stands where the game puts a Jailer Oni (user 2026-12-28: he is everywhere; "remove jailer onis from all locations EXCEPT for greater crucibles .. replaced with either an
equivalent lesser yokai (make sure it's no the same one and still thematically relevant)").

    python3 gen_jailer_swap.py <dir with the unpacked archive_03 files> <ai folder>      (after gen_spawn_seed.py: names, base HP and what may be added come from its table)

One row per placement: its id, the Jailer Oni the game names there, who takes his place, and his start action when the new one has none like it. He keeps the id, the place, the wave, the base and the realm of the placement, so counts,
conquests, waves and quests do not notice. In the story's Crucibles (the dungeons) 103 of the 158 you can meet make room, each chosen by hand: jailer_crucibles.tsv beside this file (user 2026-12-30). Left as they are: the other 55, 33 more that only online Expeditions have, Edo Castle of the first and the later mission, the training room. Who comes: a yokai of about the same strength that the game itself puts into the same
mission table, else into another one of the same map, else any of the base game; the oni, the dead and the fiery ones first, the ones that stand everywhere last, and not one who stands within 30 m already."""
import sys, os, re, struct, math, collections, hashlib
A3, AI = sys.argv[1:3]
t = open(os.path.join(AI, 'spawn_seed_gen.h'), encoding='utf-8').read()
def block(name): i = t.index(name); i = t.index('{', t.index('=', i)); return t[i:t.index('\n};', i)]
NAMES = re.findall(r'"([^"]*)"', block('kPlName[PL_NNAME]')); T = {}
for m in re.finditer(r'\{(\d+),(\d+),(\d+),(\d+),(\d+),(\d+)\}', block('kPlType[PL_NTYPE]')): k, hp, n, cls, hum, fl = map(int, m.groups()); T[k] = (hp, NAMES[n], cls, hum, fl)
FAM = [int(x, 16) for x in re.findall(r'0x([0-9A-F]+),   //', block('kPlFam[PL_NNAME]'))]; fam = dict(zip(NAMES, FAM)); FN = re.findall(r'"([^"]*)"', re.search(r'kPlFamName\[PL_NFAM\] = \{([^}]*)\}', t)[1]); NEAR = sum(1 << FN.index(f) for f in ('Undead', 'Fire', 'Oni'))
# the dungeons of the story missions that are Crucibles, by the first name of the table; and the castle of the first and last mission, the training room, the test room
KEEP = re.compile(r'CH02_MAIN02_HAMAMATSU|S01_MAIN04_MIKATA|CH03_MAIN05_DAIDAIRI|CH06_MAIN04_HONNOJI|CH06_MAIN05_GOSHO|CH07_MAIN01|CH05_MAIN01|CH01_MAIN01|CH08_MAIN03_DOKANYAMA|CH09_WORLD_MAIN06|CH09_MAIN06|TRAINING|TEST_')
NOT = {'Jailer Oni', 'Grudge Spirit', 'Itsumade', 'Karasu Tengu', 'Flying Bolt', 'Crucible Wasp', 'Mermaid', 'Wild Dog', 'Gaki Chief', 'Biwa Boku-boku', 'Nurikabe', 'Bakegani', 'Nure-onna', 'Lesser Umi-bozu', 'Tsurara-onna', 'Snowclops', 'Yamainu', 'Doronyudo', 'Konaki-Jiji'}   # flyers, animals, water and snow, giants, one who only waits for you
MAP = [('CH09', 5), ('CH08', 4), ('CH06', 3), ('CH03|HEI|CH02_WORLD_HEIAN', 2), ('CH02|S01', 1)]
def cls(hp): return 0 if hp < 1000 else 1 if hp < 2500 else 2
BAND = [(450, 1300), (1200, 2500), (2300, 4600)]
rows = []; WV = {}   # WV: the wave of a wave fight a placement belongs to
for x in sorted(os.listdir(A3)):
    b = open(os.path.join(A3, x), 'rb').read()
    if len(b) < 320: continue
    n, = struct.unpack_from('<I', b, 4)
    if not 0 < n < 5000 or 8 + n * 312 > len(b): continue
    nm = [s.decode('latin1') for s in b[8 + n * 312:].split(b'\0') if s]
    if len(nm) != n or sum(struct.unpack_from('<I', b, 8 + 312 * i + 4)[0] in T for i in range(n)) < .3 * n: continue
    top = collections.Counter('_'.join(s.split('_')[:3]) for s in nm).most_common(1)[0][0]
    for i in range(n): r = 8 + 312 * i; pid, k = struct.unpack_from('<II', b, r); WV[pid] = struct.unpack_from('<2H', b, r + 0x1A); rows.append((x[:8], pid, k, struct.unpack_from('<3f', b, r + 0x40), struct.unpack_from('<I', b, r + 0x64)[0], nm[i], next((m for p, m in MAP if re.match(p, top)), 0)))
jail = {k for k, v in T.items() if v[1] == 'Jailer Oni'} | set()
twin = {}   # a crucible has every wave twice (the second set for whoever comes back): the same one stands there both times
acts = collections.defaultdict(set); per = collections.defaultdict(collections.Counter); pm = collections.defaultdict(collections.Counter); al = collections.Counter()
for f, pid, k, p, a, s, m in rows:
    if k in T: acts[k].add(a); per[f][k] += 1; pm[m][k] += 1; al[T[k][1]] += 1
HAND = {int(x.split('\t')[0]): x.split('\t')[1] for x in open(os.path.join(os.path.dirname(os.path.abspath(__file__)), 'jailer_crucibles.tsv'), encoding='utf-8') if x[0].isdigit()}
def hand(f, k, name):   # that enemy, about as strong; one of a DLC only where the game's table has him itself
    return min((abs(math.log(v[0] / T[k][0])), -per[f][q], q) for q, v in T.items() if v[1] == name and not v[3] and v[4] & 1 and (not v[4] & 16 or per[f][q]))[2]
ok = lambda k: k in T and T[k][3] == 0 and T[k][4] & 1 and T[k][1] not in NOT
out = []; done = collections.defaultdict(list); src = collections.Counter(); who = collections.Counter(); kept = collections.Counter()
for f, pid, k, p, a, s, m in sorted(rows, key=lambda r: r[1]):
    if k not in jail: continue
    if pid in HAND: q = hand(f, k, HAND.pop(pid)); who[T[q][1]] += 1; out.append((pid, k, q, a if a in (0, 588) or a in acts[q] else 0, a, s)); continue
    if KEEP.search(s): kept[KEEP.search(s)[0]] += 1; continue
    tw = WV[pid][0] and (f, WV[pid], cls(T[k][0]), round(p[0] / 100), round(p[2] / 100))
    if tw in twin: q = twin[tw]; done[f].append((p, T[q][1])); who[T[q][1]] += 1; out.append((pid, k, q, a if a in (0, 588) or a in acts[q] else 0, a, s)); continue
    lo, hi = BAND[cls(T[k][0])]; near = {T[r[2]][1] for r in rows if r[0] == f and r[2] in T and r[2] not in jail and math.dist(r[3], p) < 3000} | {n for q, n in done[f] if math.dist(q, p) < 3000}
    for lvl, pool in enumerate((per[f], pm[m], None)):
        c = [q for q in (pool if pool is not None else T) if ok(q) and lo <= T[q][0] <= hi and (pool is not None or not T[q][4] & 16) and (m in (4, 5) or not T[q][4] & 16)]
        names = {T[q][1] for q in c}
        if len(names - near) >= (3 if lvl < 2 else 1): break
    free = [q for q in c if T[q][1] not in near] or c
    w = []
    for q in free: n = T[q][1]; same = sum(T[z][1] == n for z in free); w.append((3 if fam[n] & NEAR else 1) * 100000 // (30 + al[n]) // same + 1)
    h = int.from_bytes(hashlib.sha256(b'jailer%d' % pid).digest()[:8], 'little') % sum(w); i = 0
    while h >= w[i]: h -= w[i]; i += 1
    q = free[i]; twin[tw or pid] = q; done[f].append((p, T[q][1])); src[lvl] += 1; who[T[q][1]] += 1
    out.append((pid, k, q, a if a in (0, 588) or a in acts[q] else 0, a, s))
assert not HAND, HAND
# whoever a script of the game plays an action, a pose or a formation on stays the game's own (gen_script_ids.py; run that one after this one). Left out at the end, so nobody else's pick changes
BODY = {int(p) for p, k in re.findall(r'\{(\d+),(\d)\}', open(os.path.join(AI, '..', 'tests', 'ai', 'script_ids_gen.h'), encoding='utf-8').read()) if int(k) & 2}
print('left to the scripts:', [r[0] for r in out if r[0] in BODY]); out = [r for r in out if r[0] not in BODY]
out.sort()
with open(os.path.join(AI, 'jailer_gen.h'), 'w', encoding='utf-8', newline='\n') as o:
    o.write('// GENERATED by mod/enemyai/tools/gen_jailer_swap.py - do not edit. Who takes the place of a Jailer Oni (jailer.h): placement id (sorted), the Jailer Oni there, who comes, his start action\n#pragma once\n#include <stdint.h>\n#define JO_N %d\ntypedef struct { uint32_t pid, was, now; uint16_t act; } JoRow;\nstatic const JoRow kJo[JO_N] = {\n' % len(out))
    for i in range(0, len(out), 8): o.write('    ' + ' '.join('{%d,%d,%d,%d},' % r[:4] for r in out[i:i + 8]) + '\n')
    o.write('};\n')
print('%d Jailer Oni replaced, %d stay (%s); from the same table %d, the same map %d, elsewhere %d; start action dropped at %d' % (len(out), sum(kept.values()), ', '.join('%s %d' % x for x in kept.items()), src[0], src[1], src[2], sum(r[3] != r[4] for r in out))); print(who.most_common())
