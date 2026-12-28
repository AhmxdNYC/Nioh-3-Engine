r"""gen_ambush_zones.py - ai/ambush_zones_gen.h: where on each map of the open field an ambush of ours may start (ai/ambush.h).

    python3 gen_ambush_zones.py <dir with the unpacked archive_03 files> <ai folder>

A zone is a place somebody can walk to: near a pickup, a plant, amrita, a route or an enemy of the game, or between such places (at most 120 m apart, little height difference).
Left out for good: 40 m around the arenas, 55 m around the shrines (a zone reaches 20 m: never within 35 m of one), 50 m around the enemy bases, and (user 2026-12-24) 50 m around every NPC the game
places (enemies of ours stand up to 15 m from you: 35 m from him at the least), 60 m around every boss of the open field and 40 m around the lesser crucibles. Order: first the zones that are 35 m from every enemy the game always places there
(free from the first visit), then the others (free once those enemies are dead); within each part pickups first. Whether an ambush may start is decided while you play: ambush.h."""
import sys, os, re, math, struct, collections
import numpy as np
from scipy.spatial import Delaunay, cKDTree
A3, AI = sys.argv[1:3]
REG = [('Sengoku', 0x96, r'CH02_WORLD_SENGOKU|CH02_MAIN0[2-7]|S01_MAIN04|CH02_TOMATO|CH02_KOTARO'), ('Heian', 0xB1, r'CH02_WORLD_HEIAN|CH03_WORLD|CH03_HEI|HEI_|CH03_MAIN'), ('Edo, DLC 1', 0x35, r'CH08_WORLD|CH08_MAIN'),
       ('Bakumatsu', 0xE0, r'CH06_WORLD|CH06_BAKU|CH06_MAIN'), ('Shimabara, DLC 2', 0xEA, r'CH09_WORLD|CH09_MAIN')]
NOENEMY = re.compile(r'SUNEKOSURI|CROW|NPC|COOP|NIGI|SORANAKI|SHOP|EVENT|CHIJIKO|DEAD|SUDAMA|SHIEI|QUEST0|ZUTSU_MOB|GUARDIAN|IEYASU|NAOTORA|HANZOU|HONDA|TADAKATSU|KUSANAGI_|_EV\d')
STATE = re.compile(r'HARD|_H$|RETRY|POWERUP|ONLINE|2nd|2ND|SMALLHELL|SMALL_HELL|WB_|WAVE')   # there only in hard mode, online, after a base is won back, in a crucible
FREE, ARENA, SHRINE, BASE, EDGE = 2500, 3200, 4000, 3500, 12000   # 3500, 4000, 5500, 5000 until 2026-12-28 (user: "We're too cautious .. more ambushes .. especially in map 2 onwards")
NPC, BOSS, HELL = 50, 60, 40   # what the table calls them (ambush.h AbKeepR says how many metres that is); a zone itself stays KEEPK of it away
KEEPK = 70
WHY = dict((int(a), b) for a, b in re.findall(r'^\s*(\d+)u,\s*// (.*)', open(os.path.join(AI, 'deny_keys.h'), encoding='utf-8').read(), re.M))
ELSE = re.compile(r'PARALLEL|SHURA|KITAN|TUT|TEST|TRAINING|STORY|CSTORY|CH0[01457]_|DUEL_QUEST')   # missions and other maps: no ambush there at all
NOTALK = 'NINGYO|SUNEKOSURI|SUDAMA|KODAMA|DB_|Scampuss|Sudama|Kodama|Mermaid'   # no NPCs: animals, a yokai that is on the list for another reason, dead bodies (the same words in gen_npc_keys.py)
def avoid(key, name):   # how far an ambush stays away from what stands there
    w = WHY.get(key, '')
    if re.search('COOP', name): return 0   # there only while you play that quest with him
    if w.startswith('NPC:') and not re.search(NOTALK, w): return NPC
    if w.startswith(('BOSS:', 'HUMANBOSS:')) or re.search(r'BOSS', name): return BOSS
    return HELL if re.search('SMALL_?HELL', name) else 0
def names(b, n):   # n strings at the end of a table; (names, where the rows end)
    e = b.rstrip(b'\0') + b'\0'; nm = [p for p in e.split(b'\0')[:-1] if p][-n:]; return nm, len(e) - sum(len(x) + 1 for x in nm)
