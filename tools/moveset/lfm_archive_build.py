#!/usr/bin/env python3
r"""lfm_archive_build.py - build a data-only LFM override layer (archive_NN set) for Nioh 3. Stdlib only. Never writes to the game.

    py -I tools/moveset/lfm_archive_build.py build <in dir> <out dir> [--nn 20] [--game <dir>] [--compress]
    py -I tools/moveset/lfm_archive_build.py verify-shipped [--game <dir>] [--max-mb 30]
    py -I tools/moveset/lfm_archive_build.py check <out dir> [--nn 20] [--game <dir>]

<in dir>: one file per LFM FILE ID, named '<hex id>' or '<hex id>.<anything>' (e.g. 1D5F0.act). An id that the game's id table
already has REPLACES that file (same path, higher layer wins); a NEW id gets a new path 'XX/<62 hex>' = sha256('nioh3training/lfm/'
+ id) and, because ids are mapped once at boot from the id table (LFM entry /AE/50B70535..., archive_08), a copy of the CURRENT id
table (from the highest installed layer that has it) with the new {id, path} rows appended is added to the layer as well.

How the game reads it (notes/moveset-9 sec. 1, v2.02 / DLC2): LfmLoadOrders probes .\archive\lfm_order_NN.bin for NN = 0..31
(gaps allowed), LfmOpenArchives opens archive_NN.bin, LfmLoadInf reads load_inf_NN.bin; LfmFindEntry searches layer count-1 down to
0, so the highest NN wins. The shipped game uses 00..19.

Formats (reversed from the installed files; 'verify-shipped' rebuilds the shipped sets byte for byte):
  lfm_order_NN.bin  'LFMO', u32 1, u32 count, u32 0x20 (group table), u32 0x28 (entry table), u32 group-name offset, u32 first path
                    offset, u32 0 | group table {u32 0, u32 offset of "archive"} | count x {u32 group 0, u32 entry index, u32 path
                    offset} | "archive\0" | "/XX/<62 hex>\0" x count (no padding)
  archive_NN.bin    'LFMB', u32 0, u64 count, u64 file size, u64 0x1000 | count x {u64 offset, u64 usize, u64 csize, u32 compressed,
                    u32 0} | data: every entry 0x1000-aligned, zero padded, file size a multiple of 0x1000. Compressed entry = chunks of
                    16 KiB output, each {u32 0x8000 + zlib size, zlib stream} (or {u32 n < 0x8000, n raw bytes}), chunk starts 16-aligned, csize includes the padding.
  load_inf_NN.bin   u32 count, count x {u32 entry index, u32 usize, u32 compressed}
  id table          u32 0, u32 n, n x {u32 file id, u32 offset of the path relative to this row}, then the paths ("XX/<62 hex>\0" for
                    packed files, "archive/XX/<62 hex>\0" for loose ones), packed back to back.
Install: copy the three files (lfm_order_NN.bin, archive_NN.bin, load_inf_NN.bin) into <game>\archive\. Rollback: delete them.
The id-table copy is a snapshot: after a game update rebuild the layer (a stale table would hide new game files).
"""
import hashlib
import json
import os
import struct
import sys
import zlib

GAME = r'C:\Program Files (x86)\Steam\steamapps\common\Nioh3'
IDTAB_PATH = '/AE/50B70535D0EDD19523951019C533295915AE7D4F65FE37E351E09D3858A8C5'
ALIGN = 0x1000
CHUNK = 0x4000


def _arch(game):
    a = os.path.join(game, 'archive')
    return a if os.path.isdir(a) else game


# ---- parse -----------------------------------------------------------------------------------------------------------------------
def parse_order(b):
    if b[:4] != b'LFMO':
        raise ValueError('not an lfm_order file')
    ver, cnt, ogrp, oent, ostr, opath, z = struct.unpack_from('<7I', b, 4)
    if (ver, ogrp, oent, z) != (1, 0x20, 0x28, 0):
        raise ValueError('lfm_order header %r' % ((ver, ogrp, oent, z),))
    ents = []
    for i in range(cnt):
        g, idx, so = struct.unpack_from('<III', b, oent + 12 * i)
        ents.append((g, idx, b[so:b.index(b'\0', so)].decode()))
    return {'group': b[ostr:b.index(b'\0', ostr)].decode(), 'entries': ents}


def parse_archive_header(b):
    if b[:4] != b'LFMB':
        raise ValueError('not an LFMB archive')
    z, cnt, fsz, al = struct.unpack_from('<IQQQ', b, 4)
    rows = [struct.unpack_from('<QQQII', b, 0x20 + 32 * i) for i in range(cnt)]
    return {'count': cnt, 'size': fsz, 'align': al, 'rows': rows}


