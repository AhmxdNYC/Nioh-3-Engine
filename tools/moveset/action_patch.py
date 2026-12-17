#!/usr/bin/env python3
r"""action_patch.py - apply a list of edit operations to a Nioh 3 action table (design notes/moveset-10 M3). Stdlib only.

    py -I tools/moveset/action_patch.py <base.bin|.json> <patch.json> <out.bin|out.json> [--manifest <out.manifest.json>]

patch.json = {"ops": [ {...}, ... ]}; ops run in order on the decoded document (tools/moveset/action_json.py). "action" is always
an ACTION ID (u16 +0x0C), never a row number. Branch / hit rows that other actions also use are copied first (copy-on-write), so an
edit never leaks into another action unless "shared": true is given.

  set_ki        {"action": id, "value": n}                              ki cost = action i16 +0x16 (notes/moveset-11 G2); 0 = free
  set_mark      {"action": id, "field": "mark24|mark26|markE8|markEA|markEE|mark100|mark102", "frame": n}
  set_action    {"action": id, "set": {field: value, ...}}             any ACTION_FIELDS name (next, blend_in, flags...)
  set_hit       {"hit": index | "action": id [, "nth": k], "power": n | "scale_power": f | "element": n | "frame_start": n |
                 "frame_end": n}                                      without "nth": every hit row of the action
  set_branch    {"action": id, "nth": k | "match": {field: value, ...} [, "all": true], "set": {field: value, ...}}
                (also the short form "field": name, "value": v). match values: a list field matches when equal; "cmd_has": c
                matches rows with command c in any slot; "target": t matches rows with t in any target slot; "cond_has": c;
                "not": {...} excludes rows matching the inner set.
  insert_branch {"action": id, "before": k (default: append) | "before_match": {...}, "row": {fields} [, "copy_of": {"action": id,
                 "nth"|"match": ...}]}                                new row appended to sub 3; serial = row + 1
  clone_action  {"src_set": path (bin/json, relative to the patch file) or "archive:odachi" (installed archive_01), "src_id": id, "new_id": id,
                 "branches": "src" | {"from_action": id}, "set": {field: value}}
                copies the action row, its hit rows (L0), its local events (sub 5, id < 1000; identical rows are shared),
                spawn events (sub 7, 20000+N), L2/L3/L7 rows (sub 9/10/15; identical rows shared). "branches": "src" copies the source
                branch rows (identical rows shared); {"from_action": X} reuses the L1 list of action X of THIS table (its own combo
                links / cancels: the usual choice when porting a move into another weapon).
"""
import copy
import hashlib
import json
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import action_json as J  # noqa: E402

MARKS = ('mark24', 'mark26', 'markE8', 'markEA', 'markEE', 'mark100', 'mark102')


class PatchError(ValueError):
    pass