ok = lambda x, y, z: 1500 < x < 390000 and 1500 < z < 390000 and abs(y) < 60000
enemies, things, shrines, away = [], [], [], []
for f in sorted(os.listdir(A3)):
    b = open(os.path.join(A3, f), 'rb').read()
    if len(b) < 176: continue
    n, = struct.unpack_from('<I', b, 4)
    if not 0 < n < 5000: continue
    if b[:4] == b'\x00\x22\x04\x20' and n < 64 and 168 * n <= len(b) - 8 < 168 * n + 16:   # where you stand after a rest: kind at +12, place at +24
        s = [struct.unpack_from('<3f', b, 8 + 168 * i + 24) for i in range(n) if struct.unpack_from('<I', b, 8 + 168 * i + 12)[0] in (906, 907, 908, 909)]
        if s: shrines.append([p for p in s if ok(*p)])
        continue
    if 8 + n * 312 <= len(b):
        nm = [s.decode('latin1') for s in b[8 + n * 312:].split(b'\0') if s]
        if len(nm) == n:
            for i in range(n):
                r = b[8 + 312 * i:8 + 312 * i + 312]; x, y, z = struct.unpack_from('<3f', r, 0x40); w = r[0x98:0xA4]; q = avoid(struct.unpack_from('<I', r, 4)[0], nm[i])
                if q and ok(x, y, z) and not ELSE.match(nm[i]): away.append((nm[i], x, z, q))
                if (NOENEMY.search(nm[i]) and 'KYOTEN' not in nm[i]) or not ok(x, y, z) or not w[0] & 3 or w[4] == 0x20 or w[7] & 0x10: continue
                enemies.append((nm[i], x, y, z, bool(STATE.search(nm[i]))))
            continue
    if not re.search(rb'ITEM|NATURAL_MATERIAL|AMU?RITA|SUNEKOSURI_ROUTE', b): continue
    nm, end = names(b, n); rs = round((end - 8) / n); o = {320: 20, 32: 8, 40: 4}.get(rs)
    if len(nm) != n or o is None or abs((end - 8) / n - rs) > .2: continue
    for i in range(n):
        s = nm[i].decode('latin1').lstrip('\xff'); p = struct.unpack_from('<3f', b, 8 + rs * i + o)
        if ok(*p) and not re.search('TEST|DUMMY', s): things.append((s, *p))
arenas = [(int(m[1], 16), float(m[2]), float(m[4]), max(float(m[6]), float(m[8]))) for m in re.finditer(r'\{0x([0-9A-F]+), (-?\d+), (-?\d+), (-?\d+), ([\d.-]+)f, (\d+), (\d+), (\d+)\}', open(os.path.join(AI, 'arena_zones_gen.h'), encoding='utf-8').read())]
g = open(os.path.join(AI, 'elites_gen.h'), encoding='utf-8').read(); camp = [(int(a), int(c)) for a, c in re.findall(r'\{(-?\d+), (-?\d+), \d+, \d+, "[^"]*"\}', g[g.index('kElCamp[EL_NCAMP]'):])]
base = collections.defaultdict(list); t = g[g.index('kElBaseMap['):]
for c, m, k in re.findall(r'\{(\d+), *0x([0-9A-Fa-f]+), *(\d+)\}', t[:t.index('};')]):
    if int(k) >= 2: base[int(m, 16)].append(camp[int(c)])
assert len(arenas) > 100 and len(shrines) > 40 and len(base) >= 3, (len(arenas), len(shrines), len(base))
E, G, A = {}, {}, {}
def near(pts, d):   # one entry for several that stand together
    o = []
    for p in sorted(pts, key=lambda p: -p[2]):
        if not any(q[2] >= p[2] and math.hypot(q[0] - p[0], q[1] - p[1]) < d for q in o): o.append(p)
    return o
HINT = [(0xE0, 'BAKU'), (0x35, 'EDO'), (0xB1, 'HEI|KURAMA'), (0x96, 'SENGOKU|SEN_'), (0xEA, 'SHIMABARA')]
def maps(name):   # the maps a placement can belong to: by its region, else by a word in its name, else all of them
    m = [w for _, w, x in REG if re.match(x, name)] or [w for w, x in HINT if re.search(x, name)][:1]; return m or [w for _, w, _ in REG]
for nm, w, rx in REG: A[w] = near([a[1:] for a in away if w in maps(a[0])], 400)
for nm, w, rx in REG: E[w] = [e[1:] for e in enemies if re.match(rx, e[0])]; G[w] = [t[1:] for t in things if re.match(rx, t[0])]
# a table of shrines names no map: it belongs to the one whose places lie around its shrines at the same height
S = collections.defaultdict(list); tree = {w: (cKDTree([(p[0], p[2]) for p in E[w] + G[w]]), [p[1] for p in E[w] + G[w]]) for w in E}
for l in shrines:
    v = {w: sum(any(abs(y[j] - p[1]) < 800 for j in t.query_ball_point((p[0], p[2]), 4000)) for p in l) for w, (t, y) in tree.items()}; m = max(v.values(), default=0)
    for w in v:
        if m and v[w] == m: S[w] += l