def parse_load_inf(b):
    n = struct.unpack_from('<I', b, 0)[0]
    return [struct.unpack_from('<III', b, 4 + 12 * i) for i in range(n)]


def inflate(stored, usize):
    out, p = bytearray(), 0
    while len(out) < usize:
        h = struct.unpack_from('<I', stored, p)[0]
        if h < 0x8000:      # stored chunk (seen in archive_13: a 0x2C-byte tail): h = raw size
            n = h
            out += stored[p + 4:p + 4 + n]
        else:
            n = h - 0x8000
            out += zlib.decompress(stored[p + 4:p + 4 + n])
        p = (p + 4 + n + 15) & ~15
    if len(out) != usize or p != len(stored):
        raise ValueError('inflate: %d of %d bytes, %d of %d stored' % (len(out), usize, p, len(stored)))
    return bytes(out)


def deflate(data):
    out = bytearray()
    for i in range(0, len(data), CHUNK):
        z = zlib.compress(data[i:i + CHUNK], 9)
        out += struct.pack('<I', 0x8000 + len(z)) + z
        out += bytes((-len(out)) % 16)
    return bytes(out)


class Layer:
    """one installed (or built) archive set: path -> (entry index, usize, csize, compressed, offset)"""
    def __init__(self, order, arch_path, inf):
        self.order = parse_order(order)
        self.arch_path = arch_path
        with open(arch_path, 'rb') as f:
            head = f.read(0x20)
            cnt = struct.unpack_from('<Q', head, 8)[0]
            f.seek(0)
            self.hdr = parse_archive_header(f.read(0x20 + 32 * cnt))
        self.inf = parse_load_inf(inf)
        self.by_path = {}
        for g, idx, p in self.order['entries']:
            self.by_path[p.upper()] = idx

    def read(self, path):
        idx = self.by_path[path.upper()]
        off, us, cs, comp, _ = self.hdr['rows'][idx]
        with open(self.arch_path, 'rb') as f:
            f.seek(off)
            st = f.read(cs)
        return inflate(st, us) if comp else st


def installed_layers(game, extra_dir=None, extra_nn=None):
    """{nn: Layer} as the game sees them (0..31), optionally with a built set in extra_dir as layer extra_nn"""
    arch = _arch(game)
    out = {}
    for nn in range(32):
        d = extra_dir if extra_nn == nn and extra_dir else arch
        o = os.path.join(d, 'lfm_order_%02d.bin' % nn)
        if not os.path.exists(o):
            continue
        out[nn] = Layer(open(o, 'rb').read(), os.path.join(d, 'archive_%02d.bin' % nn),
                        open(os.path.join(d, 'load_inf_%02d.bin' % nn), 'rb').read())
    return out


def find(layers, path):
    """LfmFindEntry: highest layer first -> (nn, Layer) or None"""
    for nn in sorted(layers, reverse=True):
        if path.upper() in layers[nn].by_path:
            return nn, layers[nn]
    return None


# ---- id table --------------------------------------------------------------------------------------------------------------------
def parse_idtab(b):
    z, n = struct.unpack_from('<II', b, 0)
    if z != 0:
        raise ValueError('id table: first dword not 0')
    rows = []
    for i in range(n):
        fid, rel = struct.unpack_from('<II', b, 8 + 8 * i)
        so = 8 + 8 * i + rel
        rows.append((fid, b[so:b.index(b'\0', so)].decode()))
    return rows


def build_idtab(rows):
    n = len(rows)
    head = bytearray(struct.pack('<II', 0, n))
    strs = bytearray()
    base = 8 + 8 * n
    for i, (fid, p) in enumerate(rows):
        head += struct.pack('<II', fid, base + len(strs) - (8 + 8 * i))
        strs += p.encode() + b'\0'
    return bytes(head + strs)


def id_path(fid):
    h = hashlib.sha256(('nioh3training/lfm/%X' % fid).encode()).hexdigest().upper()
    return '%s/%s' % (h[:2], h[2:])


