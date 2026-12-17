#!/usr/bin/env python3
"""Unit tests for the custom-weapon moveset tools (action_json / action_patch / action_validate / lfm_archive_build / kit_override).

    py -I tools/moveset/test_moveset_tools.py            (reads the installed game read-only; tests needing it are skipped if absent)
    set N3_FULL=1 to also round-trip every archive_01 action file (~15 s)
"""
import copy
import os
import struct
import sys
import tempfile
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import action_json as J  # noqa: E402
import action_patch as P  # noqa: E402
import action_validate as V  # noqa: E402
import kit_override as K  # noqa: E402
import lfm_archive_build as B  # noqa: E402

HAVE_GAME = os.path.isfile(os.path.join(B.GAME, 'archive', 'archive_01.bin'))
_cache = {}


def table(key):
    if key not in _cache:
        _cache[key] = J.load_bytes('archive:' + key)
    return _cache[key]


def doc(key):
    return J.decode(table(key))


def act(d, aid):
    return [a for a in d['actions'] if a['id'] == aid][0]


def tiny():
    """a synthetic 3-action table: 0 dispatcher -> 1 -> 2"""
    k = J.decode(table('katana'))
    d = {'format': J.FORMAT, 'header': k['header'], 'actions': [], 'hits': [], 'branches': [], 'subs': copy.deepcopy(k['subs'])}
    for i in range(3):
        a = copy.deepcopy(k['actions'][i])
        a['id'], a['motion'], a['lists'] = 100 + i, -1 if i == 0 else 1000 + i, [[] for _ in range(8)]
        d['actions'].append(a)
    for t in (101, 102):
        b = copy.deepcopy(k['branches'][0])
        b['targets'] = [t] + [0xFFFF] * 5
        b['win_start'], b['win_end'] = -32768, 32767
        b['index'] = len(d['branches'])
        b['serial'] = b['index'] + 1
        d['branches'].append(b)
    d['actions'][0]['lists'][1] = [0]
    d['actions'][1]['lists'][1] = [1]
    return d


@unittest.skipUnless(HAVE_GAME, 'game not installed')
class ActionJson(unittest.TestCase):
    def test_roundtrip_main_tables(self):
        for k in ('katana', 'odachi', 'common_a', 'common_b'):
            raw = table(k)
            d = J.decode(raw)
            self.assertEqual(J.encode(J.json.loads(J.dumps(d))), raw, k)

    @unittest.skipUnless(os.environ.get('N3_FULL'), 'N3_FULL=1 for every archive_01 file')
    def test_roundtrip_all_archive01(self):
        n = 0
        for p, raw in J.archive_action_files():
            self.assertEqual(J.encode(J.decode(raw)), raw, p)
            n += 1
        self.assertGreater(n, 400)

    def test_named_field_wins_over_raw(self):
        d = doc('katana')
        a = act(d, 25036)
        a['ki_cost'] = 7
        out = J.encode(d)
        d2 = J.decode(out)
        self.assertEqual(act(d2, 25036)['ki_cost'], 7)
        o1 = struct.unpack_from('<I', out, 12)[0]
        self.assertEqual(struct.unpack_from('<h', out, o1 + a['row'] * 0x150 + 0x16)[0], 7)

    def test_bad_input(self):
        with self.assertRaises(J.FormatError):
            J.decode(b'\0' * 0x100)
        raw = bytearray(table('katana'))
        with self.assertRaises(J.FormatError):
            J.decode(bytes(raw[:-16]))


