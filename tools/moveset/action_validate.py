#!/usr/bin/env python3
r"""action_validate.py - static checks for an edited Nioh 3 action table (design notes/moveset-10 M3). Stdlib only.

    py -I tools/moveset/action_validate.py <table.bin|json> [--base <vanilla.bin|json>] [--against <set.bin|json> ...]
        [--kits <kits.json> --kit CP_HUMAN_KATANA] [--kit-extra <hex hash> ...] [--json <report.json>]

Checks (an issue that the --base table has as well is vanilla behaviour and is only counted, not reported):
  index    every packed list index is inside its sub-table (L0 hits, L1 branches, L2 sub 9, L3 sub 10, L7 sub 15); L4..L6 empty
  ids      action ids unique; ids not in --base must not exist in any --against set (the loaded common sets: first match wins)
  window   branch windows: frame >= 0, open/end, or a mark code -100..-106; on new/changed actions a code whose row mark is -1 = warn
  dispatch dispatcher (motion -1) hops through dispatchers of this table: no loop, depth <= 12 (SetAction 35BC68 limit)
  kit      new/changed actions with a motion: +0xF0 (after the 28CA30 swaps) is in the kit's CharacterActionObjectNameHashArray
           (--kits json from kit_override.py hashes) or in --kit-extra (hashes added by a kit override)
  serial   new branch rows: +0x5E == row + 1
  events   local event id < rows of sub 5, spawn 20000+N: N < rows of sub 7
  hits     new hit rows: frame_start <= frame_end (or end open)
  ki       new/changed actions: 0 <= ki_cost <= 5000
  reach    every new action is the target of a branch (or +0xE0 next) of an action that is reachable: vanilla actions count as
           reachable; prints the entry path
Exit 0 = no errors.
"""
import json
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import action_json as J  # noqa: E402

SWAP = {0x71b15943: 0x5b7e3973, 0x10743126: 0xfa411156, 0x9e377889: 0x880458b9}
OPEN_S, OPEN_E = -32768, 32767
MARK_OF = {-100: 'mark100', -101: 'mark24', -102: 'mark102', -103: 'markE8', -104: 'markEA', -105: 'mark26', -106: 'markEE'}


def _h(v):
    return int(v, 0) if isinstance(v, str) else v


def _raw_view(rec, spec, size):
    return J._rec_bytes(rec, size, spec)


