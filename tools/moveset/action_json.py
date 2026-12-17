#!/usr/bin/env python3
r"""action_json.py - Nioh 3 player/NPC action table (LFM archive_01, "16 sub-table" file) <-> editable JSON. Stdlib only.

    py -I tools/moveset/action_json.py decode <in.bin> <out.json>
    py -I tools/moveset/action_json.py encode <in.json> <out.bin>
    py -I tools/moveset/action_json.py roundtrip <in.bin>            exit 1 unless encode(decode(x)) == x
    py -I tools/moveset/action_json.py roundtrip-archive [<game dir>]  every 16-sub-table file of the installed archive_01

Format (notes/moveset-2-action-table.md; rules below re-checked byte for byte on all 427 such files of the DLC2 archive_01):
  u32 16, 16 x {u32 offset, u32 size}; sub-table 0 at 0x84, every next one right after the previous (no padding).
  sub 0 = 64-byte header + u16 recsize[n_actions] + zero pad to 16 + one packed record per action (row order).
    header: u32 (sub0 size - 0x20), then u16 words: w0 n1, w1 0x150, w2 n2, w3 0xC0, w4 n3, w5 = sum of all L1 counts,
    w6 0x80, w7 n4, w8 0x30, w9 n5, w10 0xD0, w11 n6, w12 0x10, w13 n7, w14 0x150, w15 n8, w16 0x50, w17 n9, w18 n10,
    w19..w21 n11..n13, w22 n14, w23 0x80, w24 n15, w25 0x10, rest 0.  (Only the counts are rewritten; the rest is kept.)
    packed record = 8 lists {u16 count, u16 index[count]}, zero padded to a multiple of 16 bytes.
    L0 -> sub 2 (hit rows), L1 -> sub 3 (branch rows, evaluation order), L2 -> sub 9, L3 -> sub 10, L7 -> sub 15.
  sub 1 = action rows 0x150, sub 2 = hit rows 0xC0, sub 3 = branch rows 0x80, sub 4 0x30, sub 5 0xD0 (local events, id < 1000
  = row), sub 6 0x10, sub 7 0x150 (spawned objects, event 20000 + row), sub 8 0x50, sub 9/10/14 0x80, sub 15 0x10.

JSON: every record keeps its full bytes in "raw" (hex) plus NAMED fields decoded from them. encode() starts from raw and writes
every named field back, so editing a named field is enough (and a record without "raw" starts from zero bytes). Field names:
ACTION_FIELDS / HIT_FIELDS / BRANCH_FIELDS below (ki cost = action i16 +0x16, notes/moveset-11 G2).
"""
import json
import os
import struct
import sys

FORMAT = 'nioh3-action-table/1'
REC_ACT, REC_HIT, REC_BR = 0x150, 0xC0, 0x80
SUB_REC = {4: 0x30, 5: 0xD0, 6: 0x10, 7: 0x150, 8: 0x50, 9: 0x80, 10: 0x80, 14: 0x80, 15: 0x10}
# header u16 word index (after the leading u32) holding the record count of a sub-table
COUNT_WORD = {1: 0, 2: 2, 3: 4, 4: 7, 5: 9, 6: 11, 7: 13, 8: 15, 9: 17, 10: 18, 11: 19, 12: 20, 13: 21, 14: 22, 15: 24}
TOTAL_L1_WORD = 5
LIST_SUB = {0: 2, 1: 3, 2: 9, 3: 10, 7: 15}   # packed list k -> sub-table it indexes (4/5/6: never used in any shipped file)
FRAME_CODES = {-100: 0x100, -101: 0x24, -102: 0x102, -103: 0xE8, -104: 0xEA, -105: 0x26, -106: 0xEE}  # window code -> row mark