@unittest.skipUnless(HAVE_GAME, 'game not installed')
class Patch(unittest.TestCase):
    def setUp(self):
        self.k = doc('katana')
        self.raw = table('katana')

    def diff(self, a, b):
        return [i for i in range(min(len(a), len(b))) if a[i] != b[i]]

    def test_set_ki_golden(self):
        d, log = P.apply(self.k, {'ops': [{'op': 'set_ki', 'action': 25036, 'value': 0}]})
        out = J.encode(d)
        o1 = struct.unpack_from('<I', out, 12)[0]
        r = act(self.k, 25036)['row']
        self.assertEqual(self.diff(self.raw, out), [o1 + r * 0x150 + 0x16])  # 250 = 0xFA -> 0: one byte
        self.assertEqual(len(out), len(self.raw))

    def test_set_mark(self):
        d, _ = P.apply(self.k, {'ops': [{'op': 'set_mark', 'action': 25036, 'field': 'mark24', 'frame': 30}]})
        self.assertEqual(act(J.decode(J.encode(d)), 25036)['mark24'], 30)
        with self.assertRaises(P.PatchError):
            P.apply(self.k, {'ops': [{'op': 'set_mark', 'action': 25036, 'field': 'motion', 'frame': 1}]})

    def test_set_hit_scale(self):
        d, _ = P.apply(self.k, {'ops': [{'op': 'set_hit', 'action': 25038, 'scale_power': 2}]})
        h = act(d, 25038)['lists'][0]
        self.assertEqual([d['hits'][i]['power'] for i in h], [2 * self.k['hits'][i]['power'] for i in h])

    def test_set_branch_copy_on_write(self):
        # row 9629 (generic heavy -> 639) is shared by the whole light chain
        a = act(self.k, 25036)
        pos = a['lists'][1].index(9629)
        d, log = P.apply(self.k, {'ops': [{'op': 'set_branch', 'action': 25036, 'nth': pos, 'field': 'targets', 'value': [2] + [65535] * 5}]})
        self.assertEqual(d['branches'][9629]['targets'][0], 639)          # the shared row is untouched
        ni = act(d, 25036)['lists'][1][pos]
        self.assertEqual(ni, len(self.k['branches']))
        self.assertEqual(d['branches'][ni]['targets'][0], 2)
        self.assertEqual(d['branches'][ni]['serial'], ni + 1)
        self.assertIn(9629, act(d, 25037)['lists'][1])
        self.assertEqual(V.validate(d, self.k)['errors'], [])

    def test_match_not(self):
        d, _ = P.apply(self.k, {'ops': [{'op': 'set_branch', 'action': 25036, 'match': {'target': 639, 'cmd_has': 1, 'not': {'cond_has': 72}},
                                          'all': True, 'set': {'targets': [25040] + [65535] * 5}}]})
        rows = [d['branches'][i] for i in act(d, 25036)['lists'][1]]
        self.assertEqual(sum(1 for b in rows if b['targets'][0] == 25040 and 1 in b['cmd']), 6)
        self.assertTrue(any(b['targets'][0] == 639 and 72 in b['cond'] for b in rows))

    def test_insert_branch(self):
        d, _ = P.apply(self.k, {'ops': [{'op': 'insert_branch', 'action': 25036, 'before': 0,
                                          'copy_of': {'action': 25036, 'nth': 5}, 'row': {'targets': [25037] + [65535] * 5}}]})
        a = act(d, 25036)
        self.assertEqual(a['lists'][1][0], len(self.k['branches']))
        out = J.encode(d)
        hdr = J.decode(out)['header']
        self.assertEqual(struct.unpack_from('<H', bytes.fromhex(hdr), 4 + 2 * J.TOTAL_L1_WORD)[0],
                         (sum(len(x['lists'][1]) for x in self.k['actions']) + 1) & 0xFFFF)

    def test_clone_action(self):
        d, log = P.apply(self.k, {'ops': [{'op': 'clone_action', 'src_set': 'archive:odachi', 'src_id': 25040, 'new_id': 26400,
                                           'branches': {'from_action': 25040}}]})
        n = act(d, 26400)
        o = act(doc('odachi'), 25040)
        self.assertEqual(n['motion_hash'], o['motion_hash'])
        self.assertEqual(n['lists'][1], act(self.k, 25040)['lists'][1])
        self.assertEqual(len(n['lists'][0]), 3)
        self.assertEqual([d['hits'][i]['raw'] for i in n['lists'][0]], [doc('odachi')['hits'][i]['raw'] for i in o['lists'][0]])
        self.assertEqual(sorted(e[0] for e in n['events'] if e[0] < 1000), [25, 28])  # odachi local 24/27 == katana rows 25/28
        self.assertEqual(len(d['subs']['5']['records']), len(self.k['subs']['5']['records']))
        with self.assertRaises(P.PatchError):
            P.apply(self.k, {'ops': [{'op': 'clone_action', 'src_set': 'archive:odachi', 'src_id': 25040, 'new_id': 25040}]})

    def test_unknown_op(self):
        with self.assertRaises(P.PatchError):
            P.apply(self.k, {'ops': [{'op': 'nope'}]})

    def test_shipped_patch(self):
        import json
        patch = json.load(open(os.path.join(HERE, 'patches', 'katana_custom.patch.json')))
        d, _ = P.apply(self.k, patch, os.path.join(HERE, 'patches'))
        kits = set(K.kit_hashes(*K.load(K.PKG), 'CP_HUMAN_KATANA')[1])
        rep = V.validate(d, self.k, {'common_a': {a['id'] for a in doc('common_a')['actions']}}, kits | {0xE5303F16})
        self.assertEqual(rep['errors'], [])
        self.assertIn('25036', rep['reach']['26400'])
        self.assertEqual(act(d, 25036)['ki_cost'], 0)
        rep2 = V.validate(d, self.k, None, kits)   # without the kit override the port is flagged
        self.assertTrue(any('not in the kit' in e for e in rep2['errors']))