def issues(doc, changed=None, new_ids=frozenset(), base_branch_n=None, base_hit_n=None, kit=None, against=None):
    """-> list of (level, check, key, text). changed: set of action ids to apply the per-move checks to."""
    out = []
    acts = doc['actions']
    nb, nh = len(doc['branches']), len(doc['hits'])
    cnt = {0: nh, 1: nb}
    for k, sub in ((2, 9), (3, 10), (7, 15)):
        s = doc['subs'][str(sub)]
        cnt[k] = len(s['records']) if 'records' in s else 0
    by_id = {}
    for a in acts:
        if a['id'] in by_id:
            out.append(('error', 'ids', 'dup %d' % a['id'], 'action id %d twice' % a['id']))
        by_id[a['id']] = a
        for k, ls in enumerate(a['lists']):
            if k in (4, 5, 6) and ls:
                out.append(('error', 'index', 'L%d %d' % (k, a['id']), 'action %d: list L%d not empty (unknown table)' % (a['id'], k)))
            elif ls and max(ls) >= cnt[k]:
                out.append(('error', 'index', 'L%d %d' % (k, a['id']), 'action %d: L%d index %d >= %d rows' % (a['id'], k, max(ls), cnt[k])))
    n5 = len(doc['subs']['5'].get('records', []))
    n7 = len(doc['subs']['7'].get('records', []))
    for a in acts:
        for eid, fr, ln in a['events']:
            if eid != 0xFFFF and eid < 1000 and eid >= n5:
                out.append(('error', 'events', 'ev %d %d' % (a['id'], eid), 'action %d: local event %d >= %d sub-5 rows' % (a['id'], eid, n5)))
            if 20000 <= eid < 0xFFFF and eid - 20000 >= n7:
                out.append(('error', 'events', 'sp %d %d' % (a['id'], eid), 'action %d: spawn %d >= %d sub-7 rows' % (a['id'], eid, n7)))
    # windows (all rows, structural) + marks (changed actions)
    for a in acts:
        for bi in a['lists'][1]:
            if bi >= nb:
                continue
            b = doc['branches'][bi]
            for f in ('win_start', 'win_end'):
                v = b[f]
                if not (v >= 0 or v in (OPEN_S, OPEN_E) or v in MARK_OF):
                    out.append(('error', 'window', 'w %d %d %s' % (a['id'], bi, f), 'action %d branch row %d: %s %d is no frame / code' % (a['id'], bi, f, v)))
                elif changed is not None and a['id'] in changed and v in MARK_OF and a[MARK_OF[v]] < 0:
                    out.append(('warn', 'window', 'm %d %d %s' % (a['id'], bi, f), 'action %d branch row %d: %s uses %s = -1 (bound 0)' % (a['id'], bi, f, MARK_OF[v])))
    # dispatcher hops
    disp = {a['id'] for a in acts if a['motion'] == -1}

    def depth(aid, seen):
        if aid in seen:
            return 99
        best = 0
        a = by_id[aid]
        for bi in a['lists'][1]:
            if bi >= nb:
                continue
            for t in doc['branches'][bi]['targets']:
                if t != 0xFFFF and t in disp:
                    best = max(best, 1 + depth(t, seen | {aid}))
                    if best >= 99:
                        return best
        return best
    for d in sorted(disp):
        dp = depth(d, frozenset())
        if dp >= 99:
            out.append(('error', 'dispatch', 'loop %d' % d, 'dispatcher %d: dispatcher loop' % d))
        elif dp > 12:
            out.append(('error', 'dispatch', 'deep %d' % d, 'dispatcher %d: %d hops (> 12)' % (d, dp)))
    if changed is not None:
        for aid in sorted(changed):
            a = by_id.get(aid)
            if not a:
                continue
            if a['motion'] != -1 and kit is not None:
                h = _h(a['motion_hash'])
                h = SWAP.get(h, h)
                if h not in kit:
                    out.append(('error', 'kit', 'kit %d' % aid, 'action %d: motion hash %08x is not in the kit (no clip: T-pose risk)' % (aid, h)))
            if not 0 <= a['ki_cost'] <= 5000:
                out.append(('error', 'ki', 'ki %d' % aid, 'action %d: ki_cost %d out of 0..5000' % (aid, a['ki_cost'])))
    if base_branch_n is not None:
        for b in doc['branches'][base_branch_n:]:
            if b['serial'] != b['index'] + 1:
                out.append(('error', 'serial', 's %d' % b['index'], 'new branch row %d: serial %d != row + 1' % (b['index'], b['serial'])))
    if base_hit_n is not None:
        for h in doc['hits'][base_hit_n:]:
            if h['frame_end'] != 0xFFFF and h['frame_start'] > h['frame_end']:
                out.append(('error', 'hits', 'h %d' % h['index'], 'new hit row %d: frames %d > %d' % (h['index'], h['frame_start'], h['frame_end'])))
    for aid in sorted(new_ids):
        for name, ids in (against or {}).items():
            if aid in ids:
                out.append(('error', 'ids', 'col %d %s' % (aid, name), 'new action id %d also exists in %s (first loaded set wins)' % (aid, name)))
    return out


def reach(doc, base_ids, new_ids):
    """-> {new id: path text or None}"""
    nb = len(doc['branches'])
    edges = {}
    for a in doc['actions']:
        tg = set()
        for bi in a['lists'][1]:
            if bi < nb:
                b = doc['branches'][bi]
                for t in b['targets']:
                    if t != 0xFFFF:
                        tg.add((t, 'branch row %d (cmd %s kind %d)' % (bi, [c for c in b['cmd'] if 0 <= c < 0xFF], b['kind'])))
        if a['next'] != 0xFFFF:
            tg.add((a['next'], '+0xE0 next'))
        edges[a['id']] = tg
    seen = {i: None for i in base_ids}
    frontier = list(base_ids)
    while frontier:
        nxt = []
        for s in frontier:
            for t, how in edges.get(s, ()):
                if t not in seen:
                    seen[t] = (s, how)
                    nxt.append(t)
        frontier = nxt
    out = {}
    for n in new_ids:
        if n not in seen:
            out[n] = None
            continue
        path, cur = [], n
        while seen.get(cur):
            s, how = seen[cur]
            path.append('%d -[%s]-> %d' % (s, how, cur))
            cur = s
        out[n] = ' ; '.join(reversed(path))
    return out


