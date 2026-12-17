#!/usr/bin/env python3
r"""kit_override.py - read the weapon kits (MotorCharacterSetting) and build an override of the aggregate kit DB 0x2082ad97 that
appends action (motion) hashes to one kit. Stdlib only; reads root.rdb read-only; writes only where told.

    py -I tools/moveset/kit_override.py hashes <out.json> CP_HUMAN_KATANA CP_HUMAN_TACHI ...
    py -I tools/moveset/kit_override.py add <out.kidsobjdb> <kit> <source kit> <hash> [<hash> ...]
    options: --pkg <game>\package

Chain (notes/moveset-7 sec. 3): kidshash(kit name) -> MotorCommonSetting (root objdb 0x6D011726).CharacterKeyHashArray[i] ->
CharacterSettingObjectNameHashArray[i] = MotorCharacterSetting object in the AGGREGATE objdb 0x2082AD97 (all 2321 kits, DLC2-current)
-> CharacterActionObjectNameHashArray (runtime: linear search by hash, A0B28; order irrelevant) + parallel CharacterActionGroupIDArray.
'add' appends each hash with the group id it has in the source kit (both arrays stay parallel), grows the object (esz) and the file
total (header +0x18). Nothing else moves: objects are walked sequentially, 4-aligned, and +8 bytes per hash keeps the alignment.
The output is the FULL raw objdb file (KTID 0x2082AD97, ~9.4 MB): it is an RDB (root.rdb) file, not an LFM file, so it is served by
a root.rdb file override (e.g. LooseFileLoader by KTID), not by archive_20.
"""
import json
import os
import struct
import sys
import zlib

PKG = r'C:\Program Files (x86)\Steam\steamapps\common\Nioh3\package'
COMMON_DB, AGG_DB = 0x6D011726, 0x2082AD97
SWAP = {0x71b15943: 0x5b7e3973, 0x10743126: 0xfa411156, 0x9e377889: 0x880458b9}  # GetRowMotionHash 28CA30
TYPE_SIZE = {0: 1, 1: 1, 2: 2, 3: 2, 4: 4, 5: 4, 6: 8, 7: 8, 8: 4, 10: 16, 12: 8, 13: 12}


def kidshash(s):
    h, p = 0, 31
    for c in s.encode():
        h = (h + c * p) & 0xFFFFFFFF
        p = (p * 31) & 0xFFFFFFFF
    return h


P_ACT, P_GRP = kidshash('CharacterActionObjectNameHashArray'), kidshash('CharacterActionGroupIDArray')
P_KEY, P_SET = kidshash('CharacterKeyHashArray'), kidshash('CharacterSettingObjectNameHashArray')


# ---- root.rdb (read-only; same layout as data/tools/n3rdb.py) ----------------------------------------------------------------------
def rdb_entry(pkg, ktid, name='root'):
    rdx = open(os.path.join(pkg, name + '.rdx'), 'rb').read()
    fids = {struct.unpack_from('<H', rdx, i)[0]: struct.unpack_from('<I', rdx, i + 4)[0] for i in range(0, len(rdx) - 7, 8)}
    d = open(os.path.join(pkg, name + '.rdb'), 'rb').read()
    if d[:4] != b'_DRK':
        raise ValueError('bad rdb')
    count = struct.unpack_from('<i', d, 16)[0]
    folder = d[24:32].rstrip(b'\0').decode()
    pos = 32
    for _ in range(count):
        pos = (pos + 3) & ~3
        _, esize, dsize, fsize, etype, kt, tk, flags = struct.unpack_from('<IqqqIIII', d, pos + 4)
        pos += 48 + max(esize - dsize - 48, 0)
        loc = None
        if dsize == 0x11:
            nf, hi = struct.unpack_from('<HB', d, pos)
            lo, sz, fid = struct.unpack_from('<IIH', d, pos + 6)
            loc = (nf, (hi << 32) | lo, sz, fid)
        elif dsize == 0x0D:
            loc = struct.unpack_from('<HIIH', d, pos)
        pos += dsize
        if kt == ktid and loc:
            cont = '%s%02x/0x%08x.file' % (folder, kt & 0xFF, kt) if loc[0] == 0xC01 else '0x%08x.fdata' % fids.get(loc[3], 0)
            return os.path.join(pkg, cont), (loc[1] if loc[0] != 0xC01 else 0)
    raise KeyError('KTID %08x not in %s.rdb' % (ktid, name))


def rdb_data(pkg, ktid):
    path, off = rdb_entry(pkg, ktid)
    with open(path, 'rb') as f:
        f.seek(off)
        h = f.read(56)
        if h[:4] != b'IDRK':
            raise ValueError('no IDRK for %08x' % ktid)
        _, _, usz, pds, _, _, flags, _, pc = struct.unpack_from('<qqqiiiIIi', h, 8)
        if pc > 0:
            f.read(pc * 12 + pds)
        comp = (flags >> 20) & 0x3F
        if comp not in (1, 4):
            return f.read(usz)
        out = bytearray()
        while len(out) < usz:
            if comp == 4:
                z = struct.unpack('<H', f.read(2))[0]
                f.read(8)
            else:
                z = struct.unpack('<I', f.read(4))[0]
            if z in (0, 0xFFFFFFFF):
                break
            out += zlib.decompress(f.read(z))
        return bytes(out)


