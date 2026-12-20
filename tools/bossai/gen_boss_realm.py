r"""Which Boss Match rows have a Dark Realm boss (TASK #163556, human #163541 / #156988; no boss list #87625).

    py -I tools/bossai/gen_boss_realm.py [--data <dir with data/ and notes/>]... [--check]

Writes mod/boss_rematch/boss_realm_gen.h (Boss Rematch builds ../boss_rematch/*.cpp; checked by
mod/Nioh3BossRematch/tests/boss_realm_offline.py): catalogue row id -> 1 (a boss of the row has a Dark Realm enter event in its own
action data), 0 (every boss of the row is resolved and none has one), -1 (a boss of the row could not be resolved to action data).
Same data rule as Training's fight-time check (darkrealm_game.h DrBossHasRealm -> autobind AbActorRealm -> actionsets column 5):
  1. boss -> the chr Boss Match spawns: brain_census.boss_chrs (catalog placement -> enemy-index key64, #159640), its chara row
     = the row whose record key (+0x64) is that chr (static_bind.Binder.bykey); no key row -> static_bind.Binder.char_id.
  2. chara row -> action-setting layers (static_bind.Binder.layers, human template rules included).
  3. layer -> every action file of that owner in mod/Nioh3Training/Nioh3Training_actionsets.tsv (+ the Binder's learned owner-less
     file), plus the files Training's autobind actually bound for that chr in a live fight (notes/auto-movelist/summary.tsv,
     notes/boss-brain-live.tsv: owner-less files such as Giant Toad 98A39544 or Yamagata's Yokai form 20FB1583 have no layer owner);
     realm = any of them has column 5 = 1 (tools/gen_actionsets.py: an action slot resolves to command 0xEA / 0x179).
--check prints each boss with its chr, layers and verdict, and compares with live Training autobind lines when a log is given.
Private inputs (not in the public tree, never committed): data/extract/lfm/archive_03 + archive_08, data/stage_names.tsv,
notes/{rematch-all-bosses.csv, rematch-enemy-index.csv, boss-names.csv, boss-action-bind-auto.tsv} (required) and
notes/{chara-key-settings.tsv, auto-arena-bosses.csv, auto-movelist/summary.tsv, boss-brain-live.tsv} (optional). Each --data root
is searched after this tree (static_bind.dpath); a missing required input stops the run before the header is touched. Not run by
fastrel: the committed header is the output.
"""
import argparse
import collections
import csv
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))  # py -I drops the script dir
import static_bind  # noqa: E402

ROOT = static_bind.ROOT
OUT = os.path.join(ROOT, 'mod', 'boss_rematch', 'boss_realm_gen.h')


def actionsets():
    by_owner, realm = collections.defaultdict(list), {}
    for ln in open(os.path.join(ROOT, 'mod', 'Nioh3Training', 'Nioh3Training_actionsets.tsv'), encoding='utf-8'):
        f = ln.rstrip('\n').split('\t')
        if ln.startswith('#') or len(f) < 4:
            continue
        k = f[0].upper()
        realm[k] = len(f) > 4 and f[4].strip() == '1'
        by_owner[f[1]].append(k)
    return by_owner, realm


def live_files():
    """chr -> action file keys (64 hex) Training's autobind bound in a live fight."""
    full = collections.defaultdict(set)
    for ln in open(os.path.join(ROOT, 'mod', 'Nioh3Training', 'Nioh3Training_actionsets.tsv'), encoding='utf-8'):
        if not ln.startswith('#'):
            k = ln.split('	', 1)[0].upper()
            full[k[:8]].add(k)
    out = collections.defaultdict(set)
    for name, col in (('auto-movelist/summary.tsv', 'files'), ('boss-brain-live.tsv', 'files')):
        p = static_bind.dpath_opt('notes', *name.split('/'))
        if not p:
            continue
        for r in csv.DictReader(open(p, encoding='utf-8'), delimiter='	'):
            if not (r.get('chr') or '').isdigit():
                continue
            for f in (r.get(col) or '').split('+'):
                f = f.strip().upper()
                if len(f) >= 8:
                    out[int(r['chr'])].update(full.get(f[:8], set()) if len(f) < 64 else {f})
    return out