def thin(P, d, have=()):
    grid = collections.defaultdict(list); out = []
    for p in have: grid[int(p[0] // d), int(p[1] // d)].append(p)
    for p in P:
        i, j = int(p[0] // d), int(p[1] // d)
        if any(math.hypot(q[0] - p[0], q[1] - p[1]) < d for a in (-1, 0, 1) for c in (-1, 0, 1) for q in grid[i + a, j + c]): continue
        grid[i, j].append(p); out.append(p)
    return out
out = []; info = []; KEEP = []
for nm, w, rx in REG:
    en = cKDTree([(e[0], e[2]) for e in E[w] if not e[3]]); K = np.array([e[:3] for e in E[w]] + G[w], float); _, u = np.unique((K[:, [0, 2]] // 200).astype(int), axis=0, return_index=True); K = K[u]
    kt = cKDTree(K[:, [0, 2]]); T = Delaunay(K[:, [0, 2]]); lo, hi = K.min(0), K.max(0); gx, gz = np.meshgrid(np.arange(lo[0], hi[0], 1000), np.arange(lo[2], hi[2], 1000)); P = np.c_[gx.ravel(), gz.ravel()]; t = T.find_simplex(P); P, t = P[t >= 0], t[t >= 0]; v = K[T.simplices[t]]
    e = np.stack([np.hypot(v[:, a, 0] - v[:, b, 0], v[:, a, 2] - v[:, b, 2]) for a, b in ((0, 1), (1, 2), (0, 2))], 1).max(1); dy = v[:, :, 1].max(1) - v[:, :, 1].min(1); q = (e < EDGE) & (dy < 1500) & (dy / np.maximum(e, 1) < .12); P = P[q]
    P = P[np.argsort(kt.query(P)[0], kind='stable')]   # between known places: the nearest to one first
    known = [(p[0], p[1]) for p in K[:, [0, 2]]]
    st = cKDTree([(p[0], p[2]) for p in S[w]]); bt = cKDTree(base[w]) if base[w] else None; ar = [a for a in arenas if a[0] in (0, w)]
    def may(p): return st.query(p)[0] >= SHRINE and (bt is None or bt.query(p)[0] >= BASE) and not any(math.hypot(a[1] - p[0], a[2] - p[1]) < a[3] + ARENA for a in ar) and not any(math.hypot(a[0] - p[0], a[1] - p[1]) < a[2] * (92 if a[2] == NPC else KEEPK) for a in A[w])
    L = {}
    for kind, pts in (('known', known), ('between', [tuple(p) for p in P])):
        d = en.query(np.array(pts))[0]
        for free in (1, 0): L[free, kind] = [p for p, x in zip(pts, d) if (x >= FREE) == bool(free) and may(p)]
    Z = thin(L[1, 'known'], 1600); nk = len(Z); Z += thin(L[1, 'between'], 2500, Z); nf = len(Z); a = thin(L[0, 'known'], 2200, Z); Z += a; Z += thin(L[0, 'between'], 3000, Z)
    KEEP.append((w, thin([(p[0], p[2]) for p in S[w]], 300), list(base[w]), A[w]))
    info.append((nm, w, len(out), len(Z), nf, nk)); out += Z; print('%-17s %4d zones, %3d of them free from the start (%d at a known place) | %d enemies, %d places, %d shrines, %d base camps' % (nm, len(Z), nf, nk, len(E[w]), len(G[w]), len(S[w]), len(base[w])))
h = '// ambush_zones_gen.h - generated by tools/gen_ambush_zones.py: where an ambush may start, by map. x and z in decimetres. Do not edit.\n#pragma once\n#include <stdint.h>\n#define AB_NZ %d\n#define AB_NMAP %d\n' % (len(out), len(info))
h += '// map (CurWorld), first zone, how many, how many of them are free from the first visit (35 m from every enemy the game always places)\nstatic const struct { int map, first, n, nfree; const char* name; } kAbMap[AB_NMAP] = {\n' + ''.join('    {0x%X, %d, %d, %d, "%s"},\n' % (w, f, n, nf, nm.split(',')[0]) for nm, w, f, n, nf, nk in info) + '};\n'
h += 'static const uint16_t kAbZone[AB_NZ][2] = {\n' + ''.join('    ' + ' '.join('{%d, %d},' % (round(p[0] / 10), round(p[1] / 10)) for p in out[i:i + 14]) + '\n' for i in range(0, len(out), 14)) + '};\n'
k = [(w, p[0], p[1], r) for w, s, b, _ in KEEP for q, r in ((s, 35), (b, 45)) for p in q] + [(w, *p) for w, _, _, a in KEEP for p in a]
h += '// where none may start, whatever zone it belongs to: map, x and z in decimetres, metres (35 = a shrine, 40 = a lesser crucible, 45 = a camp of an enemy base, 50 = an NPC, 60 = a boss)\n#define AB_NKEEP %d\nstatic const struct { uint16_t map, x, z, r; } kAbKeep[AB_NKEEP] = {\n' % len(k) + ''.join('    ' + ' '.join('{0x%X, %d, %d, %d},' % (a[0], round(a[1] / 10), round(a[2] / 10), a[3]) for a in k[i:i + 10]) + '\n' for i in range(0, len(k), 10)) + '};\n'
open(os.path.join(AI, 'ambush_zones_gen.h'), 'w', encoding='utf-8', newline='\n').write(h)
