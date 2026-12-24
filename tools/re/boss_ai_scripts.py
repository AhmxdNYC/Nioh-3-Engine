r"""Boss AI scripts -> the attacks each boss's AI can actually pick (user 2026-12-23, read only, stdlib only).

    py -I tools/re/boss_ai_scripts.py --game "<Nioh 3 folder>" --out <folder> [--names <boss-move-names.tsv>] [--seed <tsv>]
                                      [--moves <Nioh3Training_boss_moves.tsv>] [--logs <log> ...]

Writes into --out: one <boss>.txt per boss (human readable), all-bosses.tsv, index.txt; with --seed also a Nioh3Training_boss_moves.tsv
(Pick a move to repeat) whose 'script' column says which moves the AI really uses. Game data never leaves the game folder except as these
derived lists (ids, counts, labels).

How a Nioh 3 boss picks a move (static, game v3.0.2, archive_02 + archive_01; offsets from Nioh3.v300 dump):
 1. Behaviour trees: the character AI container (archive_02, u32 3 + 3 TB1G entries, each a KTBT tree; parser 0x257F68, layout in
    mod/training/boss_ai/boss_tree.h). Leaf kind 0x4A2EF4C2 has 2 values (weight, plan number); its factory (8E7DCF) stores
    plan = value - 1 (proven in code). Entry 0 = the tree that picks fresh moves, entry 2 = the one that picks follow-ups (combo
    continuations) - inferred from what they reference (Demon of Pride: 0x4E85/0x4E86 after 0x4E84 only in entry 2).
 2. Plan table: archive_02 file, u32 5 + 5 tables (tag 0x20042200, u32 count, records):
      t0 0x24 B   behaviour modes (not used here)
      t1 0x30 B   acts: +0 idx, +4 AI input id, +0xC action id, +0x1C follow-up action, +0x20 variant action
      t2 0x44 B   plans: +4 weight, +6 act index (-1 = none), +8/+0xC distance min/max (-1 = none), +0x1A recast (frames, /60 = s,
                  read by the cooldown code FC3860 in v2.02), +0x20 flags (0x2000 = red / unblockable warning: 0xA771D9 tests it),
                  +0x24 group (plans of one group chain together), +0x28 name hash
      t4 0x0C B   direct actions: idx, action id, plan name hash (the follow-up plans with no act: Demon of Pride 0x18B7 after 0x4ED4)
    The AI's weighted pick (0x920D40) walks these plans ([ai+0x2068], count u8 [ai+0x2080]) with per-plan weights at [ai+0x900] and the
    recast timers at [ai+0x1520] (proven in code); the chosen plan's act index (0xA77234 / 0xA772B8) starts it.
 3. The act does not start an action by itself: its AI input id goes through the boss's move file (archive_01, sub-table 3 = transitions,
    0x80 B: +0 target action, +0x10 input id (0xFFFF = automatic), +0x20 up to 5 condition flags). One input can lead to several actions
    by condition: Demon of Pride input 0x97 -> 0x4E54, or 0x4EE8 when flag 0x4CE is on (his blue-fire phase, matches 23/23 logged fights).
    So the scripted actions of a boss = every transition target of every input its plans use, plus the acts' own / variant / follow-up
    actions, the direct actions, and what those chain into (row +0xE0 = next action when it ends).
 4. Binding: plan file -> move file = the move file that holds every action the plan names (unique for most bosses); AI container ->
    plan file = the container whose plan numbers fit the plan count (greedy best coverage); move file -> boss character = --names table,
    tools/gen_boss_move_facts.py BOSSES and the AUTOBIND lines of the Training logs.
Bosses with no plan table in the files (Nue, Feathered Demon, Ryomen Sukuna, Yoshitsune ...): the fallback list = every action an AI input
can start through the move file's transitions (+ chains). Marked 'fallback' everywhere.
"""
import argparse
import collections
import os
import re
import struct
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, '..'))
import n3lfm  # noqa: E402
import yoritomo_move_facts as YF  # noqa: E402

