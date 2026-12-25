#!/usr/bin/env python3
"""add_grab_init_files.py <unpacked archive_01 dir> <ai folder> - run it after gen_grab_init.py: adds the grab starts of the move files that gen_grab_init.py has no row for
(the DLC files are not in the workbooks it reads). Straight from the game's move files: start = a move that leads into the throw (transition flags +0x48 == 0) and is either
a grab catch (hitbox without damage) or the throw's own first half (motion 1200 -> 1201). A catch may reach the throw over one link move. Player weapon files (SQF_SHARED) are left out.
Checked 2026-12-23 against the 119 files that already have rows: 222 of the 281 pairs this rule finds there are the same pairs, the rest are further starts of the same throws."""
import collections, os, re, struct, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from add_dlc_files import classify, u16
arc, ai = sys.argv[1:3]; OUT = os.path.join(ai, 'grab_init_gen.h')
rd = lambda n: open(os.path.join(ai, n), encoding='utf-8').read()
def arr(t, n):
    i = t.index(n); i = t.index('{', t.index('=', i)); return re.findall(r'0x[0-9A-Fa-f]+|\d+', t[i:t.index('};', i)])
keys = [k[2:].upper() for k in arr(rd('reactions_data_gen.h'), 'kRxFileKey[')]; flags = dict(zip(keys, map(int, arr(rd('squad_rules_data_gen.h'), 'kSqFlags['))))
old = rd('grab_init_gen.h'); rows = [(int(f, 16), int(a, 16), int(t, 16), int(x), int(k)) for f, a, t, x, k in re.findall(r'\{0x([0-9A-F]{8}),0x([0-9A-F]+),0x([0-9A-F]+),(\d+),(\d)\}', old)]
have = {r[0] for r in rows}; paths = {n[:8].upper(): os.path.join(arc, n) for n in os.listdir(arc)}; new = []
for key in keys:
    if int(key, 16) in have or key not in paths or flags[key] & 4: continue
    try: mv, p = classify(paths[key])
    except (ValueError, struct.error): continue
    thr = {a for a, m in mv.items() if m['Kind'].startswith('Throw')}; to = collections.defaultdict(set)
    for i, r in enumerate(p['rows']):
        for k in p['tl'][i]:
            t = p['trans'][k]
            if t[0x48] == 0: to[u16(r, 0xC)] |= {x for x in struct.unpack_from('<6H', t, 0) if x != 0xFFFF and x != u16(r, 0xC)}
    pair = lambda a, t: mv[a]['Motion'] // 10 == mv[t]['Motion'] // 10 and 0 < mv[t]['Motion'] - mv[a]['Motion'] <= 2
    found = set()
    for a, m in mv.items():
        if a in thr or m['Kind'].startswith('Reaction') or not 1000 <= m['Motion'] < 30000: continue
        catch = m['Kind'] == 'Grab catch'
        for t in to[a] & thr:
            if catch or pair(a, t): found.add((a, t, 1 if catch else 2))
    link = {(a, t) for a, t, k in found if k == 2}
    for a, m in mv.items():
        if m['Kind'] == 'Grab catch' and 1000 <= m['Motion'] < 30000: found |= {(a, t, 1) for l, t in link if l in to[a]}
    if len(found) > 8: continue   # no clear start
    new += [(int(key, 16), a, t, mv[t]['First hit frame'] or 0, k) for a, t, k in found]
print(len(rows), 'rows kept,', len(new), 'added for', len({r[0] for r in new}), 'files:'); [print('  %08X 0x%X -> 0x%X first %d kind %d' % r) for r in sorted(new)]
rows = sorted(rows + new); head = old[:old.index('enum { GI_N')].splitlines()
if not any('add_grab_init_files' in l for l in head): head.insert(1, '// + tools/add_grab_init_files.py (2026-12-23): the files the workbooks do not hold (DLC and others), from the game move files.')
with open(OUT, 'w', newline='\n') as o:
    o.write('\n'.join(head) + '\nenum { GI_N = %d };\nstatic const GiMove kGi[GI_N + 1] = {\n' % len(rows))
    for i in range(0, len(rows), 4): o.write('    ' + ' '.join('{0x%08X,0x%X,0x%X,%d,%d},' % x for x in rows[i:i + 4]) + '\n')
    o.write('    {0,0,0,0,0}\n};\n')
