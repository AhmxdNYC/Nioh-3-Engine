"""gen_adds_all.py <Nioh3-Modding-Local> <out adds_data_gen.h> [--seed N]
All-groups composition adds (user 2026-12-07 21:00): every eligible pocket of the open world (WORLD) and of the main / side battle scrolls
(MAIN, KITAN, PARALLEL, QUEST, REIJU), human and yokai alike, gets adds of the SAME enemy types its own members use (region-native by
construction: the add spawn id is the placements key64 of a non-boss member). Ratio (unchanged): solo 25 %, pair 33 %, group 50 % of the
eligible pockets; max adds 3 / 3 / 2 (yokai-only pockets 4 / 4 / 3 since 2026-12-08); weights 3:2:1 for 1 / 2 / 3 adds; one chosen pocket per 30 m.
Forced rules (open field = WORLD only, always, outside the share / cluster quota):
  Gaki Chief pocket  -> 2 adds, GAKI only (Gaki / Thorned Gaki of the same table);
  Mikoshi Nyudo pocket -> 2 adds, lesser yokai that already live within 100 m (Gaki, Thorned Gaki, Skeleton, Skeleton Warrior), else the table's lesser roster.
Inputs: placements/encounter_pockets.tsv, placements/placements_pos.csv, ai_pools/yokai_roles_review.tsv. Output: the C header used by src/adds.h.
Reason codes: 1 solo, 2 pair, 3 group, 4 forced Mikoshi, 5 forced Gaki Chief."""
import csv, os, re, sys, math, random, collections
ml, out = sys.argv[1], sys.argv[2]
TEST100 = '--test100' in sys.argv   # TEST: every eligible group gets adds (share 100 %, no 30 m cluster rule)
seed = int(sys.argv[sys.argv.index('--seed') + 1]) if '--seed' in sys.argv else 7
P = os.path.join(ml, 'placements')
pk = list(csv.DictReader(open(os.path.join(P, 'encounter_pockets.tsv'), encoding='utf-8'), delimiter='\t'))
pos = [r for r in csv.DictReader(open(os.path.join(P, 'placements_pos.csv'), encoding='utf-8'))]
rv = os.path.join(ml, 'ai_pools', 'yokai_roles_review.tsv')
review = list(csv.DictReader(open(rv, encoding='utf-8'), delimiter='\t')) if os.path.exists(rv) else []
NEVER = {'Scampuss', 'Sudama', 'Kodama', 'Nurikabe'}
SUPPORT = {'Grudge Spirit', 'Crucible Wasp', 'Oni-bi', 'Dweller', 'Spider', 'Flying Bolt', 'Imp', 'Mage'}
NEEDS_COMPANY = {'Karasu Tengu', 'Ubume', 'Tsurara-onna', 'Yamabiko', 'Sunakake-baba'}
BOSSY = {x['Yokai'] for x in review if x.get('Status', '').startswith('Elite')} | {'Yasha'}
LESSER = {'Gaki', 'Thorned Gaki', 'Skeleton', 'Skeleton Warrior'}
GAKI = {'Gaki', 'Thorned Gaki'}
AREAS = {'WORLD', 'MAIN', 'KITAN', 'PARALLEL', 'QUEST', 'REIJU'}
CAP = {'solo': 3, 'pair': 3, 'group': 2}; SHARE = {'solo': 50, 'pair': 50, 'group': 40}; W = [3, 2, 1]   # shares: user 2026-12-07 21:36
# user 2026-12-08 11:01: human bosses now join human encounters, so the cap on YOKAI-ONLY pockets goes up by 1 (solo 4 / pair 4 / group 3);
# human and mixed pockets keep 3 / 3 / 2. The new top count gets weight 1 (3:2:1:1 toward fewer). Needs AD_MAXADD >= 4 in src/adds.h (it is 4).
CAPY = {k: v + 1 for k, v in CAP.items()}; WY = [3, 2, 1, 1]
if TEST100: SHARE = {'solo': 100, 'pair': 100, 'group': 100}; W = [3, 2, 1]
def parse(s): return [(m.group(1).strip(), int(m.group(2))) for t in s.split(';') for m in [re.match(r'\s*(.*) x(\d+)$', t)] if m]
def cls(n): return 'solo' if n == 1 else 'pair' if n == 2 else 'group'
byrec = collections.defaultdict(list)
for r in pos: byrec[(r['table'], r['record_name'])].append(r)
byxz = collections.defaultdict(list)
for r in pos:
    if r['placement_id'] != '0': byxz[(r['table'], r['x'], r['z'])].append(int(r['placement_id']))