def changed_actions(doc, base):
    if base is None:
        return {a['id'] for a in doc['actions']}
    bmap = {a['id']: a for a in base['actions']}
    ch = set()
    for a in doc['actions']:
        b = bmap.get(a['id'])
        if b is None or J._rec_bytes(a, J.REC_ACT, J.ACTION_FIELDS) != J._rec_bytes(b, J.REC_ACT, J.ACTION_FIELDS) or a['lists'] != b['lists']:
            ch.add(a['id'])
    return ch


def validate(doc, base=None, against=None, kit=None):
    """-> report dict {errors, warnings, baseline_issues, reach, new_ids, changed}"""
    J.encode(doc)  # structural: encodes at all
    base_ids = {a['id'] for a in base['actions']} if base else set()
    new_ids = {a['id'] for a in doc['actions']} - base_ids if base else set()
    ch = changed_actions(doc, base)
    kw = dict(kit=kit, against=against)
    cur = issues(doc, ch, new_ids, len(base['branches']) if base else None, len(base['hits']) if base else None, **kw)
    old = set()
    if base:
        old = {(lv, c, k) for lv, c, k, _ in issues(base, set(), frozenset(), None, None, **kw)}
    errors = [t for lv, c, k, t in cur if lv == 'error' and (lv, c, k) not in old]
    warns = [t for lv, c, k, t in cur if lv == 'warn' and (lv, c, k) not in old]
    rep = {'errors': errors, 'warnings': warns, 'baseline_issues': len(old), 'new_ids': sorted(new_ids), 'changed': sorted(ch) if base else []}
    if base:
        r = reach(doc, base_ids, new_ids)
        rep['reach'] = {str(k): v for k, v in r.items()}
        for k, v in r.items():
            if v is None:
                errors.append('new action %d is not reachable from any vanilla action' % k)
    return rep


def main(a):
    if not a:
        print(__doc__)
        return 2
    args, opts = [], {'--against': [], '--kit-extra': []}
    i = 0
    while i < len(a):
        if a[i] in ('--against', '--kit-extra'):
            opts[a[i]].append(a[i + 1]); i += 2
        elif a[i].startswith('--'):
            opts[a[i]] = a[i + 1]; i += 2
        else:
            args.append(a[i]); i += 1
    doc = J.load_any(args[0])
    base = J.load_any(opts['--base']) if '--base' in opts else None
    against = {os.path.basename(p): {x['id'] for x in J.load_any(p)['actions']} for p in opts['--against']}
    kit = None
    if '--kits' in opts:
        kits = json.load(open(opts['--kits'], encoding='utf-8'))
        kit = {int(h, 16) for h in kits[opts.get('--kit', 'CP_HUMAN_KATANA')]['hashes']}
        kit |= {int(h, 16) for h in opts['--kit-extra']}
    rep = validate(doc, base, against, kit)
    for e in rep['errors']:
        print('ERROR  ' + e)
    for w in rep['warnings']:
        print('warn   ' + w)
    for k, v in sorted(rep.get('reach', {}).items()):
        print('reach  %s: %s' % (k, v or 'NOT REACHABLE'))
    print('%d errors, %d warnings (%d vanilla issues ignored); new ids %s; changed actions %s' % (
        len(rep['errors']), len(rep['warnings']), rep['baseline_issues'], rep['new_ids'], rep['changed']))
    if '--json' in opts:
        open(opts['--json'], 'w', encoding='utf-8', newline='\n').write(json.dumps(rep, indent=1) + '\n')
    return 1 if rep['errors'] else 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