class Doc:
    def __init__(self, doc):
        self.d = doc
        self.log = []

    # ---- lookups ------------------------------------------------------------------------------------------------------------------
    def action(self, aid):
        hit = [a for a in self.d['actions'] if a['id'] == aid]
        if len(hit) != 1:
            raise PatchError('action id %s: %d rows' % (aid, len(hit)))
        return hit[0]

    def users(self, list_k, index):
        return [a for a in self.d['actions'] if index in a['lists'][list_k]]

    def sub_records(self, k):
        s = self.d['subs'][str(k)]
        if 'records' not in s:
            raise PatchError('sub-table %d is not a record table' % k)
        return s['records']

    # ---- copy on write ------------------------------------------------------------------------------------------------------------
    def _own_branch(self, a, pos, shared):
        bi = a['lists'][1][pos]
        if shared or len(self.users(1, bi)) <= 1 and a['lists'][1].count(bi) == 1:
            return self.d['branches'][bi]
        nb = copy.deepcopy(self.d['branches'][bi])
        ni = len(self.d['branches'])
        nb['index'] = ni
        nb['serial'] = ni + 1
        self.d['branches'].append(nb)
        a['lists'][1][pos] = ni
        self.log.append('branch row %d copied to %d for action %d (shared)' % (bi, ni, a['id']))
        return nb

    def _own_hit(self, a, pos, shared):
        hi = a['lists'][0][pos]
        if shared or len(self.users(0, hi)) <= 1 and a['lists'][0].count(hi) == 1:
            return self.d['hits'][hi]
        nh = copy.deepcopy(self.d['hits'][hi])
        ni = len(self.d['hits'])
        nh['index'] = ni
        self.d['hits'].append(nh)
        a['lists'][0][pos] = ni
        self.log.append('hit row %d copied to %d for action %d (shared)' % (hi, ni, a['id']))
        return nh

    # ---- matching -----------------------------------------------------------------------------------------------------------------
    @staticmethod
    def match_branch(b, m):
        for k, v in m.items():
            if k == 'cmd_has':
                if v not in b['cmd'] or not _active_cmd(b, v):
                    return False
            elif k == 'target':
                if v not in b['targets']:
                    return False
            elif k == 'not':
                if Doc.match_branch(b, v):
                    return False
            elif k == 'cond_has':
                if v not in b['cond']:
                    return False
            elif k not in b:
                raise PatchError('match: unknown branch field %s' % k)
            elif _norm(b[k]) != _norm(v):
                return False
        return True

    def branch_positions(self, a, op):
        ls = a['lists'][1]
        if 'nth' in op:
            k = op['nth']
            if not 0 <= k < len(ls):
                raise PatchError('action %d: nth %d out of range (%d branches)' % (a['id'], k, len(ls)))
            return [k]
        if 'match' in op:
            pos = [i for i, bi in enumerate(ls) if self.match_branch(self.d['branches'][bi], op['match'])]
            if not pos:
                raise PatchError('action %d: no branch matches %s' % (a['id'], json.dumps(op['match'])))
            return pos if op.get('all') else pos[:1]
        raise PatchError('set_branch needs nth or match')

    # ---- ops ----------------------------------------------------------------------------------------------------------------------
    def op_set_ki(self, op):
        a = self.action(op['action'])
        old = a['ki_cost']
        a['ki_cost'] = int(op['value'])
        self.log.append('action %d ki_cost %d -> %d' % (a['id'], old, a['ki_cost']))

    def op_set_mark(self, op):
        if op['field'] not in MARKS:
            raise PatchError('set_mark: field must be one of %s' % ', '.join(MARKS))
        a = self.action(op['action'])
        a[op['field']] = int(op['frame'])
        self.log.append('action %d %s = %d' % (a['id'], op['field'], a[op['field']]))

    def op_set_action(self, op):
        a = self.action(op['action'])
        for k, v in op['set'].items():
            if k not in {f[0] for f in J.ACTION_FIELDS} or k == 'id':
                raise PatchError('set_action: field %s not settable' % k)
            a[k] = v
            self.log.append('action %d %s = %s' % (a['id'], k, v))

    def op_set_hit(self, op):
        targets = []
        if 'hit' in op:
            targets = [self.d['hits'][op['hit']]]
        else:
            a = self.action(op['action'])
            pos = [op['nth']] if 'nth' in op else range(len(a['lists'][0]))
            targets = [self._own_hit(a, p, op.get('shared')) for p in pos]
        if not targets:
            raise PatchError('set_hit: no hit rows')
        for h in targets:
            if 'scale_power' in op:
                h['power'] = min(0xFFFF, int(round(h['power'] * float(op['scale_power']))))
            for k in ('power', 'element', 'frame_start', 'frame_end'):
                if k in op:
                    h[k] = int(op[k])
            self.log.append('hit row %d: power %d element %d frames %d-%d' % (h['index'], h['power'], h['element'], h['frame_start'], h['frame_end']))

    def op_set_branch(self, op):
        a = self.action(op['action'])
        sets = dict(op.get('set', {}))
        if 'field' in op:
            sets[op['field']] = op['value']
        if not sets:
            raise PatchError('set_branch: nothing to set')
        for p in self.branch_positions(a, op):
            b = self._own_branch(a, p, op.get('shared'))
            for k, v in sets.items():
                if k not in b or k in ('index', 'raw'):
                    raise PatchError('set_branch: unknown field %s' % k)
                b[k] = _fit(b[k], v)
            self.log.append('action %d branch #%d (row %d): %s' % (a['id'], p, b['index'], json.dumps(sets)))

    def op_insert_branch(self, op):
        a = self.action(op['action'])
        if 'copy_of' in op:
            src = self.action(op['copy_of']['action'])
            p = self.branch_positions(src, op['copy_of'])[0]
            nb = copy.deepcopy(self.d['branches'][src['lists'][1][p]])
        else:
            nb = {'raw': self.d['branches'][0]['raw'] if not op.get('zero') else '00' * J.REC_BR}
            nb.update(J._get_fields(bytes.fromhex(nb['raw']), J.BRANCH_FIELDS))
        for k, v in op.get('row', {}).items():
            if k not in nb or k in ('index', 'raw'):
                raise PatchError('insert_branch: unknown field %s' % k)
            nb[k] = _fit(nb[k], v)
        ni = len(self.d['branches'])
        nb['index'] = ni
        nb['serial'] = ni + 1
        self.d['branches'].append(nb)
        ls = a['lists'][1]
        if 'before_match' in op:
            pos = self.branch_positions(a, {'match': op['before_match']})[0]
        else:
            pos = op.get('before', len(ls))
        if not 0 <= pos <= len(ls):
            raise PatchError('insert_branch: before %d out of range' % pos)
        ls.insert(pos, ni)
        self.log.append('action %d: new branch row %d inserted at #%d' % (a['id'], ni, pos))

    def op_clone_action(self, op, base_dir):
        src_path = op['src_set']
        if not os.path.isabs(src_path) and not src_path.startswith('archive:'):
            src_path = os.path.join(base_dir, src_path)
        src = Doc(J.load_any(src_path))
        sa = src.action(op['src_id'])
        new_id = int(op['new_id'])
        if any(a['id'] == new_id for a in self.d['actions']):
            raise PatchError('clone_action: id %d already in the table' % new_id)
        na = copy.deepcopy(sa)
        na['row'] = len(self.d['actions'])
        na['id'] = new_id
        lists = [[] for _ in range(8)]
        # L0 hit rows: always new copies (damage is per move)
        for hi in sa['lists'][0]:
            h = copy.deepcopy(src.d['hits'][hi])
            h['index'] = len(self.d['hits'])
            self.d['hits'].append(h)
            lists[0].append(h['index'])
        # L1 branches
        br = op.get('branches', 'src')
        if isinstance(br, dict) and 'from_action' in br:
            lists[1] = list(self.action(br['from_action'])['lists'][1])
        elif br == 'src':
            have = {}
            for b in self.d['branches']:
                have.setdefault(_rowkey(b), b['index'])
            for bi in sa['lists'][1]:
                b = src.d['branches'][bi]
                k = _rowkey(b)
                if k not in have:
                    nb = copy.deepcopy(b)
                    nb['index'] = len(self.d['branches'])
                    nb['serial'] = nb['index'] + 1
                    self.d['branches'].append(nb)
                    have[k] = nb['index']
                lists[1].append(have[k])
        else:
            raise PatchError('clone_action: branches must be "src" or {"from_action": id}')
        # L2/L3/L7 rows (sub 9/10/15), shared when identical
        for k in (2, 3, 7):
            if not sa['lists'][k]:
                continue
            dst, srcr = self.sub_records(J.LIST_SUB[k]), src.sub_records(J.LIST_SUB[k])
            for i in sa['lists'][k]:
                r = srcr[i]
                if r in dst:
                    lists[k].append(dst.index(r))
                else:
                    dst.append(r)
                    lists[k].append(len(dst) - 1)
        for k in (4, 5, 6):
            if sa['lists'][k]:
                raise PatchError('clone_action: source list L%d is not empty (unknown target table)' % k)
        na['lists'] = lists
        # events: local (sub 5) and spawn (sub 7) ids are row numbers of the source file
        ev = []
        d5, s5 = self.sub_records(5), src.sub_records(5)
        for eid, fr, ln in sa['events']:
            if eid != 0xFFFF and eid < 1000:
                r = s5[eid]
                if r in d5:
                    nid = d5.index(r)
                else:
                    d5.append(r)
                    nid = len(d5) - 1
                if nid >= 1000:
                    raise PatchError('clone_action: local event table full')
                if nid != eid:
                    self.log.append('clone %d: local event %d -> %d' % (new_id, eid, nid))
                ev.append([nid, fr, ln])
            elif 20000 <= eid < 0xFFFF:
                d7, s7 = self.sub_records(7), src.sub_records(7)
                d7.append(s7[eid - 20000])
                ev.append([20000 + len(d7) - 1, fr, ln])
                self.log.append('clone %d: spawn event %d -> %d (sub 8 links of that row kept as they are: check)' % (new_id, eid, ev[-1][0]))
            else:
                ev.append([eid, fr, ln])
        na['events'] = ev
        for k, v in op.get('set', {}).items():
            if k not in {f[0] for f in J.ACTION_FIELDS} or k == 'id':
                raise PatchError('clone_action set: field %s not settable' % k)
            na[k] = v
        na.pop('rec_size', None)
        self.d['actions'].append(na)
        self.log.append('clone_action: %s action %d (motion %d, hash %s) -> new id %d, row %d: %d hit rows, %d branches (%s)' % (
            os.path.basename(src_path), sa['id'], sa['motion'], sa['motion_hash'], new_id, na['row'], len(lists[0]), len(lists[1]),
            'from action %d' % br['from_action'] if isinstance(br, dict) else 'source rows'))


