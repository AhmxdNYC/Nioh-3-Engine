"""TASK #194914: FightResolved() (training_session.h FIGHT_RVAS) must list every game address the Fight now / Summon exports reach.

Nioh3Training_FightNow / _FightNowChr / _Summon run synchronously on Boss Rematch's menu thread without SEH, so on a game build where one
rvas.json entry is not found they must refuse (FightResolved() == 0) instead of calling base + 0. This test rebuilds the static call graph
of Training and its split headers (function bodies, comments and strings stripped), takes every Grva(0x...) reached from the three exports and
compares it with FIGHT_RVAS. A new Grva() on those paths fails here until it is added to the list (or to EXCLUDED with the reason).
Offline; never opens or touches the game.  py -I mod/Nioh3Training/tests/fight_resolved_test.py
"""
from pathlib import Path
import re
import sys

mod_root = Path(__file__).resolve().parents[2]
src = Path(__file__).resolve().parents[1] / 'src'
ROOTS = ['Nioh3Training_FightNow', 'Nioh3Training_FightNowChr', 'Nioh3Training_Summon']
EXCLUDED = {
    0x1CEE8C8: 'the row clear is optional: GaugeForceHide skips just that call when Grva is 0',
    0x31E0B2: 'CellCapSet byte-checks it (memcmp) before any write',
    0x31E0BB: 'CellCapSet byte-checks it (memcmp) before any write',
    0x85930: 'N3OnlineCheck: 0 = unknown, and then the refill does nothing',
    0x4751530: 'N3Items returns 0 without it; the refill only counts soul core uses with it for its log',
}

# Used only by functions that do without it: {address: (reason, {function: its check, in its source})}. Checked below: another function that uses the
# address, or a check that is gone, fails.
OPTIONAL = {
    0x4751490: ('PcFar: the camera is not readable, the player is put there and nobody waits', {'PcFar': r'g = Grva\(0x4751490\);.*?if \(!g \|\|[^;]*return -1\.0f;'}),
    0xDA7C0: ('without it N3EventScene says a scene runs, and PcReset asks N3EventSceneCheck first',
              {'N3EventSceneCheck': r'er = Grva\(0xDA7C0\);.*?ep = er \?[^;]*: 0;.*?ok = ep &&', 'N3EventScene': r'^\{\s*if \(N3EventSceneCheck\(\) != 1\) return 1;'}),
    0x3B3B1C: ('N3CameraReset returns 0: the camera follows as it did before', {'N3CameraReset': r'r = Grva\(0x3B3B1C\);\s*if \(!r\) return 0;'}),
    0x4751848: ('HsDb returns 0: the journey\'s own copy of the start point is left alone', {'HsDb': r'return Grva\(0x4751848\) && .*: 0;'}),
}


def strip(t):
    t = re.sub(r'/\*.*?\*/', ' ', t, flags=re.S)
    t = re.sub(r'//[^\n]*', ' ', t)
    t = re.sub(r'"(\\.|[^"\\\n])*"', '""', t)
    t = re.sub(r"'(\\.|[^'\\])'", "''", t)
    return re.sub(r'^\s*#[^\n]*(\\\n[^\n]*)*', ' ', t, flags=re.M)


def functions(text):
    out, n, i, last = {}, len(text), 0, 0
    while i < n:
        c = text[i]
        if c == '{':
            h = re.sub(r'__attribute__\s*\(\(.*?\)\)\s*$', '', text[last:i].strip(), flags=re.S).rstrip()
            name = None
            if h.endswith(')'):
                d, k = 0, len(h) - 1
                while k >= 0:
                    if h[k] == ')':
                        d += 1
                    elif h[k] == '(':
                        d -= 1
                        if d == 0:
                            break
                    k -= 1
                m = re.search(r'([A-Za-z_]\w*)\s*$', h[:k])
                if m and '=' not in h[:k]:
                    name = m.group(1)
            j, d = i + 1, 1
            while j < n and d:
                d += {'{': 1, '}': -1}.get(text[j], 0)
                j += 1
            if name:
                out.setdefault(name, []).append(text[i:j])
            i = last = j
            continue
        if c == ';':
            last = i + 1
        i += 1
    return out