TAG = 0x20042200
# internal move-file names (Nioh3Training_actionsets.tsv) -> English, for move files with no known boss character
CE_NAMES = {'CE_SAKIMORI_00': 'Sakimori (yokai)', 'CE_ONMORAKI_00': 'Onmoraki', 'CE_SHOSETSU_00': 'Yui Shosetsu', 'CE_SHUSHINKI_00': 'Shushinki',
            'CN_SOUJI': 'Okita Soji', 'CN_JUBE': 'Yagyu Jubei', 'CN_HIRUKO': 'Hiruko', 'CE_KAPPA_00': 'Kappa', 'CN_SHINGEN': 'Takeda Shingen (human)',
            'CE_YAMABIKO_00': 'Yamabiko', 'CE_YAMAINU_00': 'Yamainu', 'CE_YAGYOHEI_00': 'Yagyo soldier', 'CE_ICHIMOKUREN_00': 'Ichimokuren',
            'CE_RAIJU_00': 'Raiju', 'CE_HANBE_00': 'Takenaka Hanbei', 'CE_JIGOKUBACHI_00': 'Jigokubachi', 'CE_NINGYO_00': 'Ningyo',
            'CE_NURIBOTOKE_01': 'Nuribotoke (second move file)', 'CE_NOZUCHI_00': 'Nozuchi', 'CN_MASAKAGE': 'Yamagata Masakage',
            'CN_HIMIKO': 'Himiko', 'CN_KUNIMATU': 'Tokugawa Kunimatsu', 'CN_SHINSAKU': 'Takasugi Shinsaku', 'CE_OTENGU_00': 'Great Tengu',
            'CE_MIKOSHI_00': 'Mikoshi Nyudo', 'CE_OTOROSHI_00': 'Otoroshi', 'CE_YORITOMO_00': 'Minamoto no Yoritomo', 'CE_YOSHINOBU_00': 'Tokugawa Yoshinobu',
            'CE_HINOENMA_00': 'Hino-enma', 'CE_SHINGEN_00': 'Takeda Shingen'}
LEAF_PLAN = 0x4A2EF4C2
REC = 0x150


def u16(d, o): return struct.unpack_from('<H', d, o)[0]
def s16(d, o): return struct.unpack_from('<h', d, o)[0]
def u32(d, o): return struct.unpack_from('<I', d, o)[0]
def s32(d, o): return struct.unpack_from('<i', d, o)[0]


def container(d):
    n = u32(d, 0)
    return [d[u32(d, 4 + 8 * i):u32(d, 4 + 8 * i) + u32(d, 8 + 8 * i)] for i in range(n)]


def table(x, size):
    if len(x) < 8 or u32(x, 0) != TAG:
        return []
    n = u32(x, 4)
    return [x[8 + size * i:8 + size * (i + 1)] for i in range(n)]


# ---------------- KTBT trees ----------------
def ktbt(d):
    k = d.find(b'KTBT')
    if k < 0:
        return None
    p = k + 16
    cnt = u32(d, p); p += 4
    nodes = []
    for i in range(cnt):
        fl, kind = struct.unpack_from('<II', d, p); p += 8
        if fl & 4: p += 4
        if fl & 0x10: p += 4
        parent, cap, n = struct.unpack_from('<III', d, p); p += 12
        vals = list(struct.unpack_from('<%dI' % n, d, p)); p += 4 * n
        if fl & 2:
            L = u32(d, p); p += 4 + L
        if fl & 8:
            m = u32(d, p); p += 4 + 4 * m
        nodes.append((kind, parent, vals))
    return nodes


def leaves(cont):
    """{tree entry: {plan index (0-based): [weights]}} of one AI container."""
    out = {}
    for j, x in enumerate(container(cont)):
        t = ktbt(x) or []
        m = out.setdefault(j, {})
        for kind, parent, vals in t:
            if kind == LEAF_PLAN and len(vals) == 2:
                m.setdefault(vals[1] - 1, []).append(vals[0])
    return out


# ---------------- plan files ----------------
def plan_file(d):
    e = container(d)
    acts = [dict(idx=r[0], inp=u32(r, 4), act=u32(r, 0xC), next=u32(r, 0x1C), alt=u32(r, 0x20)) for r in table(e[1], 0x30)]
    plans = [dict(idx=r[0], w=u16(r, 4), act=s16(r, 6), dmin=s32(r, 8), dmax=s32(r, 0xC), recast=u16(r, 0x1A), flags=u16(r, 0x20),
                  group=s16(r, 0x24), hash=u32(r, 0x28)) for r in table(e[2], 0x44)]
    direct = [dict(idx=u32(r, 0), act=u32(r, 4), hash=u32(r, 8)) for r in table(e[4], 0xC)] if len(e) > 4 else []
    return dict(acts=acts, plans=plans, direct=direct)


