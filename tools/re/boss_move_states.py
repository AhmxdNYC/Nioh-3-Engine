r"""Seed Nioh3Training_boss_moves.tsv (Pick a move to repeat, user 2026-12-23) from old game logs.

    py -I tools/re/boss_move_states.py --game "<Nioh 3 folder>" [--out <tsv>] [--merge <existing tsv>] [--chr 810814]

Reads (read only):
  <game>\Mods\Training\Nioh3Training.log            ACTLOG lines: 'ACTLOG boss <actor> chr <chr>: action 0x.. (prev 0x.., ran N ms)'
  <game>\Nioh3Training.old.log, <game>\Nioh3Training.log   TokoyamiWatch lines: 'TOKOYAMI enter boss=<name> (chr <hex>, HP a/b ...' / 'TOKOYAMI exit'
State of each boss action when it started:
  dark_realm  = inside a TOKOYAMI enter .. exit window of that boss (the TokoyamiWatch log; its clock is matched to the Training log by
                counting midnight wraps back from the end of both files, which were written up to the same moment)
  low_hp      = after one of the boss's phase-change actions in the same boss life (actor): the names table rows whose state column says
                every 2000-series motion variant is seen only after it, user 2026-12-23 '3rd state at 1/3 HP, extra blue projectiles')
  regular     = neither
Columns: chr, action_id, regular, dark_realm, low_hp, ms_total, hp_min_pct (0 = unknown), phase (1 = phase-change action, 2 = not the
  boss's own action: never offered), name.
The mod (mod/shared/move_states.h) reads the same file, adds live counts, and keeps a name a person wrote.
"""
import argparse
import os
import re
import sys

PHASE = {}  # boss chr -> set of phase-change actions, from the names table (state column 'phase switch ...')
NAMES = {}  # boss chr -> {action id: name}
EXTRA = {}  # boss chr -> actions that are another layer (Demon of Pride 0x7530-0x7532)
DEFAULT_NAMES = os.path.join(os.environ.get('USERPROFILE', os.path.expanduser('~')), 'Nioh3-local', 'movelists', 'boss-move-names.tsv')


def load_names(path):
    """Nioh3-local\\movelists\\boss-move-names.tsv (2026-12-23 research: the game has no move-name text; labels from the action data + logs)."""
    for l in lines(path)[1:]:
        f = l.split('\t')
        if len(f) < 9:
            continue
        try:
            c, i = int(f[0]), int(f[2], 16)
        except ValueError:
            continue
        NAMES.setdefault(c, {})[i] = f[3].strip()[:63]
        if f[8].startswith('phase switch'):
            PHASE.setdefault(c, set()).add(i)
        if 'extra layer' in f[8]:
            EXTRA.setdefault(c, set()).add(i)  # not the boss's own action: phase 2 = never offered in the picker


def ts(s):
    h, m, x = s.split(':')
    return int(h) * 3600 + int(m) * 60 + float(x)


def lines(path):
    try:
        with open(path, encoding='utf-8', errors='replace') as f:
            return f.read().splitlines()
    except OSError:
        return []


def stamp(ls):
    """(absolute seconds, line) for every '[hh:mm:ss.mmm]' line; day wraps counted back from the end (the last line = day 0)."""
    out = []
    prev = None
    day = 0
    for l in reversed(ls):
        m = re.match(r'\[(\d\d:\d\d:\d\d\.\d+)\]', l)
        if not m:
            continue
        t = ts(m.group(1))
        if prev is not None and t > prev + 3600:
            day -= 1
        prev = t
        out.append((day * 86400 + t, l))
    out.reverse()
    return out


