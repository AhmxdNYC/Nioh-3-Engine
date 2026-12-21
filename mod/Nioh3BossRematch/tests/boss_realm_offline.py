"""TASK #163556 (human #163541 / #156988): the Boss Match 'Dark Realm whole fight' row shows only for a boss that has a Dark Realm.

Checks, no game:
  1. src/rematch/boss_realm_gen.h (tools/bossai/gen_boss_realm.py) has every catalogue row id exactly once, values in {-1, 0, 1};
     a realm boss (Takeda Shingen R15FF, Yoritomo R7B35) is 1 and a boss with no realm event (Yagyu Jubei R1359) is 0.
  2. Not all-or-nothing: at least 10 rows flagged 1 and at least 10 not (the generator --check prints each boss with its files).
  3. G-br (rules 2 / 3 / 13): the Dark Realm rows are Training's Practice settings and live on Training's tab only. Boss Rematch
     lists none of them (no Pst* / RealmItem rows, no fight_realm_menu.h, no Nioh3Training_PracticeStat* / DarkRealm* lookups).
"""
from pathlib import Path
import re
import sys

root = Path(__file__).resolve().parents[1]
gen = (root / '..' / 'boss_rematch' / 'boss_realm_gen.h').read_text(encoding='utf-8')
cpp = (root / '..' / 'boss_rematch' / 'rematch.cpp').read_text(encoding='utf-8', errors='replace')
cat = [l.split('\t')[0] for l in (root / 'Nioh3BossRematch_bosses.tsv').read_text(encoding='utf-8').splitlines()
       if l and not l.startswith('#')][1:]

fails = []
rows = re.findall(r'\{"([^"]+)", (-?\d)\}', gen)
ids = [i for i, _ in rows]
val = {i: int(v) for i, v in rows}
if sorted(ids) != sorted(cat):
    fails.append('header ids != catalogue ids (missing %s, extra %s)' % (sorted(set(cat) - set(ids))[:5], sorted(set(ids) - set(cat))[:5]))
if len(ids) != len(set(ids)):
    fails.append('duplicate row ids in boss_realm_gen.h')
if any(v not in (-1, 0, 1) for v in val.values()):
    fails.append('value outside -1/0/1')
for i, want in (('R15FF', 1), ('R7B35', 1), ('R1359', 0)):
    if val.get(i) != want:
        fails.append('%s = %s, want %d' % (i, val.get(i), want))
if not 10 <= sum(v == 1 for v in val.values()) <= len(val) - 10:
    fails.append('realm count %d looks wrong (all or nothing)' % sum(v == 1 for v in val.values()))

for w in ('RowRealmItem', 'FightRealmItem', 'PstDarkRealmItem', 'PstChange', 'fight_realm_menu.h', 'Nioh3Training_PracticeStat',
          'Nioh3Training_DarkRealmEnterNow', 'Nioh3Training_BossHasRealm'):
    if w in cpp:
        fails.append('rematch.cpp still has the Training Dark Realm row piece %s' % w)
if (root / '..' / 'boss_rematch' / 'menu' / 'fight_realm_menu.h').exists():
    fails.append('boss_rematch/menu/fight_realm_menu.h is back')

print('boss_realm_offline: %d rows, realm %d, none %d, unknown %d' % (len(val), sum(v == 1 for v in val.values()),
      sum(v == 0 for v in val.values()), sum(v == -1 for v in val.values())))
for f in fails:
    print('FAIL', f)
print('ALL PASSED' if not fails else '%d FAILED' % len(fails))
sys.exit(1 if fails else 0)