LIVE = None


def boss_realm(bd, by_owner, realm, boss, placement):
    """-> (verdict 1/0/-1, chr, layers, files)"""
    global LIVE
    if LIVE is None:
        LIVE = live_files()
    ks = bd.chrs.get(boss, set())
    rows = sorted({bd.bykey[k] for k in ks if bd.bykey.get(k) in bd.chara})
    if not rows:
        cid, _ = bd.char_id(boss, placement)
        rows = [cid] if cid is not None else []
    lay, files = [], sorted({f for k in ks for f in LIVE.get(k, ())})
    if not rows and not files:
        return -1, '', [], []
    for cid in rows:
        for n in bd.layers(cid):
            if n not in lay:
                lay.append(n)
    for n in lay:
        fs = list(by_owner.get(n, []))
        if n in bd.primary and bd.primary[n] not in fs:
            fs.append(bd.primary[n])
        files += [f for f in fs if f not in files]
    if not files:
        return -1, '+'.join(str(k) for k in sorted(ks)), lay, files
    return (1 if any(realm.get(f) for f in files) else 0), '+'.join(str(k) for k in sorted(ks)), lay, files


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--data', action='append', default=[], help='dir holding the private data/ and notes/ inputs (repeatable)')
    ap.add_argument('--check', action='store_true')
    a = ap.parse_args()
    bd = static_bind.Binder(extra_roots=a.data)
    by_owner, realm = actionsets()
    place = {}
    for r in csv.DictReader(open(static_bind.dpath('notes', 'rematch-all-bosses.csv'), encoding='utf-8')):
        place.setdefault(r['boss'], r['placement_id'])
    cat = [r for r in csv.reader(open(os.path.join(ROOT, 'mod', 'Nioh3BossRematch', 'Nioh3BossRematch_bosses.tsv'), encoding='utf-8'),
                                 delimiter='\t') if r and not r[0].startswith('#')]
    h = cat[0]
    memo, out, cnt = {}, [], collections.Counter()
    for row in cat[1:]:
        d = dict(zip(h, row))
        names = [n.strip() for n in d.get('boss', '').split(';') if n.strip() and n.strip() != '-']
        vs = []
        for n in names:
            if n not in memo:
                memo[n] = boss_realm(bd, by_owner, realm, n, place.get(n, ''))
            vs.append(memo[n][0])
        v = 1 if 1 in vs else (0 if vs and all(x == 0 for x in vs) else -1)
        cnt[v] += 1
        out.append((d['id'], v, ';'.join(names)))
    if a.check:
        for n, (v, ks, lay, files) in sorted(memo.items()):
            print('%-28s %2d chr %-14s %-44s %s' % (n, v, ks or '-', '+'.join(lay) or '-', '+'.join(f[:8] + ('*' if realm.get(f) else '') for f in files) or '-'))
    lines = ['// Generated by tools/bossai/gen_boss_realm.py (TASK #163556); do not edit. Catalogue row id -> Dark Realm:',
             '// 1 = a boss of the row has a Dark Realm enter event in its own action data, 0 = none of its bosses has one,',
             '// -1 = a boss of the row has no resolved action data. Same rule as Training darkrealm_game.h (actionsets column 5).',
             '#pragma once', '#include <string.h>',
             'struct BossRealmRow { const char* id; signed char realm; };', 'static const BossRealmRow kBossRealm[] = {']
    lines += ['    {"%s", %d},  // %s' % (i, v, n.replace('*/', '') or '-') for i, v, n in out]
    lines += ['};', 'static inline int BossRealmOf(const char* id) {',
              '    for (const BossRealmRow& r : kBossRealm) if (!strcmp(r.id, id)) return r.realm;',
              '    return -1;', '}', '']
    open(OUT, 'w', encoding='utf-8', newline='\n').write('\n'.join(lines))
    print('%d rows: realm %d, none %d, unknown %d -> %s' % (len(out), cnt[1], cnt[0], cnt[-1], os.path.relpath(OUT, ROOT)))


if __name__ == '__main__':
    main()