def dark_windows(paths):
    win = {}  # boss name -> [(enter, exit)]
    for p in paths:
        open_ = {}
        for t, l in stamp(lines(p)):
            m = re.search(r'TOKOYAMI (enter|exit) boss=([^(]+?) (?:\(|after|in )', l)
            if not m:
                continue
            kind, name = m.group(1), m.group(2).strip()
            if kind == 'enter' and name != 'none':
                open_ = {name: t}
            elif kind == 'exit' and open_:
                for n, o in open_.items():
                    win.setdefault(n, []).append((o, t))
                open_ = {}
    return win


def main(argv):
    ap = argparse.ArgumentParser()
    ap.add_argument('--game', required=True)
    ap.add_argument('--out')
    ap.add_argument('--chr', type=int, default=0)
    ap.add_argument('--names', default=DEFAULT_NAMES)
    a = ap.parse_args(argv)
    load_names(a.names)
    tr = os.path.join(a.game, 'Mods', 'Training', 'Nioh3Training.log')
    roots = [os.path.join(a.game, 'Nioh3Training.old.log'), os.path.join(a.game, 'Nioh3Training.log')]
    names = {}
    for t, l in stamp(lines(tr)):
        m = re.search(r'NATIVE SLOT [A-H]: handle \w+ chr (\d+)', l)
        m2 = re.search(r'AIDEC (.+?) \(chr (\d+)\)', l)
        if m2:
            names.setdefault(int(m2.group(2)), m2.group(1))
    win = dark_windows(roots)
    lo = min((o for w in win.values() for o, _ in w), default=None)
    hi = max((c for w in win.values() for _, c in w), default=None)
    rows = {}
    life = {}
    for t, l in stamp(lines(tr)):
        m = re.search(r'ACTLOG boss (\w+) chr (\d+): action (0x[0-9A-F]+) \(prev (0x[0-9A-F]+), ran (\d+) ms\)', l)
        if not m:
            continue
        actor, chr_, act, prev, ran = m.group(1), int(m.group(2)), int(m.group(3), 16), int(m.group(4), 16), int(m.group(5))
        if a.chr and chr_ != a.chr:
            continue
        key = (actor, chr_)
        if life.get('cur', {}).get(chr_) != actor:
            life.setdefault('cur', {})[chr_] = actor
            life.setdefault('phase', {})[key] = False
        if prev != 0xFFFFFFFF and (chr_, prev) in rows:
            rows[(chr_, prev)]['ms'] += ran
        nm = names.get(chr_, '')
        if nm in win and not (lo <= t <= hi + 600):
            continue  # this boss's Dark Realm is only known while the TokoyamiWatch log ran: other fights would count as regular
        dark = lo is not None and t >= lo and any(o <= t <= c for o, c in win.get(nm, []))
        low = life['phase'].get(key, False)
        r = rows.setdefault((chr_, act), {'n': [0, 0, 0], 'ms': 0})
        r['n'][2 if low else 1 if dark else 0] += 1
        if act in PHASE.get(chr_, ()):
            life['phase'][key] = True  # the phase change counts in the state before it; the moves after it are low-HP phase
    out = ['chr\taction_id\tregular\tdark_realm\tlow_hp\tms_total\thp_min_pct\tphase\tname']
    for c, d in NAMES.items():
        if a.chr and c != a.chr:
            continue
        for i in d:
            rows.setdefault((c, i), {'n': [0, 0, 0], 'ms': 0})
    for (c, i), r in sorted(rows.items()):
        if i in (0xFFFFFFFF,):
            continue
        name = NAMES.get(c, {}).get(i, '')
        out.append('%u\t0x%X\t%d\t%d\t%d\t%d\t0\t%d\t%s' % (c, i, r['n'][0], r['n'][1], r['n'][2], r['ms'], 1 if i in PHASE.get(c, ()) else 2 if i in EXTRA.get(c, ()) else 0, name))
    text = '\r\n'.join(out) + '\r\n'
    if a.out:
        with open(a.out, 'w', encoding='utf-8', newline='') as f:
            f.write(text)
    else:
        sys.stdout.write(text.replace('\r\n', '\n'))
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