# (name, offset, struct char, count, kind) ; kind 'hex' = shown as "0x..." string
ACTION_FIELDS = [
    ('flags00', 0x00, 'Q', 1, 'hex'), ('id', 0x0C, 'H', 1, ''), ('ki_threshold', 0x14, 'h', 1, ''), ('ki_cost', 0x16, 'h', 1, ''),
    ('flags18', 0x18, 'Q', 1, 'hex'), ('motion', 0x20, 'i', 1, ''), ('mark24', 0x24, 'h', 1, ''), ('mark26', 0x26, 'h', 1, ''),
    ('link30', 0x30, 'H', 1, ''), ('events', 0x40, 'H', 48, 'triples'), ('dc', 0xDC, 'H', 1, ''), ('next', 0xE0, 'H', 1, ''),
    ('markE8', 0xE8, 'h', 1, ''), ('markEA', 0xEA, 'h', 1, ''), ('markEE', 0xEE, 'h', 1, ''), ('motion_hash', 0xF0, 'I', 1, 'hex'),
    ('mark100', 0x100, 'h', 1, ''), ('mark102', 0x102, 'h', 1, ''), ('flags110', 0x110, 'Q', 1, 'hex'), ('blend_in', 0x11A, 'h', 1, ''),
    ('variant_key', 0x128, 'I', 1, 'hex'),
]
HIT_FIELDS = [('frame_start', 0x08, 'H', 1, ''), ('frame_end', 0x0A, 'H', 1, ''), ('power', 0x10, 'H', 1, ''),
              ('element', 0x12, 'H', 1, ''), ('hit_id', 0xA5, 'B', 1, '')]
BRANCH_FIELDS = [
    ('targets', 0x00, 'H', 6, ''), ('win_start', 0x0C, 'h', 1, ''), ('win_end', 0x0E, 'h', 1, ''), ('cmd', 0x10, 'h', 3, ''),
    ('mode', 0x16, 'B', 3, ''), ('kind', 0x19, 'B', 1, ''), ('param', 0x1A, 'H', 3, ''), ('cond', 0x20, 'h', 5, ''),
    ('not_mask', 0x2A, 'B', 1, ''), ('style_pick', 0x2B, 'B', 1, ''), ('or_mask', 0x38, 'B', 1, ''), ('scope', 0x39, 'B', 1, ''),
    ('cond_extra', 0x3A, 'h', 1, ''), ('skill', 0x3C, 'i', 1, ''), ('flags48', 0x48, 'Q', 1, 'hex'), ('weights', 0x54, 'B', 6, ''),
    ('priority', 0x5A, 'B', 1, ''), ('serial', 0x5E, 'H', 1, ''), ('cond_param', 0x60, 'i', 5, ''),
]
EMPTY_EVENT = [0xFFFF, 0, 0xFFFF]


class FormatError(ValueError):
    pass


def _get_fields(raw, spec):
    out = {}
    for name, off, ch, n, kind in spec:
        v = list(struct.unpack_from('<%d%s' % (n, ch), raw, off))
        if kind == 'hex':
            out[name] = '0x%X' % v[0]
        elif kind == 'triples':
            out[name] = [v[i:i + 3] for i in range(0, n, 3)]
        else:
            out[name] = v[0] if n == 1 else v
    return out


def _int(v):
    return int(v, 0) if isinstance(v, str) else int(v)


def _put_fields(buf, rec, spec):
    for name, off, ch, n, kind in spec:
        if name not in rec:
            continue
        v = rec[name]
        if kind == 'triples':
            flat = [x for t in v for x in t]
        elif n == 1:
            flat = [v]
        else:
            flat = list(v)
        if len(flat) != n:
            raise FormatError('field %s: %d values, want %d' % (name, len(flat), n))
        flat = [_int(x) for x in flat]
        if ch in 'HBIQ':  # unsigned: accept -1 style values
            bits = struct.calcsize(ch) * 8
            flat = [x & ((1 << bits) - 1) for x in flat]
        struct.pack_into('<%d%s' % (n, ch), buf, off, *flat)


def _rec_bytes(rec, size, spec):
    raw = rec.get('raw')
    buf = bytearray(bytes.fromhex(raw)) if raw else bytearray(size)
    if len(buf) != size:
        raise FormatError('record raw is %d bytes, want %d' % (len(buf), size))
    _put_fields(buf, rec, spec)
    return bytes(buf)