def boss(r): return bool(int(r['flags9c'], 16) & 0x04)
# name <-> key64 from single-type pockets
n2k = collections.defaultdict(collections.Counter)
for p in pk:
    ms = parse(p['members'])
    if len(ms) == 1:
        for rec in p['records'].split(';'):
            for r in byrec[(p['table'], rec.strip())]:
                if not boss(r): n2k[ms[0][0]][int(r['key64'])] += 1
k2n = {}
for n, c in n2k.items():
    for k, _ in c.items(): k2n.setdefault(k, n)
for p in pk:
    p['_m'] = parse(p['members']); p['_n'] = int(p['size']); p['_xy'] = (int(p['cx']), int(p['cz']))
    rs = [x.strip() for x in p['records'].split(';') if x.strip()]
    p['_rows'] = [r for rec in rs for r in byrec[(p['table'], rec)]]
    names = {n for n, _ in p['_m']}
    p['_names'] = names
    p['_blocked'] = (p['area'] not in AREAS or any(n in NEVER or n in BOSSY or 'CH0' in n for n in names)
                     or 'ENEMYAREA' in p['records'] or 'ENEMY_BASE' in p['records'] or 'CRUCIBLE' in p['records'].upper() or 'HELL' in p['records'].upper())

# ---- enemy camps / bases are NOT touched here (elite camps and base adds own them): drop pockets inside a camp
import re as _re
camps = []   # (mission or None, cx, cz, radius cm)
_ct = os.path.join(P, 'enemy_camps.tsv')
if os.path.exists(_ct):
    for x in csv.DictReader(open(_ct, encoding='utf-8'), delimiter='\t'):
        camps.append((x['mission'], int(float(x['cx'])), int(float(x['cz'])), int((float(x['span_m']) / 2 + 40) * 100)))
_eg = '/tmp/elites_gen.h'
for cand in (os.environ.get('ELITES_GEN', ''), _eg, os.path.join(ml, '..', 'Nioh3Training', 'src', 'elites_gen.h')):
    if os.path.exists(cand):
        for cx, cz, rec, area in _re.findall(r'\{(-?\d+), (-?\d+), (\d+), (\d+), "', open(cand, encoding='utf-8').read()):
            if int(area) >= 1: camps.append((None, int(cx), int(cz), 6000))
        break
def in_camp(p):
    for m, cx, cz, r in camps:
        if (m is None and p['area'] == 'WORLD' or m == p['mission']) and math.hypot(p['_xy'][0] - cx, p['_xy'][1] - cz) <= r: return True
    return False
for p in pk:
    if not p['_blocked'] and in_camp(p): p['_blocked'] = True
# user 2026-12-08 11:20: a pocket is no longer blocked because one member is a SUPPORT yokai (Grudge Spirit, Oni-bi, Dweller, ...); the ADD TYPES still never come from SUPPORT
# members (src filter below), so such a pocket gets adds of its other member types. A pocket made only of SUPPORT types has no add source and stays out.
rng = random.Random(seed)
chosen = {}   # pocket id -> (reason, [key64...])
# ---- forced rules (WORLD only)
roster = collections.defaultdict(collections.Counter)   # table -> lesser key64
for r in pos:
    n = k2n.get(int(r['key64']))
    if n in LESSER and not boss(r): roster[r['table']][int(r['key64'])] += 1