raw = (mod_root / 'training' / 'training_session.h').read_text(encoding='utf-8')
header_dirs = [
    mod_root / 'common',
    mod_root / 'training',
    mod_root / 'frame_meter',
    mod_root / 'practice',
    mod_root / 'soul_cores',
    mod_root / 'boss_vitals',
    mod_root / 'boss_numbers',
    mod_root / 'negki_meter',
    mod_root / 'style_meter',
    mod_root / 'tools' / 'trips',  # c600c1086: the arena place engine Fight now calls synchronously (trips_access.h wrappers share its names)
]
files = [src / 'training.c']
for d in header_dirs:
    if d.is_dir():
        files += sorted(p for p in d.rglob('*.h') if not p.name.endswith('_gen.h') and 'tests' not in p.relative_to(mod_root).parts)  # not the tests' made-up functions
text = '\n'.join(strip(p.read_text(encoding='utf-8', errors='replace')) for p in files)
funcs = functions(text)
calls = {k: set(re.findall(r'\b([A-Za-z_]\w*)\b', ''.join(v))) for k, v in funcs.items()}
# Split Layout-2 call graph edges: DrPublish only wires callback pointers into the Trips tool's DrHost (does not invoke
# LoadGates on the Fight now thread), while DrStart invokes Nioh3DarkRealm.dll's XwStart synchronously via g_dr_p->Start.
calls['DrPublish'] = set()
# Same for the Trips split (c600c1086, 'the DarkRealm split pattern'): TpPublish only fills the Trips tool's host table (trips_fill.h).
calls['TpPublish'] = set()
if 'DrStart' in calls and 'XwStart' in funcs:
    calls['DrStart'].add('XwStart')
rvas = {k: {int(x, 16) for x in re.findall(r'\b(?:Grva|GrFn)\(\s*(0x[0-9A-Fa-f]+)\s*\)', ''.join(v))} for k, v in funcs.items()}
fails = 0
for r in ROOTS:
    if r not in funcs:
        print('FAIL: export %s not found in the source' % r); fails += 1
seen, stack = set(), list(ROOTS)
while stack:
    f = stack.pop()
    if f in seen or f not in funcs:
        continue
    seen.add(f)
    stack += [c for c in calls[f] if c in funcs and c not in seen]
reached = set().union(*(rvas[f] for f in seen))
m = re.search(r'#define FIGHT_RVAS\(X\)((?:[^\n]*\\\n)*[^\n]*)', raw)
listed = {int(x, 16) for x in re.findall(r'X\((0x[0-9A-Fa-f]+)\)', m.group(1))} if m else set()
if not m:
    print('FAIL: FIGHT_RVAS not found in training_session.h'); fails += 1
need = reached - set(EXCLUDED) - set(OPTIONAL)
for r, (why, users) in OPTIONAL.items():
    for f in sorted(k for k in funcs if r in rvas[k] and (k in seen or k in users)):
        if f not in users or not all(re.search(users[f], b, re.S) for b in funcs[f]):
            print('FAIL: %s uses Grva(0x%X) without the check that makes it optional (%s)' % (f, r, why)); fails += 1
    if r not in reached:
        print('FAIL: 0x%X is optional, but no Fight now / Summon path uses it any more (drop it)' % r); fails += 1
for r in sorted(need - listed):
    who = sorted(f for f in seen if r in rvas[f])
    print('FAIL: Grva(0x%X) is reached from the Fight now / Summon exports (%s) but missing from FIGHT_RVAS' % (r, ', '.join(who))); fails += 1
for r in sorted(listed - reached):
    print('FAIL: FIGHT_RVAS lists 0x%X but no Fight now / Summon path uses it any more (drop it)' % r); fails += 1
for r in sorted(listed & (set(EXCLUDED) | set(OPTIONAL))):
    print('FAIL: 0x%X is both listed and excluded' % r); fails += 1
# the gate must be the first thing each export does after its menu log line
for r in ROOTS:
    body = ''.join(funcs.get(r, ['']))
    head = body[:body.find(';', body.find('FightResolved')) + 1] if 'FightResolved' in body else ''
    if not head or head.count(';') > 2:
        print('FAIL: %s does not start with the FightResolved() gate' % r); fails += 1
print('%d functions reached, %d game addresses, %d listed, %d excluded, %d optional' % (len(seen), len(reached), len(listed), len(EXCLUDED), len(OPTIONAL)))
print('FAIL (%d)' % fails if fails else 'PASS')
sys.exit(1 if fails else 0)