def _align16(n):
    return (n + 15) & ~15


def _packed(lists):
    w = []
    for ls in lists:
        w.append(len(ls))
        w.extend(ls)
    b = struct.pack('<%dH' % len(w), *w)
    return b + bytes(_align16(len(b)) - len(b))


# ---------------------------------------------------------------------------------------------------------------------------------
def decode(data):
    """bytes -> dict (JSON-able)."""
    if len(data) < 0x84 or struct.unpack_from('<I', data, 0)[0] != 16:
        raise FormatError('not a 16-sub-table action file')
    st = [struct.unpack_from('<II', data, 4 + 8 * i) for i in range(16)]
    pos = 0x84
    for i, (o, s) in enumerate(st):
        if o != pos:
            raise FormatError('sub-table %d at 0x%X, expected 0x%X (not contiguous)' % (i, o, pos))
        pos = o + s
    if pos != len(data):
        raise FormatError('file is %d bytes, sub-tables end at %d' % (len(data), pos))
    o0, s0 = st[0]
    if s0 < 64:
        raise FormatError('sub-table 0 too small')
    header = data[o0:o0 + 64]
    if struct.unpack_from('<I', header, 0)[0] != s0 - 0x20:
        raise FormatError('header dword != sub0 size - 0x20')
    words = struct.unpack_from('<30H', header, 4)
    for k, rec in ((1, REC_ACT), (2, REC_HIT), (3, REC_BR)):
        if st[k][1] % rec or words[COUNT_WORD[k]] != st[k][1] // rec:
            raise FormatError('sub-table %d: size %d / count %d do not fit 0x%X records' % (k, st[k][1], words[COUNT_WORD[k]], rec))
    n1 = words[0]
    sizes = struct.unpack_from('<%dH' % n1, data, o0 + 64)
    p = o0 + _align16(64 + 2 * n1)
    if p + sum(sizes) != o0 + s0 or any(data[o0 + 64 + 2 * n1:p]):
        raise FormatError('sub-table 0: sizes do not add up / pad not zero')
    actions = []
    total_l1 = 0
    o1 = st[1][0]
    for r in range(n1):
        w = struct.unpack_from('<%dH' % (sizes[r] // 2), data, p)
        ls, i = [], 0
        for _ in range(8):
            if i >= len(w):
                raise FormatError('action row %d: packed record shorter than 8 lists' % r)
            c = w[i]
            ls.append(list(w[i + 1:i + 1 + c]))
            i += 1 + c
        if any(w[i:]):
            raise FormatError('action row %d: data after list 7' % r)
        raw = data[o1 + r * REC_ACT:o1 + (r + 1) * REC_ACT]
        a = {'row': r}
        a.update(_get_fields(raw, ACTION_FIELDS))
        a['lists'] = ls
        if sizes[r] != _align16(2 * i):
            a['rec_size'] = sizes[r]
        a['raw'] = raw.hex()
        actions.append(a)
        total_l1 += len(ls[1])
        p += sizes[r]
    if words[TOTAL_L1_WORD] != total_l1 & 0xFFFF:
        raise FormatError('header L1 total %d != %d' % (words[TOTAL_L1_WORD], total_l1))

    def recs(k, size, spec):
        o, s = st[k]
        out = []
        for i in range(s // size):
            raw = data[o + i * size:o + (i + 1) * size]
            x = {'index': i}
            x.update(_get_fields(raw, spec))
            x['raw'] = raw.hex()
            out.append(x)
        return out
    doc = {'format': FORMAT, 'header': header.hex(), 'actions': actions, 'hits': recs(2, REC_HIT, HIT_FIELDS),
           'branches': recs(3, REC_BR, BRANCH_FIELDS), 'subs': {}}
    for k in range(4, 16):
        o, s = st[k]
        cnt = words[COUNT_WORD[k]]
        rec = SUB_REC.get(k) or (s // cnt if cnt and s % cnt == 0 else 0)
        blob = data[o:o + s]
        if rec and s % rec == 0 and s // rec == cnt:
            doc['subs'][str(k)] = {'rec': rec, 'records': [blob[i:i + rec].hex() for i in range(0, s, rec)]}
        else:
            doc['subs'][str(k)] = {'blob': blob.hex()}
    return doc


def encode(doc):
    """dict -> bytes. Rebuilds sizes, offsets, padding, header counts and the L1 total."""
    if doc.get('format') != FORMAT:
        raise FormatError('not a %s document' % FORMAT)
    acts = doc['actions']
    n1 = len(acts)
    sub1 = b''.join(_rec_bytes(a, REC_ACT, ACTION_FIELDS) for a in acts)
    packed, sizes, total_l1 = [], [], 0
    for a in acts:
        ls = a['lists']
        if len(ls) != 8:
            raise FormatError('action %s: %d lists, want 8' % (a.get('id'), len(ls)))
        b = _packed(ls)
        if 'rec_size' in a:
            if a['rec_size'] < len(b) or a['rec_size'] % 2:
                raise FormatError('action %s: rec_size %d too small' % (a.get('id'), a['rec_size']))
            b += bytes(a['rec_size'] - len(b))
        packed.append(b)
        sizes.append(len(b))
        total_l1 += len(ls[1])
    if n1 > 0xFFFF or max(sizes or [0]) > 0xFFFF:
        raise FormatError('too many actions / packed record too large')
    sub2 = b''.join(_rec_bytes(h, REC_HIT, HIT_FIELDS) for h in doc['hits'])
    sub3 = b''.join(_rec_bytes(b, REC_BR, BRANCH_FIELDS) for b in doc['branches'])
    subs = {1: sub1, 2: sub2, 3: sub3}
    counts = {1: n1, 2: len(doc['hits']), 3: len(doc['branches'])}
    for k in range(4, 16):
        s = doc['subs'][str(k)]
        if 'records' in s:
            for r in s['records']:
                if len(r) != 2 * s['rec']:
                    raise FormatError('sub %d: record of %d bytes, want %d' % (k, len(r) // 2, s['rec']))
            subs[k] = bytes.fromhex(''.join(s['records']))
            counts[k] = len(s['records'])
        else:
            subs[k] = bytes.fromhex(s['blob'])
    for k, c in counts.items():
        if c > 0xFFFF:
            raise FormatError('sub-table %d: %d records (u16 count)' % (k, c))
    header = bytearray(bytes.fromhex(doc['header']))
    if len(header) != 64:
        raise FormatError('header must be 64 bytes')
    s0 = _align16(64 + 2 * n1) + sum(sizes)
    struct.pack_into('<I', header, 0, s0 - 0x20)
    for k, c in counts.items():
        struct.pack_into('<H', header, 4 + 2 * COUNT_WORD[k], c)
    struct.pack_into('<H', header, 4 + 2 * TOTAL_L1_WORD, total_l1 & 0xFFFF)
    sub0 = bytes(header) + struct.pack('<%dH' % n1, *sizes)
    sub0 += bytes(_align16(len(sub0)) - len(sub0)) + b''.join(packed)
    subs[0] = sub0
    out = bytearray(struct.pack('<I', 16))
    pos = 0x84
    for k in range(16):
        out += struct.pack('<II', pos, len(subs[k]))
        pos += len(subs[k])
    for k in range(16):
        out += subs[k]
    return bytes(out)


# ---------------------------------------------------------------------------------------------------------------------------------
def dumps(doc):
    """JSON text with one record per line (diff friendly)."""
    parts = ['{"format": %s, "header": %s,' % (json.dumps(doc['format']), json.dumps(doc['header']))]
    for key in ('actions', 'hits', 'branches'):
        parts.append(' "%s": [' % key)
        parts.append(',\n'.join('  ' + json.dumps(r, separators=(',', ':')) for r in doc[key]))
        parts.append(' ],')
    parts.append(' "subs": ' + json.dumps(doc['subs'], separators=(',', ':')))
    for k in doc:
        if k not in ('format', 'header', 'actions', 'hits', 'branches', 'subs'):
            parts.append(' ,%s: %s' % (json.dumps(k), json.dumps(doc[k])))
    parts.append('}')
    return '\n'.join(parts) + '\n'


WEAPONS = {  # 'archive:<key>' -> archive_01 path prefix (DLC2; notes/moveset-2 sec. 1)
    'katana': '/C3/6664C00FC78C', 'odachi': '/55/B17131EE8FDC', 'yari': '/B4/6AEA89FC2C6A', 'nitou': '/29/D407C52B9A05',
    'ono': '/97/21535F7F2A4E', 'tonfa': '/FF/2A2B40C7E369', 'tekou': '/F8/306B0A7A297A', 'teono': '/21/C36CBAF2FCE8',
    'tasetsu': '/52/0A4B3C685F9C', 'nagigama': '/79/22CF24C28FFB', 'sude': '/9A/DCEDE3706BEE',
    'common_a': '/95/A50CA18D9378', 'common_b': '/88/2229E56A6C48',
}


def archive_file(key, game=None):
    """bytes of one installed archive_01 action file by weapon key or path prefix"""
    pre = WEAPONS.get(key, key).upper()
    hits = [(p, d) for p, d in archive_action_files(game) if p.upper().startswith(pre)]
    if len(hits) != 1:
        raise FormatError('%s: %d archive_01 files match' % (key, len(hits)))
    return hits[0][1]


def load_bytes(path):
    """file path, or 'archive:<weapon key>' (the installed archive_01 file)"""
    if path.startswith('archive:'):
        return archive_file(path[8:])
    with open(path, 'rb') as f:
        return f.read()


def load_any(path):
    """.json, binary action file or 'archive:<key>' -> doc"""
    data = load_bytes(path)
    if data[:1] == b'{':
        return json.loads(data.decode('utf-8'))
    return decode(data)


def archive_action_files(game=None):
    """yield (path, bytes) for every 16-sub-table file of the installed archive_01 (tools/n3lfm.py)."""
    here = os.path.dirname(os.path.abspath(__file__))
    sys.path.insert(0, os.path.join(here, '..'))
    import n3lfm
    lfm = n3lfm.Lfm(game or r'C:\Program Files (x86)\Steam\steamapps\common\Nioh3')
    for p in sorted(lfm.index):
        if lfm.source(p) != 'archive_01.bin':
            continue
        d = lfm.get(p)
        if len(d) >= 0x84 and struct.unpack_from('<I', d, 0)[0] == 16:
            yield p, d


def main(a):
    if len(a) >= 3 and a[0] == 'decode':
        doc = decode(open(a[1], 'rb').read())
        open(a[2], 'w', encoding='utf-8', newline='\n').write(dumps(doc))
        print('%s: %d actions, %d hits, %d branches -> %s' % (a[1], len(doc['actions']), len(doc['hits']), len(doc['branches']), a[2]))
        return 0
    if len(a) >= 3 and a[0] == 'encode':
        out = encode(json.load(open(a[1], encoding='utf-8')))
        open(a[2], 'wb').write(out)
        print('%s -> %s (%d bytes)' % (a[1], a[2], len(out)))
        return 0
    if len(a) >= 2 and a[0] == 'roundtrip':
        d = open(a[1], 'rb').read()
        ok = encode(json.loads(dumps(decode(d)))) == d
        print('%s: %s' % (a[1], 'identical' if ok else 'DIFFERENT'))
        return 0 if ok else 1
    if a and a[0] == 'roundtrip-archive':
        n = bad = 0
        for p, d in archive_action_files(a[1] if len(a) > 1 else None):
            n += 1
            try:
                ok = encode(json.loads(dumps(decode(d)))) == d
            except FormatError as e:
                ok = False
                print('%s: %s' % (p, e))
            if not ok:
                bad += 1
                print('%s: DIFFERENT' % p)
        print('%d files, %d identical, %d different' % (n, n - bad, bad))
        return 1 if bad or not n else 0
    print(__doc__)
    return 2


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
