r"""add_uncovered_groups.py - groups of the game's own enemies that no camp or pocket of ai/elites_gen.h reaches, and which camps are a base on which map.

    python3 add_uncovered_groups.py <dir with the unpacked archive_03 files> <dir with the unpacked archive_17 files> <ai folder>

1. A group rolls its adds only if a camp (30 m) or a pocket (25 m) stands near it. The lists were made from groups of 3 and more, so pairs and single enemies of the open world were
   left out (user 2026-12-23: "a group of gakis that never seem to get an add"). Every placement of the open world, the missions and the scrolls that nothing reaches is collected (20 m groups) and APPENDED, except in and near boss arenas, tutorials and the
   Battlefield of Carnage (no adds there); also soldiers the mod itself never adds, because they count in a group. What still slips through is found while playing (found_groups.h):
   as a pocket on the older maps, as a small camp on the DLC 2 map (pockets do not exist there). Safe to run again: what is covered by now is not added twice.
2. kElBaseMap: camp, map, how many placements of an enemy base (area id, u16 at row +18) are within 30 m on that map. Maps share coordinates, so "is a base" depends on the map.
Run gen_spawn_seed.py afterwards."""
import sys, os, re, math, struct, collections
A3, A17, AI = sys.argv[1:4]; OUT = os.path.join(AI, 'elites_gen.h')
src = open(os.path.join(os.path.dirname(os.path.abspath(__file__)), 'gen_spawn_seed.py'), encoding='utf-8').read(); g = {}
sys.argv = ['x', A3, A17, AI]; exec(compile(src.split('\nBM = collections')[0], 'gen_spawn_seed.py', 'exec'), g)
P, near, camps, pock, CAMP2 = g['P'], g['near'], g['camps'], g['pock'], g['CAMP2']
NOT = re.compile(r'BOSS|LAST|QUEST|TUT|DUMMY|SHURA|TEST|TRAINING|THEATER')
ZONE = [(int(m[1], 16), float(m[2]), float(m[3]), max(float(m[4]), float(m[5])) + 4000) for m in re.finditer(r'\{0x([0-9A-F]+), (-?\d+), -?\d+, (-?\d+), [\d.-]+f, (\d+), \d+, (\d+)\}', open(os.path.join(AI, 'arena_zones_gen.h'), encoding='utf-8').read())]; assert len(ZONE) > 100
arena = lambda x, z: any(math.hypot(a[1] - x, a[2] - z) < a[3] for a in ZONE)
name = {}
for x in os.listdir(A3):
    b = open(os.path.join(A3, x), 'rb').read()
    if len(b) < 320: continue
    n, = struct.unpack_from('<I', b, 4)
    if not 0 < n < 5000 or 8 + n * 312 > len(b): continue
    nm = [s.decode('latin1') for s in b[8 + n * 312:].split(b'\0') if s]
    if len(nm) == n:
        for i in range(n): name[struct.unpack_from('<I', b, 8 + 312 * i)[0]] = (nm[i], struct.unpack_from('<H', b, 8 + 312 * i + 0x18)[0], struct.unpack_from('<H', b, 8 + 312 * i + 0x1a)[0], struct.unpack_from('<f', b, 8 + 312 * i + 0x40)[0], struct.unpack_from('<f', b, 8 + 312 * i + 0x48)[0])
U = [p for i, p in enumerate(P) if i not in near and not NOT.search(name[p[1]][0].upper()) and not name[p[1]][2] and p[6] not in g['deny'] and not arena(p[3], p[4])]
new = {0: [], 1: []}
while U:
    best = max(U, key=lambda u: (sum(v[5] == u[5] and math.hypot(v[3] - u[3], v[4] - u[4]) < 2000 for v in U), -u[1]))
    m = [v for v in U if v[5] == best[5] and math.hypot(v[3] - best[3], v[4] - best[4]) < 2000]
    new[int(best[5])].append((round(sum(v[3] for v in m) / len(m)), round(sum(v[4] for v in m) / len(m)), len(m), sum(v[2] == 1 for v in m), name[best[1]][0]))
    U = [v for v in U if v not in m]
t = open(OUT, encoding='utf-8').read()
def last(t, head, lines, cnt, newcnt):
    i = t.index(head); j = t.index('\n};', i); return t[:j] + ''.join('\n' + l for l in lines) + t[j:]
if new[0]:
    n0 = len(pock); t = last(t, 'kElPocket[', ['    {%d, %d, %d, %d},' % e[:4] for e in sorted(new[0])], 0, 0); n1 = n0 + len(new[0])
    t = t.replace('#define EL_NPOCKET %d' % n0, '#define EL_NPOCKET %d' % n1).replace('kElPocket[%d]' % n0, 'kElPocket[%d]' % n1)
if new[1]:
    n0 = len(camps); t = last(t, 'kElCamp[EL_NCAMP]', ['    {%d, %d, %d, 0, "%s"},' % (e[0], e[1], e[2], e[4][:60]) for e in sorted(new[1])], 0, 0); t = t.replace('#define EL_NCAMP %d' % n0, '#define EL_NCAMP %d' % (n0 + len(new[1])))
    i = t.index('kElBaseTy['); j = t.index('\n};', i); t = t[:j] + '\n    {0, 0, 0, 0, 0, 0},' * len(new[1]) + t[j:]
MAP = [('CH09', 0xEA), ('CH08', 0x35), ('CH06', 0xE0), ('CH03', 0xB1), ('HEI', 0xB1), ('CH02_WORLD_HEIAN', 0xB1), ('CH02', 0x96)]
C = [(int(a), int(b)) for a, b in re.findall(r'\{(-?\d+), (-?\d+), \d+, \d+, "', t[t.index('kElCamp[EL_NCAMP]'):t.index('\n};', t.index('kElCamp[EL_NCAMP]'))])]
B = collections.Counter()
for pid, (nm, area, wave, x, z) in name.items():
    if not area: continue
    m = next((v for k, v in MAP if nm.startswith(k)), 0)
    if not m: continue
    L = [(math.hypot(cx - x, cz - z), i) for i, (cx, cz) in enumerate(C) if (i >= CAMP2) == (m == 0xEA)]; d, i = min(L)
    if d <= 3500: B[(i, m)] += 1
rows = sorted(k + (n,) for k, n in B.items() if n >= 2)
blk = '\n/* camp, map (CurWorld), placements of an enemy base there: tools/add_uncovered_groups.py */\n#define EL_NBASEMAP %d\nstatic const struct { uint16_t camp; uint8_t map, n; } kElBaseMap[EL_NBASEMAP] = {\n' % len(rows)
for i in range(0, len(rows), 10): blk += '    ' + ', '.join('{%d,0x%X,%d}' % (a, b, min(c, 255)) for a, b, c in rows[i:i + 10]) + ',\n'
blk += '};\n'
t = re.sub(r'\n/\* camp, map \(CurWorld\).*?\n\};\n', '', t, flags=re.S); t = t.rstrip('\n') + '\n' + blk
if '#define EL_POCKET_PAIRS' not in t: t = t.replace('#define EL_NPOCKET ', '#define EL_POCKET_PAIRS %d   // from here on: pairs and single enemies (tools/add_uncovered_groups.py). They roll adds, never a human boss\n#define EL_NPOCKET ' % len(pock), 1)
open(OUT, 'w', encoding='utf-8', newline='\n').write(t)
print('%d pockets and %d small camps added, %d base entries' % (len(new[0]), len(new[1]), len(rows)))