for p in ([] if True else pk):   # forced Mikoshi / Gaki Chief rules DROPPED (user 2026-12-07 21:36)
    if p['area'] != 'WORLD' or 'CRUCIBLE' in p['records'].upper() or 'HELL' in p['records'].upper(): continue
    if 'Gaki Chief' in p['_names']:
        g = [(k, c) for k, c in roster[p['table']].items() if k2n.get(k) in GAKI]
        if g: t = [k for k, _ in sorted(g, key=lambda t: -t[1])[:2]]; chosen[p['pocket']] = (5, [t[0], t[-1]])
    elif 'Mikoshi Nyudo' in p['_names']:
        near = collections.Counter()
        for r in pos:
            if r['table'] != p['table'] or boss(r): continue
            k = int(r['key64'])
            if k2n.get(k) in LESSER and math.hypot(float(r['x']) - p['_xy'][0], float(r['z']) - p['_xy'][1]) <= 10000: near[k] += 1
        src = near if near else roster[p['table']]
        if src: t = [k for k, _ in src.most_common(2)]; chosen[p['pocket']] = (4, [t[0], t[-1]])
forced = set(chosen)
# ---- share quota
elig = []
for p in pk:
    if p['_blocked'] or p['pocket'] in forced or p['elites'] not in ('0', ''): continue
    src = [int(r['key64']) for r in p['_rows'] if not boss(r) and (k2n.get(int(r['key64'])) not in BOSSY | SUPPORT | NEVER)]
    if not src: src = [int(r['key64']) for r in p['_rows'] if not boss(r) and (k2n.get(int(r['key64'])) not in BOSSY | NEVER)]   # 2026-12-08: a pocket of ONLY support yokai adds more of them
    if not src: continue
    p['_src'] = src; elig.append(p)