@unittest.skipUnless(HAVE_GAME, 'game not installed')
class Validate(unittest.TestCase):
    def test_clean(self):
        t = tiny()
        self.assertEqual([x for x in V.issues(t, {100, 101, 102}) if x[0] == 'error'], [])

    def test_dangling_index(self):
        t = tiny()
        t['actions'][1]['lists'][1] = [99]
        self.assertTrue(any(c == 'index' for _, c, _, _ in V.issues(t)))
        t = tiny()
        t['actions'][1]['lists'][4] = [0]
        self.assertTrue(any(c == 'index' for _, c, _, _ in V.issues(t)))

    def test_id_collision(self):
        t = tiny()
        t['actions'][2]['id'] = 101
        self.assertTrue(any(c == 'ids' for _, c, _, _ in V.issues(t)))
        base = tiny()
        t = tiny()
        t['actions'].append(dict(copy.deepcopy(t['actions'][2]), id=777, row=3))
        rep = V.validate(t, base, {'common': {777}})
        self.assertTrue(any('also exists in common' in e for e in rep['errors']))

    def test_bad_window(self):
        t = tiny()
        t['branches'][0]['win_start'] = -50
        self.assertTrue(any(c == 'window' for _, c, _, _ in V.issues(t)))

    def test_dispatcher_loop(self):
        t = tiny()
        t['actions'][1]['motion'] = -1
        t['branches'][1]['targets'][0] = 100
        self.assertTrue(any(c == 'dispatch' for _, c, _, _ in V.issues(t)))

    def test_unreachable_and_kit(self):
        base = tiny()
        t = tiny()
        n = copy.deepcopy(t['actions'][2])
        n.update(id=200, row=3, motion_hash='0x12345678')
        t['actions'].append(n)
        rep = V.validate(t, base, None, {0x1})
        self.assertTrue(any('not reachable' in e for e in rep['errors']))
        self.assertTrue(any('not in the kit' in e for e in rep['errors']))
        t['branches'][1]['targets'][0] = 200
        rep = V.validate(t, base, None, {0x12345678})
        self.assertEqual(rep['errors'], [])
        self.assertIn('101', rep['reach']['200'])

    def test_serial(self):
        base = tiny()
        t = tiny()
        b = copy.deepcopy(t['branches'][1])
        b['index'], b['serial'] = 2, 7
        t['branches'].append(b)
        self.assertTrue(any('serial' in e for e in V.validate(t, base)['errors']))