# ---- KIDS objdb ------------------------------------------------------------------------------------------------------------------------
class ObjDB:
    def __init__(self, data):
        if data[:4] != b'_DOK':
            raise ValueError('not a KIDS objdb')
        self.d = bytearray(data)
        hsize, _, n = struct.unpack_from('<III', data, 8)
        if struct.unpack_from('<I', data, 24)[0] != len(data):
            raise ValueError('objdb total size field != file size')
        self.pos, p = {}, hsize
        for _ in range(n):
            if data[p:p + 4] not in (b'IDOK', b'RDOK'):
                raise ValueError('bad object at %x' % p)
            esz, kt = struct.unpack_from('<II', data, p + 8)
            self.pos[kt] = p
            p = (p + esz + 3) & ~3
        if p != len(data):
            raise ValueError('objects end at %x, file %x' % (p, len(data)))

    def columns(self, kt):
        """[(type, count, prop, data offset)]"""
        p = self.pos[kt]
        d = self.d
        if d[p:p + 4] == b'IDOK':
            ncol, q = struct.unpack_from('<I', d, p + 20)[0], p + 24
        else:
            ncol, q = struct.unpack_from('<I', d, p + 24)[0], p + 28
        cols = [struct.unpack_from('<iII', d, q + 12 * i) for i in range(ncol)]
        q += 12 * ncol
        out = []
        for ty, rc, pk in cols:
            out.append((ty, rc, pk, q))
            q += rc * TYPE_SIZE[ty]
        return out

    def get(self, kt, prop):
        for ty, rc, pk, q in self.columns(kt):
            if pk == prop:
                ch = {4: 'i', 5: 'I'}[ty]
                return list(struct.unpack_from('<%d%s' % (rc, ch), self.d, q))
        raise KeyError('object %08x has no property %08x' % (kt, prop))

    def find_with(self, prop):
        for kt in self.pos:
            if any(pk == prop for _, _, pk, _ in self.columns(kt)):
                return kt
        raise KeyError('no object with property %08x' % prop)

    def append_u32(self, kt, values_by_prop):
        """append u32 values to array columns of one IDOK object (in place)"""
        p = self.pos[kt]
        if self.d[p:p + 4] != b'IDOK':
            raise ValueError('only IDOK objects are edited')
        cols = self.columns(kt)
        head = p + 24
        add_total = 0
        # back to front so earlier offsets stay valid
        for i in range(len(cols) - 1, -1, -1):
            ty, rc, pk, q = cols[i]
            vals = values_by_prop.get(pk)
            if not vals:
                continue
            if ty not in (4, 5):
                raise ValueError('property %08x is not a u32 array' % pk)
            end = q + rc * 4
            self.d[end:end] = struct.pack('<%dI' % len(vals), *vals)
            struct.pack_into('<I', self.d, head + 12 * i + 4, rc + len(vals))
            add_total += 4 * len(vals)
        esz = struct.unpack_from('<I', self.d, p + 8)[0]
        struct.pack_into('<I', self.d, p + 8, esz + add_total)
        struct.pack_into('<I', self.d, 24, len(self.d))
        moved = {k: (v + add_total if v > p else v) for k, v in self.pos.items()}
        self.pos = moved
        return add_total


def kit_object(common, name):
    mcs = common.find_with(P_KEY)
    keys = common.get(mcs, P_KEY)
    key = kidshash(name)
    if key not in keys:
        raise KeyError('%s (%08x) not in MotorCommonSetting' % (name, key))
    return common.get(mcs, P_SET)[keys.index(key)]


def load(pkg):
    return ObjDB(rdb_data(pkg, COMMON_DB)), ObjDB(rdb_data(pkg, AGG_DB))


def kit_hashes(common, agg, name):
    so = kit_object(common, name)
    return so, agg.get(so, P_ACT), agg.get(so, P_GRP)


def build_add(common, agg, kit, src_kit, hashes):
    so, have, _ = kit_hashes(common, agg, kit)
    _, sh, sg = kit_hashes(common, agg, src_kit)
    hs, gs = [], []
    for h in hashes:
        h = SWAP.get(h, h)
        if h in have:
            continue
        if h not in sh:
            raise KeyError('hash %08x is not in %s' % (h, src_kit))
        hs.append(h)
        gs.append(sg[sh.index(h)])
    if hs:
        agg.append_u32(so, {P_ACT: hs, P_GRP: gs})
    return so, hs, gs


def main(a):
    pkg = PKG
    if '--pkg' in a:
        i = a.index('--pkg')
        pkg = a[i + 1]
        a = a[:i] + a[i + 2:]
    if len(a) >= 3 and a[0] == 'hashes':
        common, agg = load(pkg)
        out = {}
        for k in a[2:]:
            so, h, g = kit_hashes(common, agg, k)
            out[k] = {'object': '%08x' % so, 'hashes': ['%08x' % x for x in h], 'groups': g}
            print('%s: object %08x, %d action hashes' % (k, so, len(h)))
        open(a[1], 'w', encoding='utf-8', newline='\n').write(json.dumps(out) + '\n')
        return 0
    if len(a) >= 5 and a[0] == 'add':
        common, agg = load(pkg)
        so, hs, gs = build_add(common, agg, a[2], a[3], [int(x, 16) for x in a[4:]])
        ObjDB(bytes(agg.d))  # parses back
        if hs:
            open(a[1], 'wb').write(bytes(agg.d))
        print('%s (object %08x): appended %s (groups %s) -> %s (%d bytes)%s' % (
            a[2], so, ' '.join('%08x' % h for h in hs) or 'nothing (all present)', gs, a[1], len(agg.d), '' if hs else ' - not written'))
        return 0
    print(__doc__)
    return 2


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
