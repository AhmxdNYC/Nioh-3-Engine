r"""Boss -> chr Boss Match spawns (TASK #159640 / #159744). Subset of the boss brain census (tools/bossai/brain_census.py at
da9c7ce1f): only boss_chrs, the part static_bind.Binder and gen_boss_realm.py use. Inputs are private notes/ files, found through
static_bind.dpath (the repo root, then each --data root).
"""
import csv
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))  # py -I drops the script dir
from static_bind import dpath, dpath_opt  # noqa: E402

N = lambda *p: dpath('notes', *p)


def boss_chrs():
    """boss -> set of record keys (chara row +0x64) Boss Match spawns for it (#159640): the catalog placement's enemy-index key64
    (the mission enemy entry's chr, the value the live BTREE line logs); a boss with no catalog placement uses the chr of its
    roster rows in notes/auto-arena-bosses.csv (Fight in arena spawns S<chr>; name before ' (' = the boss, any case), the boss-record
    rows only when the name has any."""
    k64 = {}
    for r in csv.DictReader(open(N('rematch-enemy-index.csv'), encoding='utf-8')):
        k64.setdefault(r['placement_id'], int(r['key64']))
    roster, rec = {}, {}
    p = dpath_opt('notes', 'auto-arena-bosses.csv')
    if p:
        for r in csv.DictReader(open(p, encoding='utf-8')):
            if r['chr'].isdigit():
                nm = r['name'].split(' (')[0].lower()   # case-insensitive: catalog 'Tsurara-Onna' = roster 'Tsurara-onna' (#159744)
                exact = r['name'].lower() == nm          # 'Ninja Yoki' vs variant 'Ninja Yoki (open field)'
                roster.setdefault(nm, set()).add(int(r['chr']))
                if 'boss record' in r['source'] and 'no boss record' not in r['source']:
                    rec.setdefault(nm, []).append((exact, int(r['chr'])))
    # a roster chr placed as a boss record (+0x9C bit 0x04, auto_arena.py) beats a regular placement of the same name (#159744);
    # among several boss records the exactly-named one is the catalog boss, a ' (...)' variant spawns its own chr = its own row
    # (live tree follows the spawned chr, pc2 #159815: S597530 -> 8FC3015A, S530144 open field -> 1038C56B)
    for nm, lst in rec.items():
        ex = {c for e, c in lst if e}
        roster[nm] = ex or {c for _, c in lst}
    out = {}
    for b in csv.DictReader(open(N('rematch-all-bosses.csv'), encoding='utf-8')):
        if b['boss'] in out:
            continue
        k = k64.get(b['placement_id'] or '')
        out[b['boss']] = {k} if k is not None else roster.get(b['boss'].lower(), set())
    return out