def _active_cmd(b, c):
    return c in [x for x in b['cmd'] if x < 0xFF and x >= 0]


def _norm(v):
    if isinstance(v, str):
        try:
            return int(v, 0)
        except ValueError:
            return v
    if isinstance(v, list):
        return [_norm(x) for x in v]
    return v


def _fit(old, v):
    if isinstance(old, list) and not isinstance(v, list):
        raise PatchError('value %r for a list field' % (v,))
    if isinstance(old, list) and len(v) != len(old):
        raise PatchError('list value of %d entries, want %d' % (len(v), len(old)))
    return v


def _rowkey(b):
    raw = bytearray(J._rec_bytes(b, J.REC_BR, J.BRANCH_FIELDS))
    raw[0x5E:0x60] = b'\0\0'   # the serial is per file
    return bytes(raw)


def apply(doc, patch, base_dir='.'):
    """returns (new doc, log lines). doc is not modified."""
    d = Doc(copy.deepcopy(doc))
    for i, op in enumerate(patch.get('ops', [])):
        name = op.get('op')
        fn = getattr(d, 'op_' + str(name), None)
        if not fn:
            raise PatchError('op #%d: unknown op %r' % (i, name))
        try:
            fn(op, base_dir) if name == 'clone_action' else fn(op)
        except (KeyError, IndexError, TypeError) as e:
            raise PatchError('op #%d %s: %s %s' % (i, name, type(e).__name__, e))
    return d.d, d.log


