r"""Build launcher/shrine/outfit_targets.tsv: Nioh 3 armor models a converted Nioh 2 outfit can take the place of (Nioh2Convert.cs),
with the numbers of their textures in the order the model's materials count them. Numbers only, nothing out of the game files.

Read-only on the game folder. Needs the RDB/KOD readers from the private RE tree, as gen_armor_models.py:
    py -I tools/armor/gen_outfit_targets.py <game dir> <dir with n3rdb.py + n3kod_full.py> [out]

Kept: named armor whose main mesh is an ordinary skinned mesh (no cloth simulation) with the common set of textures, a BC7 reflectance
texture (the packing Nioh 2 uses too) and textures that only the same armor of the other sex shares. Best first: big textures, no cloth.
"""
import collections, gzip, os, shutil, struct, sys, tempfile, zlib

HERE = os.path.dirname(os.path.abspath(__file__))
MODELS = os.path.join(HERE, '..', '..', 'launcher', 'shrine', 'armor_models.tsv.gz')
SHARED_DB = 0xB290631C
COMMON = {1, 2, 3, 5, 19, 24, 47, 49}
PER_SLOT = {'CHEST': 60, 'LEG': 60}   # cloth is matched by shape there; elsewhere the first 14 are plenty


def kt_hash(name):
    h, k = 0, 1
    for c in name.encode():
        k = k * 31 & 0xFFFFFFFF
        h = (h + k * c) & 0xFFFFFFFF
    return h


def meshes(d):
    """Per mesh: points, stride, has BINORMAL (cloth), material as {type: (sub type, texture index)}."""
    at, n = struct.unpack_from('<I', d, 12)[0], struct.unpack_from('<I', d, 20)[0]
    geo = None
    for _ in range(n):
        size = struct.unpack_from('<I', d, at + 8)[0]
        if d[at:at + 4] == b'GM1G':
            geo = at
        at += size
    sec, o = {}, geo + 48
    for _ in range(struct.unpack_from('<I', d, geo + 44)[0]):
        tag, size, count = struct.unpack_from('<III', d, o)
        sec[tag] = (o + 12, count)
        o += size
    o, c = sec[0x10004]
    strides = []
    for _ in range(c):
        _, st, ct, _ = struct.unpack_from('<4I', d, o)
        strides.append(st)
        o += 16 + st * ct
    o, c = sec[0x10005]
    lay = []
    for _ in range(c):
        nb = struct.unpack_from('<I', d, o)[0]
        bufs = struct.unpack_from('<%dI' % nb, d, o + 4)
        o += 4 + 4 * nb
        na = struct.unpack_from('<I', d, o)[0]
        lay.append((bufs, any(d[o + 4 + 8 * i + 6] == 7 for i in range(na))))
        o += 4 + 8 * na
    o, c = sec[0x10002]
    mats = []
    for _ in range(c):
        k = struct.unpack_from('<I', d, o + 4)[0]
        o += 16
        m = {}
        for i in range(k):
            ix, _, ty, sub = struct.unpack_from('<4H', d, o + 12 * i)
            m.setdefault(ty, (sub, ix))
        mats.append(m)
        o += 12 * k
    o, c = sec[0x10008]
    subs = [struct.unpack_from('<14I', d, o + 56 * i) for i in range(c)]
    return [(s[11], strides[lay[s[1]][0][0]], lay[s[1]][1], mats[s[6]]) for s in subs], mats