class Lfm(unittest.TestCase):
    def test_build_parse_roundtrip(self):
        ents = [('/AA/' + 'B' * 62, b'hello' * 1000, 0, None), ('/CC/' + 'D' * 62, bytes(range(256)) * 300, 1, None)]
        o, a, i = B.build_set(ents)
        with tempfile.TemporaryDirectory() as td:
            for n, v in (('lfm_order_20.bin', o), ('archive_20.bin', a), ('load_inf_20.bin', i)):
                open(os.path.join(td, n), 'wb').write(v)
            lay = B.Layer(o, os.path.join(td, 'archive_20.bin'), i)
            self.assertEqual(lay.read(ents[0][0]), ents[0][1])
            self.assertEqual(lay.read(ents[1][0].lower()), ents[1][1])
        self.assertEqual(len(a) % 0x1000, 0)
        self.assertEqual(B.parse_load_inf(i), [(0, 5000, 0), (1, 76800, 1)])

    def test_deflate_inflate(self):
        d = os.urandom(5000) + b'\0' * 40000
        self.assertEqual(B.inflate(B.deflate(d), len(d)), d)
        st = struct.pack('<I', 3) + b'abc' + bytes(9)     # stored chunk (archive_13 style)
        self.assertEqual(B.inflate(st, 3), b'abc')

    def test_idtab(self):
        rows = [(7, 'AA/' + '1' * 62), (0x1D5F0, 'archive/BB/' + '2' * 62)]
        self.assertEqual(B.parse_idtab(B.build_idtab(rows)), rows)

    @unittest.skipUnless(HAVE_GAME, 'game not installed')
    def test_shipped_idtab_rebuilds(self):
        lay = B.installed_layers(B.GAME)
        nn, l8 = B.find(lay, B.IDTAB_PATH)
        raw = l8.read(B.IDTAB_PATH)
        self.assertEqual(B.build_idtab(B.parse_idtab(raw)), raw)

    @unittest.skipUnless(HAVE_GAME, 'game not installed')
    def test_shipped_small_layers_rebuild(self):
        arch = os.path.join(B.GAME, 'archive')
        for nn in ('08', '12', '13', '18'):
            ob = open(os.path.join(arch, 'lfm_order_%s.bin' % nn), 'rb').read()
            ab = open(os.path.join(arch, 'archive_%s.bin' % nn), 'rb').read()
            ib = open(os.path.join(arch, 'load_inf_%s.bin' % nn), 'rb').read()
            hdr = B.parse_archive_header(ab)
            ents = []
            for g, idx, p in B.parse_order(ob)['entries']:
                off, us, cs, c, _ = hdr['rows'][idx]
                ents.append((p, B.inflate(ab[off:off + cs], us) if c else ab[off:off + cs], c, ab[off:off + cs]))
            self.assertEqual(B.build_set(ents), (ob, ab, ib), nn)

    @unittest.skipUnless(HAVE_GAME, 'game not installed')
    def test_refuses_game_folder(self):
        with self.assertRaises(SystemExit):
            B.main(['build', HERE, os.path.join(B.GAME, 'archive', 'x')])

    def test_id_path_stable(self):
        self.assertEqual(B.id_path(0x1D5F0), 'E5/BACBD3E27B01D264C1A78E5C267F1ADFA4E058B871F0CDFDDC87C3BE2E00B7')


class Kit(unittest.TestCase):
    def synthetic(self):
        def obj(kt, cols):
            body = b''.join(struct.pack('<iII', 5, len(v), p) for p, v in cols) + b''.join(struct.pack('<%dI' % len(v), *v) for p, v in cols)
            return b'IDOK0000' + struct.pack('<IIII', 24 + len(body), kt, 0xABCD, len(cols)) + body
        objs = obj(1, [(K.P_ACT, [10, 11]), (99, [5]), (K.P_GRP, [0, 1])]) + obj(2, [(99, [7, 8, 9])])
        head = b'_DOK0000' + struct.pack('<IIIII', 0x1C, 0xE, 2, 0x1234, 0x1C + len(objs))
        return head + objs

    def test_append(self):
        db = K.ObjDB(self.synthetic())
        db.append_u32(1, {K.P_ACT: [12], K.P_GRP: [3]})
        db2 = K.ObjDB(bytes(db.d))           # parses back, total size updated
        self.assertEqual(db2.get(1, K.P_ACT), [10, 11, 12])
        self.assertEqual(db2.get(1, K.P_GRP), [0, 1, 3])
        self.assertEqual(db2.get(1, 99), [5])
        self.assertEqual(db2.get(2, 99), [7, 8, 9])

    def test_kidshash(self):
        self.assertEqual(K.kidshash('CP_HUMAN_KATANA'), 0x89035586)
        self.assertEqual(K.P_ACT, 0x7245DD82)


if __name__ == '__main__':
    unittest.main(verbosity=1)