byc = collections.defaultdict(list)
for p in elig: byc[cls(p['_n'])].append(p)
R = 3000
grid = collections.defaultdict(list)
def cell(p): return (p['area'], p['_xy'][0] // R, p['_xy'][1] // R)
def near_sel(p):
    a, gx, gz = cell(p)
    return any(math.hypot(p['_xy'][0] - q['_xy'][0], p['_xy'][1] - q['_xy'][1]) < R for dx in (-1, 0, 1) for dz in (-1, 0, 1) for q in grid.get((a, gx + dx, gz + dz), []))
# user 2026-12-08 11:20: MIXED (human + yokai) pockets were only +3.4 % because they shared the per-size quota with 3x as many single-kind pockets and the
# 30 m rule. They now get their OWN quota (SHARE_MIX of the eligible mixed pockets per size class), taken FIRST so the 30 m rule favours them, and the
# add count cap is 3 for pairs AND groups. Each pocket still gets exactly ONE add record (types drawn from ALL its members, human and yokai alike), so a
# mixed pocket never gets a human add roll AND a yokai add roll - no stacking. The yokai-only +1 cap does not apply to mixed pockets.
import os as _os
SHARE_MIX = {'pair': int(_os.environ.get('N3_MIXSHARE', 100)), 'group': int(_os.environ.get('N3_MIXSHARE', 100))}; CAP_MIX = {'pair': 3, 'group': int(_os.environ.get('N3_MIXCAPG', 4))}
if TEST100: SHARE_MIX = {'pair': 100, 'group': 100}
bym_ = collections.defaultdict(list)
for p in elig: bym_[(cls(p['_n']), p['mix'] == 'mixed')].append(p)
for (c, mixed) in sorted(bym_, key=lambda k: (not k[1], k[0])):
    L = bym_[(c, mixed)]
    want = int(round(len(L) * (SHARE_MIX[c] if mixed else SHARE[c]) / 100.0)); L = sorted(L, key=lambda x: int(x['pocket'])); rng.shuffle(L); got = 0
    for p in L:
        if got >= want: break
        if not TEST100 and near_sel(p): continue
        if mixed and c == 'group': n = rng.choices([1, 2, 3, 4], [2, 2, 2, 1])[0]; n = min(n, CAP_MIX[c])   # big mixed groups (avg 5-6 bodies) can take up to 4
        elif mixed: n = rng.choices([1, 2, 3], W)[0]; n = min(n, CAP_MIX[c])
        elif p['mix'] == 'yokai': n = rng.choices([1, 2, 3, 4], WY)[0]; n = min(n, CAPY[c])
        else: n = rng.choices([1, 2, 3], W)[0]; n = min(n, CAP[c])
        types = sorted(set(p['_src'])); pick = [rng.choice(p['_src']) for _ in range(n)]
        chosen[p['pocket']] = ({'solo': 1, 'pair': 2, 'group': 3}[c], pick); grid[cell(p)].append(p); got += 1
# ---- anchors and header
bypk = {p['pocket']: p for p in pk}
anchors = {}; pocks = []; chars = []; skipped = []
for pid in sorted(chosen, key=int):
    p = bypk[pid]; reason, pick = chosen[pid]
    ids = set()
    for r in p['_rows']:
        ids.update(byxz[(r['table'], r['x'], r['z'])])
    if not ids: skipped.append(pid); continue
    if any(i in anchors for i in ids): skipped.append(pid + ' shared'); continue
    for i in ids: anchors[i] = int(pid)
    pocks.append((int(pid), reason, len(chars), len(pick), int(p['cx']), int(p['cz']), p['members'], [k2n.get(k, '?') for k in pick]))
    chars += pick
idx = {q[0]: k for k, q in enumerate(pocks)}
assert len(chars) < 65535
with open(out, 'w', encoding='utf-8', newline='\n') as f:
    f.write('// GENERATED by tools_ce/gen_adds_all.py (all-groups adds + forced Mikoshi / Gaki Chief rules) - do not edit.\n#pragma once\n#include <stdint.h>\n')
    f.write('enum { AD_R_SUPPORT_SOLO = 0, AD_R_SOLO = 1, AD_R_PAIR = 2, AD_R_GROUP = 3, AD_R_MIKOSHI = 4, AD_R_CHIEF = 5 };\n')
    f.write('typedef struct { uint16_t pocket; uint8_t reason, nadd; uint16_t add0; int32_t cx, cz; } AdPocket;   // add0 = first index into kAdChar\n')
    f.write('typedef struct { uint32_t pid; uint16_t pk; } AdAnchor;   // pk = index into kAdPocket; sorted by pid\n')
    f.write('#define AD_NPOCKETS %d\n#define AD_NCHARS %d\n#define AD_NANCHORS %d\n' % (len(pocks), len(chars), len(anchors)))
    f.write('static const AdPocket kAdPocket[AD_NPOCKETS] = {\n')
    for q in pocks: f.write('    {%d, %d, %d, %d, %d, %d},   // %s -> + %s\n' % (q[0], q[1], q[3], q[2], q[4], q[5], q[6].replace('\n', ' '), '; '.join(q[7])))
    f.write('};\nstatic const uint32_t kAdChar[AD_NCHARS] = {\n')
    for i in range(0, len(chars), 12): f.write('    ' + ', '.join(str(c) for c in chars[i:i + 12]) + ',\n')
    f.write('};\nstatic const AdAnchor kAdAnchor[AD_NANCHORS] = {\n')
    items = sorted(anchors.items())
    for i in range(0, len(items), 8): f.write('    ' + ' '.join('{%d, %d},' % (pid, idx[p]) for pid, p in items[i:i + 8]) + '\n')
    f.write('};\n')
c = collections.Counter((q[1]) for q in pocks); a = collections.Counter(bypk[str(q[0])]['area'] for q in pocks)
print('pockets', len(pocks), 'by reason', dict(c), 'by area', dict(a), 'chars', len(chars), 'anchors', len(anchors), 'skipped', len(skipped), 'forced', len(forced))