def main(game, tools, out):
    sys.path.insert(0, tools)
    import n3rdb as R
    import n3kod_full as K
    pkg = os.path.join(game, 'package')
    tmp = tempfile.mkdtemp()
    for e in ('rdb', 'rdx'):
        s = os.path.join(pkg, 'root.%s.shrine-orig' % e)
        shutil.copy(s if os.path.exists(s) else os.path.join(pkg, 'root.' + e), os.path.join(tmp, 'root.' + e))
    by = {e['ktid']: e for e in R.read_rdb(tmp, 'root')}
    shutil.rmtree(tmp)

    prop = {kt_hash(n): n for n in ('KTGLModelDataResourceHash', 'TexturesRenderStateObjectHash', 'TextureBindTableCSVFileResourceHash', 'KTGLTexContextResourceHash')}
    objs = {x['ktid']: x for x in K.parse(R.get_data(pkg, by[SHARED_DB]))[1]}

    def cols(o):
        return {prop[pk]: [x[0] for x in v] for _, pk, v in o['cols'] if pk in prop}

    order = {}
    for o in objs.values():
        c = cols(o)
        for m in c.get('KTGLModelDataResourceHash', []):
            for state in c.get('TexturesRenderStateObjectHash', []):
                for csv in cols(objs[state]).get('TextureBindTableCSVFileResourceHash', []) if state in objs else []:
                    if csv not in by or m in order:
                        continue
                    d = R.get_data(pkg, by[csv])
                    order[m] = {}
                    for i in range(0, len(d) - 7, 8):
                        ix, ob = struct.unpack_from('<II', d, i)
                        t = [x for x in cols(objs[ob]).get('KTGLTexContextResourceHash', []) if x] if ob in objs else []
                        if t:
                            order[m][ix] = t[0]

    rows, users, sexes = {}, collections.defaultdict(set), collections.defaultdict(set)
    for line in gzip.open(MODELS, 'rt', encoding='utf8'):
        q = line.rstrip('\n').split('\t')
        if len(q) < 6 or '_P_EQ_' not in q[1]:
            continue
        base = q[1].replace('_F_P_EQ_', '_P_EQ_')
        for h in (int(x, 16) for x in q[3].split(',') if x):
            rows.setdefault(h, dict(base=base, sex=q[2], slot=q[1].split('_EQ_')[1], item=q[5]))
            for t in order.get(h, {}).values():
                users[t].add(base)
                sexes[t].add(q[2])

    def head(h):
        e = by[h]
        with open(os.path.join(pkg, e['cont']), 'rb') as f:
            size, _, flags = R.read_idrk(f, e['loc'][1])
            if flags >> 20 & 0x3F == 4:
                n = struct.unpack('<H', f.read(2))[0]
                f.read(8)
                d = zlib.decompress(f.read(n))
            else:
                d = f.read(min(size, 256))
        p = struct.unpack_from('<I', d, 12)[0]
        p += struct.unpack_from('<I', d, p)[0]
        return d[p + 1], 1 << (d[p + 2] & 15)

    found = collections.defaultdict(list)
    for h, r in rows.items():
        o = order.get(h)
        if not r['item'] or not o or h not in by:
            continue
        ms, _ = meshes(R.get_data(pkg, by[h]))
        plain = [m for m in ms if not m[2] and m[1] == 56]
        if not plain:
            continue
        mat = max(plain, key=lambda m: m[0])[3]
        if not {1, 2, 3} <= set(mat) or not set(mat) <= COMMON or mat[2][0] != 59 or any(ix not in o for _, ix in mat.values()):
            continue
        tex = {ty: o[mat[ty][1]] for ty in (1, 2, 3, 5) if ty in mat}
        if any(users[t] != {r['base']} for t in tex.values()):
            continue
        (cf, cw), (rf, rw) = head(tex[1]), head(tex[2])
        if rf != 0x5F or cf not in (0x59, 0x5F) or cw < 1024:
            continue
        cloth = sum(m[2] for m in ms)
        found[r['sex'], r['slot']].append((-min(cw, 2 * rw), cloth > 0, -len(plain), h, cf == 0x5F,
                                         ['%08x%s' % (o.get(i, 0), '*' if len(users[o.get(i, 0)]) > 1 else '+' if len(sexes[o.get(i, 0)]) > 1 else '') for i in range(max(o) + 1)], cw))
    with open(out, 'w', encoding='utf8', newline='\n') as f:
        f.write('# model\tsex\tslot\tholes (1: its colour texture has alpha)\tcolour texture size\ttextures in material order (*: other armor uses it too, +: this armor of the other sex uses it too)  (tools/armor/gen_outfit_targets.py)\n')
        for key in sorted(found):
            for c in sorted(found[key])[:PER_SLOT.get(key[1], 14)]:
                f.write('%08x\t%s\t%s\t%d\t%d\t%s\n' % (c[3], key[0], key[1], c[4], c[6], ','.join(c[5])))
            alone = [c for c in found[key] if not any(x.endswith('+') for x in c[5])]
            print(key, len(found[key]), 'with textures of their own:', len(alone))


if __name__ == '__main__':
    main(sys.argv[1], sys.argv[2], sys.argv[3] if len(sys.argv) > 3 else os.path.join(HERE, '..', '..', 'launcher', 'shrine', 'outfit_targets.tsv'))