def main(a):
    if len(a) < 3:
        print(__doc__)
        return 2
    base_raw = J.load_bytes(a[0])
    doc = json.loads(base_raw) if base_raw[:1] == b'{' else J.decode(base_raw)
    base_bin = J.encode(doc) if base_raw[:1] == b'{' else base_raw
    patch = json.load(open(a[1], encoding='utf-8'))
    out, log = apply(doc, patch, os.path.dirname(os.path.abspath(a[1])))
    for line in log:
        print(line)
    data = J.encode(out)
    if a[2].lower().endswith('.json'):
        open(a[2], 'w', encoding='utf-8', newline='\n').write(J.dumps(out))
    else:
        open(a[2], 'wb').write(data)
    print('%s: %d bytes (base %d)' % (a[2], len(data), len(base_bin)))
    if '--manifest' in a:
        mp = a[a.index('--manifest') + 1]
        man = {'base_sha256': hashlib.sha256(base_bin).hexdigest(), 'base_size': len(base_bin),
               'out_sha256': hashlib.sha256(data).hexdigest(), 'out_size': len(data),
               'patch': os.path.basename(a[1]), 'ops': patch.get('ops', []), 'log': log}
        open(mp, 'w', encoding='utf-8', newline='\n').write(json.dumps(man, indent=1) + '\n')
        print('manifest -> %s' % mp)
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