def ok_id(v): return v not in (0, 0xFFFF, 0xFFFFFFFF)


def plan_actions(pf):
    s = set()
    for a in pf['acts']:
        for v in (a['act'], a['next'], a['alt']):
            if ok_id(v): s.add(v)
    for x in pf['direct']:
        if ok_id(x['act']): s.add(x['act'])
    return s


# ---------------- move files ----------------
def move_file(d):
    """rows {action: motion, next, trans (transition indexes this action can take)}, transitions [target, input, conds]."""
    st = [(u32(d, 4 + 8 * k), u32(d, 8 + 8 * k)) for k in range(16)]
    o0, s0 = st[0]
    o1, s1 = st[1]
    na = s1 // REC
    sizes = struct.unpack_from('<%dH' % na, d, o0 + 64)
    p = o0 + s0 - sum(sizes)
    rows = {}
    for i in range(na):
        o = o1 + i * REC
        w = struct.unpack_from('<%dH' % (sizes[i] // 2), d, p); p += sizes[i]
        nh = w[0]; nt = w[1 + nh] if 1 + nh < len(w) else 0  # packed record: [n hitboxes][m transitions] (all 427 move files)
        rows[u16(d, o + 0xC)] = dict(motion=u16(d, o + 0x20), next=u16(d, o + 0xE0), trans=list(w[2 + nh:2 + nh + nt]))
    o3, s3 = st[3]
    trans = []
    for i in range(s3 // 0x80):
        o = o3 + i * 0x80
        conds = [c for c in struct.unpack_from('<5H', d, o + 0x20) if c not in (0xFFFF, 0)]
        trans.append(dict(tgt=u16(d, o), inp=u16(d, o + 0x10), conds=conds))
    return rows, trans


def facts(d):
    with tempfile.NamedTemporaryFile(delete=False, suffix='.bin') as f:
        f.write(d); tmp = f.name
    try:
        return {int(x['action'], 16): x for x in YF.facts(tmp)}
    finally:
        os.unlink(tmp)


def dmg_of(fx):
    w = fx.get('windows', '') if fx else ''
    pw = [tuple(int(v) for v in m) for m in re.findall(r'\((\d+)/(\d+)\)', w)]
    return sum(p for p, e in pw), sum(e for p, e in pw)


# ---------------- logs ----------------
ACT = re.compile(r'ACTLOG boss (\w+) chr (\d+): action (0x[0-9A-F]+) \(prev (0x[0-9A-F]+), ran (\d+) ms\)')
BIND = re.compile(r'chr (\d+): FINAL (\S+) \(\d+%, \d+ rows\) file ([0-9A-F]{64})')


def read_logs(paths):
    seen = collections.defaultdict(collections.Counter); binds = {}; lives = collections.defaultdict(list)
    for p in paths:
        try:
            fh = open(p, encoding='utf-8', errors='replace')
        except OSError:
            continue
        with fh:
            for ln in fh:
                m = ACT.search(ln)
                if m:
                    seen[int(m[2])][int(m[3], 16)] += 1
                    lives[(p, m[1], int(m[2]))].append(int(m[3], 16))
                    continue
                m = BIND.search(ln)
                if m:
                    binds[int(m[1])] = '/' + m[3][:2] + '/' + m[3][2:]
    return seen, binds, lives


def phase_check(lives, chrs, phase, base):
    """Logs agree that the flagged actions are a one-way state: in every boss life, no flagged action before the first one, and no base
    version of a flagged input after it. Returns (lives with the state, lives that break the rule); (0, 0) = no log."""
    ok = bad = 0
    for (p, actor, c), seq in lives.items():
        if c not in chrs:
            continue
        first = next((i for i, a in enumerate(seq) if a in phase), None)
        if first is None:
            continue
        if any(a in base for a in seq[first + 1:]):
            bad += 1
        else:
            ok += 1
    return ok, bad


# ---------------- main analysis ----------------
def analyse(game, names_tsv, log_paths, moves_tsv):
    L = n3lfm.Lfm(game)
    movesets, plans, conts = {}, {}, {}
    for path in sorted(L.index):
        e = L.index[path]
        arc = os.path.basename(e[0]) if len(e) > 1 else 'loose'
        if arc not in ('archive_01.bin', 'archive_02.bin'):
            continue
        d = L.get(path)
        if not d or len(d) < 0x100:
            continue
        if arc == 'archive_01.bin':
            if u32(d, 0) == 16 and u16(d, 0x84 + 6) == REC and u16(d, 0x84 + 16) == 0x80:
                movesets[path] = d
        elif u32(d, 0) == 5 and d.find(struct.pack('<I', TAG)) == 0x2C:
            plans[path] = plan_file(d)
        elif u32(d, 0) == 3 and d[0x1C:0x20] == b'TB1G':
            conts[path] = leaves(d)
    ms_rows = {p: move_file(d) for p, d in movesets.items()}
    ms_ids = {p: set(r[0]) for p, r in ms_rows.items()}
    # plan file -> move file
    p2m = {}
    for q, pf in plans.items():
        s = plan_actions(pf)
        if not s:
            continue
        cands = sorted((len(ms_ids[m]), m) for m in ms_ids if s <= ms_ids[m])
        p2m[q] = (cands[0][1] if cands else None, len(cands))
    # AI container -> plan file (greedy coverage)
    pairs = []
    for c, lv in conts.items():
        ref = set(k for t in lv.values() for k in t)
        if not ref:
            continue
        mx = max(ref)
        for q, pf in plans.items():
            n = len(pf['plans'])
            if n and mx < n:
                pairs.append((len(ref) / n, -(n - 1 - mx), c, q))
    pairs.sort(reverse=True)
    c2p, used = {}, set()
    for cov, gap, c, q in pairs:
        if c in c2p or q in used:
            continue
        c2p[c] = (q, cov); used.add(q)
    p2c = {q: (c, cov) for c, (q, cov) in c2p.items()}
    # characters
    chars = {}  # chr -> (name, move file)
    try:
        import gen_boss_move_facts as GB
        for c, f in GB.BOSSES.items():
            chars[c] = (GB.NAMES.get(c) or '', '/' + f)
    except Exception:
        pass
    label = {}
    if names_tsv and os.path.exists(names_tsv):
        for ln in open(names_tsv, encoding='utf-8'):
            f = ln.rstrip('\n').split('\t')
            if len(f) < 18 or f[0] == 'chr':
                continue
            c = int(f[0]); chars[c] = (f[1], f[17] or chars.get(c, ('', ''))[1]); label[(c, int(f[2], 16))] = f[3]
    seen, binds, lives = read_logs(log_paths)
    states = {}
    if moves_tsv and os.path.exists(moves_tsv):
        for ln in open(moves_tsv, encoding='utf-8', errors='replace'):
            f = ln.rstrip('\r\n').split('\t')
            if len(f) < 8 or f[0] == 'chr':
                continue
            try:
                c, a, t = int(f[0]), int(f[1], 16), int(f[2]) + int(f[3]) + int(f[4])
            except ValueError:
                continue
            if t: seen[c][a] = max(seen[c][a], t)
            states.setdefault(c, {})[a] = (int(f[2]), int(f[3]), int(f[4]))
    for c, f in binds.items():
        if c not in chars or not chars[c][1]:
            chars[c] = (chars.get(c, ('', ''))[0], f)
    return dict(states=states, lives=lives, L=L, movesets=movesets, ms_rows=ms_rows, plans=plans, conts=conts, p2m=p2m, p2c=p2c, chars=chars, label=label, seen=seen)


def boss_script(A, msp, chrs=()):
    """The scripted move list of one move file: list of move dicts + info."""
    rows, trans = A['ms_rows'][msp]
    fx = facts(A['movesets'][msp])
    qs = sorted(q for q, (m, n) in A['p2m'].items() if m == msp)
    q = qs[0] if qs else None
    info = dict(plan=' + '.join(qs) if qs else None, plan_cands=A['p2m'][q][1] if q else 0, cont=None, cov=0.0, mode='fallback', nplans=len(qs))
    moves = {}  # action -> dict
    def add(a, **kw):
        if not ok_id(a) or a not in rows:
            return None
        m = moves.setdefault(a, dict(id=a, plans=[], inputs=set(), conds=set(), how=set(), weight=0, recast=None, red=0, trees=set(), group=None, dmin=None, dmax=None))
        for k, v in kw.items():
            if k == 'how': m['how'].add(v)
        return m
    inputs = {}
    for q in qs:
        info['mode'] = 'plan table'
        pf = A['plans'][q]
        cont = A['p2c'].get(q)
        lv = A['conts'][cont[0]] if cont else {}
        if cont: info['cont'], info['cov'] = cont
        for p in pf['plans']:
            trees = {j for j, t in lv.items() if p['idx'] in t}
            wts = [w for j, t in lv.items() for w in t.get(p['idx'], [])]
            tgt = []
            if p['act'] >= 0 and p['act'] < len(pf['acts']):
                a = pf['acts'][p['act']]
                inputs.setdefault(a['inp'], []).append(p)
                tgt = [(a['act'], 'act'), (a['alt'], 'variant'), (a['next'], 'follow-up')]
            for d in pf['direct']:
                if d['hash'] == p['hash']:
                    tgt.append((d['act'], 'direct'))
            for v, how in tgt:
                m = add(v, how=how)
                if m is None:
                    continue
                m['plans'].append(p['idx']); m['trees'] |= trees
                m['weight'] = max(m['weight'], max(wts) if wts else p['w'])
                m['recast'] = p['recast'] if m['recast'] is None else min(m['recast'], p['recast'])
                m['red'] |= 1 if p['flags'] & 0x2000 else 0
                if p['group'] >= 0: m['group'] = p['group']
                if p['dmin'] >= 0: m['dmin'] = p['dmin'] if m['dmin'] is None else min(m['dmin'], p['dmin'])  # user 2026-12-23 move list panel
                if p['dmax'] >= 0: m['dmax'] = p['dmax'] if m['dmax'] is None else max(m['dmax'], p['dmax'])
    q = qs[0] if qs else None
    # reachability over the move file's own transition lists: from idle, every transition whose input the AI uses (all inputs in
    # fallback mode) or that is automatic (input 0xFFFF) and specific to the action (transitions shared by most actions are the
    # generic hit reactions / deaths, not AI choices)
    share = collections.Counter(t for r in rows.values() for t in set(r['trans']))
    shared = {t for t, n in share.items() if n > 0.4 * len(rows)}
    use = (lambda inp: inp in inputs) if q else (lambda inp: inp != 0xFFFF)
    todo = ([0x2] + [a for a in list(moves)]) if q else list(rows)  # fallback: any action the boss can be in
    done = set()
    edges = []
    while todo:
        x = todo.pop()
        if x in done or x not in rows:
            continue
        done.add(x)
        for ti in rows[x]['trans']:
            if ti >= len(trans):
                continue
            t = trans[ti]
            if t['inp'] != 0xFFFF and use(t['inp']):
                how = 'input'
            elif t['inp'] == 0xFFFF and ti not in shared and t['tgt'] not in (0, 2):
                how = 'follow-up'
            else:
                continue
            m = add(t['tgt'], how=how)
            if m is None:
                continue
            m['conds'].add(tuple(sorted(t['conds'])))
            edges.append((x, t['tgt'], tuple(t['conds'])))
            if how == 'input':
                m['inputs'].add(t['inp'])
                if not m['plans'] and q and t['inp'] in inputs:
                    ps = inputs[t['inp']]
                    m['plans'] = [p['idx'] for p in ps]; m['weight'] = max(p['w'] for p in ps)
                    m['recast'] = min(p['recast'] for p in ps); m['red'] |= any(p['flags'] & 0x2000 for p in ps)
            todo.append(t['tgt'])
        n = rows[x]['next']
        if ok_id(n) and n in rows and n not in (0, 2):
            if add(n, how='chain') is not None:
                todo.append(n); edges.append((x, n, ()))
    # state flags: a condition flag that splits one input into two different targets
    flagged = collections.Counter()
    for t in trans:
        if t['inp'] in inputs or (not q and t['inp'] != 0xFFFF):
            for c in t['conds']: flagged[c] += 1
    split = set()
    byin = collections.defaultdict(list)
    for t in trans:
        if t['inp'] != 0xFFFF and t['tgt'] in moves:
            byin[t['inp']].append(t)
    for inp, ts in byin.items():
        with_c = collections.defaultdict(set)
        for t in ts:
            for c in t['conds']: with_c[c].add(t['tgt'])
        allt = {t['tgt'] for t in ts}
        for c, tg in with_c.items():
            other = {t['tgt'] for t in ts if c not in t['conds']}
            if tg and other and not (tg & other) and len(allt) > 1:
                split.add(c)
    # a flag that only ever gates attack variants (never also the base) = alternate phase; the most common one wins
    phase_flag = None
    for c in sorted(split, key=lambda c: -sum(1 for ts in byin.values() for t in ts if c in t['conds'])):
        phase_flag = c; break
    # alternate state: every way into the action needs the state flag, or comes from an action already in that state (combo parts)
    phase = set()
    if phase_flag is not None:
        into = collections.defaultdict(list)
        for src, tgt, cs in edges:
            if src != tgt: into[tgt].append((src, cs))
        phase = {t for t, es in into.items() if any(phase_flag in cs for _, cs in es)
                 and all(phase_flag in cs or src in (0, 2) for src, cs in es if phase_flag in cs or src not in (0, 2)) }
        phase = {t for t, es in into.items() if es and all(phase_flag in cs for _, cs in es if _ in (0, 2)) and any(phase_flag in cs for _, cs in es)}
        changed = True
        while changed:
            changed = False
            for t, es in into.items():
                if t in phase or not es:
                    continue
                if all(phase_flag in cs or src in phase for src, cs in es):
                    phase.add(t); changed = True
    for a, m in moves.items():
        f = fx.get(a, {})
        m['attack'] = bool(f.get('attack') or f.get('hits') or f.get('spawns'))
        m['hits'] = f.get('hits') or 0
        m['unblockable'] = int(f.get('unblockable') or 0)
        m['phys'], m['elem'] = dmg_of(f)
        m['spawns'] = bool(f.get('spawns'))
        m['motion'] = rows[a]['motion']
        m['state'] = 'phase' if a in phase else 'regular'
    base = set()
    if phase_flag is not None:
        for src, tgt, cs in edges:
            if src in (0, 2) and phase_flag not in cs and tgt not in phase:
                base.add(tgt)
        fl_in = {t['inp'] for t in trans if phase_flag in t['conds'] and t['inp'] != 0xFFFF}
        base = {b for b in base if any(t['tgt'] == b and t['inp'] in fl_in for t in trans)}
    pa = {a for a in phase if moves[a]['attack']}
    # check against the move-state counts of your fights (Nioh3Training_boss_moves.tsv: regular / Dark Realm / low-HP phase, the low-HP
    # phase counted from the boss's own phase-change action): the flagged moves must be seen almost only in the low-HP phase
    tot = low = 0
    for c in chrs:
        for a in pa:
            r = A['states'].get(c, {}).get(a)
            if r: tot += sum(r); low += r[2]
    info['phase_check'] = (low, tot)
    info['phase_ok'] = tot >= 5 and low >= 0.8 * tot
    info['phase_flag'] = phase_flag
    info['split_flags'] = sorted(split)
    unused = sorted(a for a, f in fx.items() if a not in moves and (f.get('attack') or f.get('hits') or f.get('spawns')))
    return moves, info, unused, fx


def make_label(m, name=None):
    if name:
        return name
    parts = []
    if m['hits']:
        parts.append('%d-hit attack' % m['hits'])
    elif m['spawns']:
        parts.append('projectile / spawned attack')
    elif m['attack']:
        parts.append('attack')
    else:
        parts.append('move (no hit)')
    if m['phys'] or m['elem']:
        parts.append('%d%%%s' % (m['phys'], (' +%d element' % m['elem']) if m['elem'] else ''))
    if m['unblockable'] or m['red']:
        parts.append('RED unblockable')
    if m['spawns'] and m['hits']:
        parts.append('+ projectile')
    return ', '.join(parts)


def main(argv):
    ap = argparse.ArgumentParser()
    ap.add_argument('--game', required=True)
    ap.add_argument('--out', required=True)
    ap.add_argument('--names')
    ap.add_argument('--moves', help='existing Nioh3Training_boss_moves.tsv (seen counts)')
    ap.add_argument('--seed', help='write a Nioh3Training_boss_moves.tsv with the script column here')
    ap.add_argument('--logs', nargs='*', default=[])
    ap.add_argument('--plans', help='write Nioh3Training_boss_plans.tsv (Shift + M move list panel: hits, red, weight, recast, distance, boss name) here')
    a = ap.parse_args(argv)
    A = analyse(a.game, a.names, a.logs, a.moves)
    os.makedirs(a.out, exist_ok=True)
    by_file = collections.defaultdict(list)
    for c, (n, f) in A['chars'].items():
        if f in A['movesets']:
            by_file[f].append((c, n))
    for q, (m, n) in A['p2m'].items():  # plan files whose move file has no known character
        if m and m not in by_file:
            by_file[m] = []
    ce = {}
    try:
        for ln in open(os.path.join(a.game, 'Mods', 'Training', 'Nioh3Training_actionsets.tsv'), encoding='utf-8', errors='replace'):
            f = ln.split('\t')
            if len(f) > 1 and len(f[0]) == 64:
                ce['/' + f[0][:2] + '/' + f[0][2:]] = f[1]
    except OSError:
        pass
    allrows, index, seed, plans = [], [], [], []
    for f, chars in sorted(by_file.items(), key=lambda x: (x[1][0][1] if x[1] else 'zz' + x[0])):
        moves, info, unused, fx = boss_script(A, f, [c for c, _ in chars])
        code = ce.get(f, '?')
        name = chars[0][1] if chars else (CE_NAMES.get(code) or (code if code not in ('?', '-') else '(unnamed move file %s)' % f[1:12].replace('/', '')))
        chr_list = ','.join(str(c) for c, _ in chars) or '-'
        seen = collections.Counter()
        for c, _ in chars: seen.update(A['seen'].get(c, {}))
        atk = [m for m in moves.values() if m['attack']]
        seen_atk = {x for x in seen if fx.get(x, {}).get('attack') or fx.get(x, {}).get('hits')}
        fn = {x for x in seen_atk if x not in moves}
        index.append('%-32s chr %-28s %-10s %3d scripted attacks, %3d unused attack rows, log check: %s' % (
            name, chr_list, info['mode'], len(atk), len(unused),
            ('%d logged attacks, %d not in the script %s' % (len(seen_atk), len(fn), ' '.join('0x%X' % x for x in sorted(fn)))) if seen_atk else 'no log'))
        safe = re.sub(r'[^A-Za-z0-9 &.-]+', '_', name).strip()
        with open(os.path.join(a.out, safe + '.txt'), 'w', encoding='utf-8', newline='\r\n') as o:
            o.write('%s  (character %s)\n' % (name, chr_list))
            o.write('Move file %s\n' % f)
            if info['plan']:
                o.write('AI plan table %s (%d move files fit it%s), behaviour trees %s (plan coverage %.0f%%)\n' % (
                    info['plan'], info['plan_cands'], '' if info['plan_cands'] == 1 else ': smallest one used', info['cont'] or 'not found', 100 * info['cov']))
                o.write('Source: the boss AI scripts (plan table + behaviour trees + the move file transitions). Static read, not tested in game.\n')
            else:
                o.write('No AI plan table for this move file in the game folder: FALLBACK list = every action an AI input can start in the move file.\n')
            if info['phase_flag'] is not None:
                low, tot = info['phase_check']
                o.write('Condition flag 0x%X splits some AI inputs into two versions of a move. %s\n' % (info['phase_flag'],
                    ('Your fights agree it is the boss\'s later phase: %d of %d uses of those moves came after its phase change. Rows marked "phase2".' % (low, tot)) if info['phase_ok']
                    else ('Your fights do not tie it to a phase (%d of %d uses after a phase change): rows marked "cond" need that condition, meaning unknown.' % (low, tot)) if tot
                    else 'No fight log with those moves yet: rows marked "cond" need that condition (meaning not proven).'))
            o.write('\nState   Id      Hits  Dmg%%   Wt  Recast  How             Label\n')
            for m in sorted(moves.values(), key=lambda m: (m['state'] != 'regular', not m['attack'], m['id'])):
                if not m['attack']:
                    continue
                nm = next((A['label'].get((c, m['id'])) for c, _ in chars if A['label'].get((c, m['id']))), None)
                lab = make_label(m, nm)
                o.write('%-7s 0x%04X  %4s  %4s  %4s  %6s  %-15s %s%s\n' % (
                    ('phase2' if info['phase_ok'] else 'cond') if m['state'] == 'phase' else 'regular', m['id'], m['hits'] or '-', m['phys'] or '-', m['weight'] or '-',
                    ('%.1fs' % (m['recast'] / 60)) if m['recast'] else '-', '+'.join(sorted(m['how'])), lab,
                    ('  (seen %d)' % seen[m['id']]) if seen.get(m['id']) else ''))
                allrows.append('\t'.join([name, chr_list, '0x%X' % m['id'], ('phase2' if info['phase_ok'] else 'cond:0x%X' % info['phase_flag']) if m['state'] == 'phase' else 'regular', str(m['hits']), str(m['phys']), str(m['elem']),
                                          str(m['unblockable'] or m['red']), str(m['weight']), str(m['recast'] or 0), '+'.join(sorted(m['how'])),
                                          ' '.join('0x%X' % i for i in sorted(m['inputs'])), info['mode'], lab, str(seen.get(m['id'], 0))]))
            if unused:
                o.write('\nIn the move file but never started by this AI (%d): %s\n' % (len(unused), ' '.join('0x%X' % x for x in unused)))
            if fn:
                o.write('\nLogged in your fights but not in the script (reactions, knock-downs, scripted events): %s\n' % ' '.join('0x%X' % x for x in sorted(fn)))
        for c, _ in chars:
            for m in moves.values():
                if m['attack']:
                    plans.append('\t'.join(str(v) for v in (c, '0x%X' % m['id'], m['hits'] or 0, m['phys'] or 0, 1 if (m['unblockable'] or m['red']) else 0,
                                                             m['weight'] or 0, m['recast'] or 0, -1 if m['dmin'] is None else m['dmin'],
                                                             -1 if m['dmax'] is None else m['dmax'], 2 if m['state'] == 'phase' and info['phase_ok'] else 1, name)))
                if m['attack']:
                    seed.append((c, m['id'], 2 if m['state'] == 'phase' and info['phase_ok'] else 1))
            for x in unused:
                seed.append((c, x, 9))
    with open(os.path.join(a.out, 'all-bosses.tsv'), 'w', encoding='utf-8', newline='\n') as o:
        o.write('boss\tchr\taction\tstate\thits\tdmg_pct\telement\tunblockable\tweight\trecast_frames\thow\tinputs\tsource\tlabel\tseen\n')
        o.write('\n'.join(allrows) + '\n')
    with open(os.path.join(a.out, 'index.txt'), 'w', encoding='utf-8', newline='\r\n') as o:
        o.write('\n'.join(index) + '\n')
    if a.seed:
        write_seed(a.seed, a.moves, seed)
    if a.plans:  # user 2026-12-23 data for the Shift + M move list panel (mod/shared/move_list_panel.h reads it)
        with open(a.plans, 'w', encoding='utf-8', newline='') as o:
            o.write('chr\taction_id\thits\tdmg_pct\tred\tweight\trecast_frames\tdist_min\tdist_max\tscript\tboss\r\n')
            o.write(''.join(r + '\r\n' for r in plans))
    print(len(index), 'bosses /', len(allrows), 'scripted attack rows')


def write_seed(path, moves_tsv, seed):
    """Existing Nioh3Training_boss_moves.tsv + a 'script' column (0 unknown, 1 scripted regular, 2 scripted alternate phase,
    9 in the move file but never started by the AI). Rows the scripts add start with zero counts."""
    rows, order = {}, []
    if moves_tsv and os.path.exists(moves_tsv):
        for ln in open(moves_tsv, encoding='utf-8', errors='replace'):
            f = ln.rstrip('\r\n').split('\t')
            if len(f) < 8 or f[0] == 'chr':
                continue
            key = (int(f[0]), int(f[1], 16))
            rows[key] = [f[0], f[1]] + f[2:8] + ['0'] + [f[8] if len(f) > 8 else '']
            order.append(key)
    for c, a, s in seed:
        key = (c, a)
        if key not in rows:
            rows[key] = [str(c), '0x%X' % a, '0', '0', '0', '0', '0', '0', '0', '']; order.append(key)
        if rows[key][7] in ('1', '2'):  # a phase-change / extra-layer row keeps its own meaning
            s = s if s != 9 else 0
        rows[key][8] = str(s)
    with open(path, 'w', encoding='utf-8', newline='') as o:
        o.write('chr\taction_id\tregular\tdark_realm\tlow_hp\tms_total\thp_min_pct\tphase\tscript\tname\r\n')
        for k in order:
            o.write('\t'.join(rows[k]) + '\r\n')


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
