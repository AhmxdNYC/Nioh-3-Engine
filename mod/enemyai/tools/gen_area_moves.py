# gen_area_moves.py - every martial art of the player: which acts it has, when they hit, when they have armour; and which of them clear a whole group -> ai/area_moves_gen.h (data of ai/area_punish.h, ai/readpunish.h).
# usage: python3 gen_area_moves.py <dir with the unpacked archive_01 files> <mod/common/move_names/an_names_gen.h> <ai folder>
# A move file: 4 dwords (+4 = act list, +12 = act rows), 6 pairs {size, end} of its sections at +0x10. Act row (0x150): +0xC act, +0x20 motion, +0x40 16 events {id, frame, length}, +0xDC skill. Hit row (0xC0): +8 frame, +0xC length,
# +0x10 damage. Transition (0x80): +0 act it leads to, +0x42 frame of the animation that act begins at. Event row (0xD0, section 5): +0x54 = 14A is armour.
# AREA = the arts the game's own description says it of (around you, surrounding / nearby enemies, a wide circle, a large area, a shockwave, spinning) and that can be begun on the ground at any time: no answers to a parry, no landings, no
# flurries at one man (list and reasons: docs/engineer/ENEMY-AI.md). {name: (reach in cm, straight ahead)}; OWN = has an answer of its own (spin_punish.h, axe_loop.h).
import sys, os, re, struct, collections
A1, NAMES, AI = sys.argv[1:4]
FILES = {'C36664C0': 'sword', '29D407C5': 'dual swords', 'B46AEA89': 'spear', '9721535F': 'axe', '55B17131': 'odachi', '7922CF24': 'switchglaive', 'F8306B0A': 'caestus', '70D20493': 'hoko and shield', 'C0FC7705': 'ninja sword',
         '3684288C': 'ninja dual swords', '5AB52298': 'kusarigama', '9D2DF011': 'tonfa', '3EDA8694': 'hatchets', 'C6DA99EB': 'splitstaff', 'B6BEDC40': 'talons', '238B2A24': 'ninja hoko and shield'}
AREA = {'Twisting Spear': (550, 1), 'Cull the Herd': (420, 0), 'Tornado': (420, 0), 'Windstorm': (380, 0), 'Rumbling Earth': (430, 0), "Bear's Bane": (400, 0), 'Spirit Storm': (420, 0), 'Spinning Split': (420, 0),
        'Ground Sweeper': (480, 0), 'Groundquake': (400, 0), 'Stone Volley': (650, 1), 'Empty Retribution': (430, 0), 'Windswept': (430, 0), 'Whirling Blade': (400, 0), 'Arc of Chaos': (600, 1), 'Sickle Spin': (420, 0),
        'Shield Boomerang': (600, 1), 'Whirlwind': (500, 0), 'Spinfall': (450, 0), 'Blade Spin': (400, 0), 'Renegade Dragon': (450, 0), 'Wild Lions': (360, 0), 'Deadly Spiral': (450, 0), 'Dual Hawks': (450, 0), 'Spinning Crab': (360, 0),
        'Unruly Revolution': (430, 0), 'Shapeshift Strike': (430, 0), 'Wrapping Flail': (450, 0), 'Dancing Drill': (420, 0), 'Bloody Vortex': (400, 0), 'Whirling Tiger': (400, 0), 'Crossing Slice': (380, 0)}
OWN = {'Severing Spin', 'Tornado Edge', 'Mad Spinner', 'Windmill'}
u16 = lambda b, o: struct.unpack_from('<H', b, o)[0]
s16 = lambda b, o: struct.unpack_from('<h', b, o)[0]
t = open(NAMES, encoding='utf-8').read(); t = t[:t.index('AoLabel;')]
name = {int(a, 16): re.sub(r'( II| III| IV)$', '', n.split(':')[0]) for a, k, n in re.findall(r'\{0x([0-9A-F]+), (\d), "((?:[^"\\]|\\.)*)"\}', t) if k in '12'}
area = sorted(AREA); out = {}; seen = collections.Counter()
def blocks(s, p, lsz, nhit, ntr):
    hl, tl = [], []
    for sz in lsz:
        nh = u16(s, p)
        if nh > nhit: return None
        hi = struct.unpack_from('<%dH' % nh, s, p + 2); q = p + 2 + 2 * nh; nt = u16(s, q)
        if nt > ntr or 4 + 2 * (nh + nt) > sz + 2: return None
        ti = struct.unpack_from('<%dH' % nt, s, q + 2)
        if any(x >= nhit for x in hi) or any(x >= ntr for x in ti): return None
        hl.append(hi); tl.append(ti); p += sz
    return hl, tl