# ---- build -----------------------------------------------------------------------------------------------------------------------
def build_set(entries):
    """entries: [(path '/XX/..', data bytes, compressed flag, stored bytes or None)] -> (order, archive, load_inf) bytes.
    stored = the bytes to write as they are (a shipped compressed blob); else data is stored raw or deflated per the flag."""
    n = len(entries)
    paths = [e[0] for e in entries]
    strs = b'archive\0'
    ostr = 0x28 + 12 * n
    opath = ostr + len(strs)
    order = bytearray(b'LFMO' + struct.pack('<7I', 1, n, 0x20, 0x28, ostr, opath, 0) + struct.pack('<II', 0, ostr))
    cur = opath
    for i, p in enumerate(paths):
        order += struct.pack('<III', 0, i, cur)
        cur += len(p) + 1
    order += strs + b''.join(p.encode() + b'\0' for p in paths)
    data_start = (0x20 + 32 * n + ALIGN - 1) // ALIGN * ALIGN
    rows, blobs, pos = [], [], data_start
    inf = bytearray(struct.pack('<I', n))
    for i, (p, data, comp, stored) in enumerate(entries):
        blob = stored if stored is not None else (deflate(data) if comp else data)
        rows.append((pos, len(data), len(blob), 1 if comp else 0))
        blobs.append(blob)
        inf += struct.pack('<III', i, len(data), 1 if comp else 0)
        pos = (pos + len(blob) + ALIGN - 1) // ALIGN * ALIGN
    total = max(pos, data_start)
    arch = bytearray(total)
    arch[0:0x20] = b'LFMB' + struct.pack('<IQQQ', 0, n, total, ALIGN)
    for i, (off, us, cs, c) in enumerate(rows):
        struct.pack_into('<QQQII', arch, 0x20 + 32 * i, off, us, cs, c, 0)
        arch[off:off + cs] = blobs[i]
    return bytes(order), bytes(arch), bytes(inf)


def read_input(in_dir):
    """{file id: bytes} from '<hex id>[.ext]' files"""
    out = {}
    for name in sorted(os.listdir(in_dir)):
        fp = os.path.join(in_dir, name)
        if not os.path.isfile(fp):
            continue
        stem = name.split('.')[0]
        try:
            fid = int(stem, 16)
        except ValueError:
            raise SystemExit('%s: name must start with a hex file id' % name)
        if fid in out:
            raise SystemExit('file id %X given twice' % fid)
        out[fid] = open(fp, 'rb').read()
    return out


def plan(files, game, nn):
    """-> (entries, report). Uses the CURRENT id table of the installed layers below nn."""
    layers = {k: v for k, v in installed_layers(game).items() if k < nn}
    hit = find(layers, IDTAB_PATH)
    if not hit:
        raise SystemExit('id table %s not found in the installed layers' % IDTAB_PATH)
    idrows = parse_idtab(hit[1].read(IDTAB_PATH))
    idmap = dict(idrows)
    entries, report, new_rows = [], [], []
    for fid, data in sorted(files.items()):
        if fid in idmap:
            p = idmap[fid]
            if p.startswith('archive/'):
                raise SystemExit('file id %X is a loose file (%s): loose files cannot be shadowed by a layer' % (fid, p))
            report.append('%X replaces %s (%d bytes)' % (fid, p, len(data)))
        else:
            p = id_path(fid)
            if any(q == p for _, q in idrows):
                raise SystemExit('path collision for %X' % fid)
            new_rows.append((fid, p))
            report.append('%X NEW -> %s (%d bytes)' % (fid, p, len(data)))
        entries.append(['/' + p, data])
    if new_rows:
        tab = build_idtab(idrows + new_rows)
        if parse_idtab(tab)[:len(idrows)] != idrows:
            raise SystemExit('id table rebuild mismatch')
        entries.append([IDTAB_PATH, tab])
        report.append('id table: %d rows from layer %02d + %d new (%d bytes)' % (len(idrows), hit[0], len(new_rows), len(tab)))
    return entries, report, new_rows


def check(out_dir, game, nn, expect=None):
    """parse the built layer back and resolve every path the way the game does (layers 0..nn, highest first)."""
    layers = installed_layers(game, out_dir, nn)
    if nn not in layers:
        raise SystemExit('no layer %02d in %s' % (nn, out_dir))
    me = layers[nn]
    lines = []
    for g, idx, p in me.order['entries']:
        nn2, lay = find(layers, p)
        if nn2 != nn:
            raise SystemExit('%s resolves to layer %02d, not %02d' % (p, nn2, nn))
        data = lay.read(p)
        inf = me.inf[idx]
        if inf[0] != idx or inf[1] != len(data):
            raise SystemExit('load_inf row %d does not match' % idx)
        lines.append('%s -> layer %02d entry %d, %d bytes, sha256 %s' % (p, nn2, idx, len(data), hashlib.sha256(data).hexdigest()[:16]))
        if expect is not None and p in expect and expect[p] != data:
            raise SystemExit('%s: content differs from the input' % p)
    hit = find(layers, IDTAB_PATH)
    idmap = dict(parse_idtab(hit[1].read(IDTAB_PATH)))
    lines.append('id table served from layer %02d: %d ids' % (hit[0], len(idmap)))
    return lines, idmap, layers