for f in sorted(os.listdir(A1)):
    if f[:8] not in FILES: continue
    s = open(os.path.join(A1, f), 'rb').read(); _, H, _, R = struct.unpack_from('<4I', s, 0); n = u16(s, H + 4); sec = [(e - z, z) for z, e in (struct.unpack_from('<II', s, 16 + 8 * i) for i in range(6))]
    nh, nt = sec[1][1] // 0xC0, sec[2][1] // 0x80; T = H + 0x40; lsz = struct.unpack_from('<%dH' % n, s, T); best = None
    for p in range(T + 2 * n, T + 2 * n + 40, 2):
        q = blocks(s, p, lsz, nh, nt)
        if q and (not best or sum(map(len, q[0] + q[1])) > sum(map(len, best[0] + best[1]))): best = q
    hl, tl = best; hit = lambda i: s[sec[1][0] + i * 0xC0:][:0xC0]; tra = lambda i: s[sec[2][0] + i * 0x80:][:0x80]
    evs = {i: u16(s, sec[4][0] + i * 0xD0 + 0x54) for i in range(sec[4][1] // 0xD0)}   # an event id under 10000 is the line in this section
    start = collections.defaultdict(collections.Counter)
    for i in range(n):
        for k in tl[i]: x = tra(k); start[u16(x, 0)][max(0, s16(x, 0x42))] += 1
    for i in range(n):
        r = s[R + i * 0x150:][:0x150]; sk = u16(r, 0xDC); act = u16(r, 0xC)
        if sk not in name or u16(r, 0x20) == 0xFFFF or name[sk] == 'Grapple': continue
        w = [(u16(h, 8), u16(h, 8) + min(max(s16(h, 0xC), 1), 60)) for h in map(hit, hl[i]) if u16(h, 0x10) and u16(h, 8) < 250]; a = [(s16(r, 0x42 + 6 * e), s16(r, 0x44 + 6 * e)) for e in range(16) if evs.get(u16(r, 0x40 + 6 * e)) == 0x14A and u16(r, 0x40 + 6 * e) < 10000]
        a0 = min((x for x, _ in a), default=0); a1 = max((255 if y < 0 else x + y for x, y in a), default=0); nm = name[sk]; off = start[act].most_common(1)[0][0] if start[act] else 0
        v = (min((x for x, _ in w), default=255), min(254, max((y for _, y in w), default=0)), min(off, 250), min(a0, 255), min(a1, 255), 255 if nm in OWN else area.index(nm) + 1 if nm in AREA else 0)
        if (sk, act) in out and out[sk, act][0] <= v[0]: continue
        out[sk, act] = v; seen[nm] += 1
miss = [x for x in area if not seen[x]]; assert not miss, miss
with open(os.path.join(AI, 'area_moves_gen.h'), 'w', encoding='utf-8', newline='\n') as o:
    o.write('// made by tools/gen_area_moves.py: the martial arts of the player, sorted by skill and act. first / last: frames of the animation with a hit that hurts (255 = none in this act); off: the frame the act begins at; a0 to a1: armour (a1 255 = to\n'
            '// the end); area: 0 = an ordinary one, 255 = it has an answer of its own, else 1 + the line of kGcMove\n#pragma once\n#include <stdint.h>\ntypedef struct { uint16_t skill, act; uint8_t first, last, off, a0, a1, area; } GcAct;\n'
            'typedef struct { const char* name; uint16_t reach; uint8_t line; } GcMove;   // line: it goes straight ahead, so out of it is to a side\nenum { GC_MOVES = %d, GC_ACTS = %d };\nstatic const GcMove kGcMove[GC_MOVES] = {\n' % (len(area), len(out)))
    for i in range(0, len(area), 5): o.write('    ' + ', '.join('{"%s", %d, %d}' % ((x,) + AREA[x]) for x in area[i:i + 5]) + ',\n')
    o.write('};\nstatic const GcAct kGcAct[GC_ACTS] = {\n'); L = sorted(out.items())
    for i in range(0, len(L), 6): o.write('    ' + ', '.join('{0x%04X, 0x%04X, %d, %d, %d, %d, %d, %d}' % (k + v) for k, v in L[i:i + 6]) + ',\n')
    o.write('};\n')
print(len(out), 'acts of', len(seen), 'martial arts,', len(area), 'of them clear groups')