def main(a):
    game, nn, comp, max_mb = GAME, 20, False, 30
    rest = []
    i = 0
    while i < len(a):
        if a[i] == '--game':
            game = a[i + 1]; i += 2
        elif a[i] == '--nn':
            nn = int(a[i + 1]); i += 2
        elif a[i] == '--max-mb':
            max_mb = int(a[i + 1]); i += 2
        elif a[i] == '--compress':
            comp = True; i += 1
        else:
            rest.append(a[i]); i += 1
    if not 0 <= nn < 32:
        raise SystemExit('--nn must be 0..31 (the game probes 00..31)')
    arch = os.path.normcase(os.path.abspath(_arch(game)))
    if rest and rest[0] == 'build' and len(rest) == 3:
        out_dir = rest[2]
        if os.path.normcase(os.path.abspath(out_dir)).startswith(arch):
            raise SystemExit('refusing to write into the game folder; build elsewhere and copy the files by hand')
        files = read_input(rest[1])
        if not files:
            raise SystemExit('no input files')
        entries, report, new_rows = plan(files, game, nn)
        o, ar, inf = build_set([(p, d, comp, None) for p, d in entries])
        os.makedirs(out_dir, exist_ok=True)
        names = {'lfm_order_%02d.bin' % nn: o, 'archive_%02d.bin' % nn: ar, 'load_inf_%02d.bin' % nn: inf}
        for k, v in names.items():
            open(os.path.join(out_dir, k), 'wb').write(v)
        for r in report:
            print(r)
        lines, idmap, _ = check(out_dir, game, nn, {p: d for p, d in entries})
        for fid, p in new_rows:
            if idmap.get(fid) != p:
                raise SystemExit('new id %X does not resolve' % fid)
        for line in lines:
            print('check: ' + line)
        man = {'layer': nn, 'files': {k: {'size': len(v), 'sha256': hashlib.sha256(v).hexdigest()} for k, v in names.items()},
               'ids': {('%X' % fid): ('/' + idmap[fid] if fid in idmap else None) for fid in files}, 'new_ids': ['%X' % f for f, _ in new_rows],
               'install': 'copy the three files into <game>\\archive\\ (restart the game: layers are read at boot)',
               'rollback': 'delete <game>\\archive\\lfm_order_%02d.bin, archive_%02d.bin, load_inf_%02d.bin' % (nn, nn, nn)}
        open(os.path.join(out_dir, 'layer_%02d.manifest.json' % nn), 'w', encoding='utf-8', newline='\n').write(json.dumps(man, indent=1) + '\n')
        for k, v in names.items():
            print('%s %d bytes' % (k, len(v)))
        return 0
    if rest and rest[0] == 'check' and len(rest) == 2:
        lines, _, _ = check(rest[1], game, nn)
        print('\n'.join(lines))
        return 0
    if rest and rest[0] == 'verify-shipped':
        ad = _arch(game)
        bad = n = 0
        for k in range(32):
            op = os.path.join(ad, 'lfm_order_%02d.bin' % k)
            if not os.path.exists(op):
                continue
            ap, ip = os.path.join(ad, 'archive_%02d.bin' % k), os.path.join(ad, 'load_inf_%02d.bin' % k)
            ob, ib = open(op, 'rb').read(), open(ip, 'rb').read()
            order, inf = parse_order(ob), parse_load_inf(ib)
            big = os.path.getsize(ap) > max_mb << 20
            ab = None if big else open(ap, 'rb').read()
            hdr = parse_archive_header(ab if ab else open(ap, 'rb').read(0x20 + 32 * len(order['entries'])))
            ents = []
            for g, idx, p in order['entries']:
                off, us, cs, c, _ = hdr['rows'][idx]
                if idx != len(ents):
                    raise SystemExit('layer %02d: entry order is not the index order' % k)
                if ab is not None:
                    st = ab[off:off + cs]
                    data = inflate(st, us) if c else st
                    ents.append((p, data, c, st))
                else:
                    ents.append((p, b'\0' * us, c, b'\0' * cs))
            o2, a2, i2 = build_set(ents)
            same_o, same_i = o2 == ob, i2 == ib
            same_a = a2 == ab if ab is not None else a2[:0x20 + 32 * len(ents)] == open(ap, 'rb').read(0x20 + 32 * len(ents))
            n += 1
            ok = same_o and same_i and same_a
            bad += not ok
            print('layer %02d: %4d entries  lfm_order %s  load_inf %s  archive %s%s' % (
                k, len(ents), 'identical' if same_o else 'DIFF', 'identical' if same_i else 'DIFF',
                ('identical' if same_a else 'DIFF') if ab is not None else ('header identical' if same_a else 'header DIFF'),
                ' (> %d MB: header and table only)' % max_mb if big else ''))
        print('%d layers, %d differ' % (n, bad))
        return 1 if bad else 0
    print(__doc__)
    return 2


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
