r"""Build launcher/shrine/armor_models.tsv.gz: which armor appearance row (body-mask table key) uses which model/texture
assets, plus the armor names. Mod Forge uses it to tell which armor an outfit mod replaces and where its body mask goes.

Read-only on the game folder. Needs the RDB/KOD readers from the private RE tree (n3rdb.py, n3kod_full.py):
    py -I tools/armor/gen_armor_models.py <game dir> <dir with n3rdb.py + n3kod_full.py> <text_en.tsv> [out]

Chain per row (notes: moveset-9 section 2):
  mask table /6A/01BF238E... row key = CharacterKey
  -> MotorCommonSetting (root kidsobjdb 0x6D011726, object 0x61AD16CF) parallel arrays: name, loader DB, loader object
  -> loader object: CharacterSettingObjectDatabaseResourceNameHash (setting DB) + CharacterSettingObjectNameHash
  -> setting DB: WorldPQ model object -> DisplaysetObjectNameHash (+ AppendDisplaysetObjectNameHash)
  -> Displayset::Model (shared root kidsobjdb 0xB290631C): KTGLModelDataResourceHash (.g1m),
     TexturesRenderStateObjectHash -> TextureBindTableCSV {u32 idx, u32 obj} -> Render::Texture::Static ->
     KTGLTexContextResourceHash (.g1t / .g1ts)
  Names: item table word 47 (male) / 48 (female) = equip-model table (/E0/72A5...) col 0; that row's col 15 = key.
"""
import gzip, os, shutil, struct, sys, tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, '..'))
import n3lfm  # noqa: E402

MASK = '/6A/01BF238E807A0C896CAC414549C6300DE85F5C01AFB9D4EF2D7F07EEC975FC'
EQUIP = '/E0/72A5FB67CB4D60CAFD266FC5224E99529627E6231480350D507A65C21A6062'
ITEMS = '/2E/D4E1DB3B337317531B772F2D5F1017CA47C8D556D94855532421522EE24A79'
MOTOR_DB, MOTOR_OBJ, SHARED_DB = 0x6D011726, 0x61AD16CF, 0xB290631C


def table(L, path):
    b = L.get(path)
    n = struct.unpack_from('<I', b, 4)[0]
    st = (len(b) - 8) // n
    return [struct.unpack_from('<%dI' % (st // 4), b, 8 + st * i) for i in range(n)]


def main(game, tools, text_tsv, out):
    sys.path.insert(0, tools)
    import n3rdb as R
    import n3kod_full as K
    pkg = os.path.join(game, 'package')
    # vanilla rdb: Mod Forge keeps it as root.rdb.shrine-orig while outfits are on
    tmp = tempfile.mkdtemp()
    for ext in ('rdb', 'rdx'):
        src = os.path.join(pkg, 'root.%s.shrine-orig' % ext)
        shutil.copy(src if os.path.exists(src) else os.path.join(pkg, 'root.' + ext), os.path.join(tmp, 'root.' + ext))
    by = {e['ktid']: e for e in R.read_rdb(tmp, 'root')}
    shutil.rmtree(tmp)
    props = K.load_props()
    cache = {}

    def kod(k):
        if k not in cache:
            e = by.get(k)
            try:
                cache[k] = K.parse(R.get_data(pkg, e))[1] if e else []
            except Exception:
                cache[k] = []
        return cache[k]

    def cols(o):
        return {props.get(pk, '%x' % pk): [x[0] if len(x) == 1 else x for x in v] for ty, pk, v in o['cols']}

    def raw(k):
        e = by.get(k)
        return R.get_data(pkg, e) if e else b''

    motor = cols([o for o in kod(MOTOR_DB) if o['ktid'] == MOTOR_OBJ][0])
    keys = motor['CharacterKeyHashArray']
    names = bytes(motor['CharacterNameArray']).split(b'\0')
    ldb, lob = motor['CharacterSettingLoaderObjectDatabaseNameHashArray'], motor['CharacterSettingLoaderObjectNameHashArray']
    kidx = {k: i for i, k in enumerate(keys)}
    shared = {o['ktid']: o for o in kod(SHARED_DB)}

    def displayset_assets(ds, dbobjs):
        o = dbobjs.get(ds) or shared.get(ds)
        if not o:
            return set(), set()
        c = cols(o)
        models = set(x for x in c.get('KTGLModelDataResourceHash', []) if x)
        tex = set()
        for rs in c.get('TexturesRenderStateObjectHash', []):
            ro = dbobjs.get(rs) or shared.get(rs)
            if not ro:
                continue
            for csv in cols(ro).get('TextureBindTableCSVFileResourceHash', []):
                d = raw(csv)
                for i in range(0, len(d) - 7, 8):
                    to = shared.get(struct.unpack_from('<I', d, i + 4)[0]) or dbobjs.get(struct.unpack_from('<I', d, i + 4)[0])
                    if to:
                        tex.update(x for x in cols(to).get('KTGLTexContextResourceHash', []) if x)
        return models, tex

    L = n3lfm.Lfm(game)
    M, E, I = table(L, MASK), table(L, EQUIP), table(L, ITEMS)
    text = {}
    for line in open(text_tsv, encoding='utf8'):
        q = line.rstrip('\n').split('\t')
        if len(q) >= 4 and q[1].isdigit():
            text[int(q[1])] = q[3].replace('\t', ' ')
    ek = {r[0]: r for r in E}
    items = {}
    for k, r in enumerate(I):
        nm = text.get(r[26], '')
        if not nm or nm == 'DUMMY':
            continue
        for col, sex in ((47, 'M'), (48, 'F')):
            e = ek.get(r[col])
            if e:
                lst = items.setdefault(e[15], [])
                if (nm, sex) not in lst:
                    lst.append((nm, sex))
    rows, done = [], set()
    for r in M:
        key = r[0]
        if key in done:
            continue
        done.add(key)
        i = kidx.get(key)
        models, tex, cname = set(), set(), ''
        if i is not None:
            cname = names[i].decode('latin1') if i < len(names) else ''
            lo = [o for o in kod(ldb[i]) if o['ktid'] == lob[i]]
            if lo:
                lc = cols(lo[0])
                for sdb in lc.get('CharacterSettingObjectDatabaseResourceNameHash', []):
                    sobjs = {o['ktid']: o for o in kod(sdb)}
                    for o in sobjs.values():
                        c = cols(o)
                        for ds in c.get('DisplaysetObjectNameHash', []) + c.get('AppendDisplaysetObjectNameHash', []):
                            m, t = displayset_assets(ds, sobjs)
                            models |= m
                            tex |= t
        its = items.get(key, [])
        sex = 'F' if '_F_' in cname else ('M' if cname else '')
        rows.append('%08x\t%s\t%s\t%s\t%s\t%s' % (key, cname, sex, ','.join('%08x' % x for x in sorted(models)),
                                                  ','.join('%08x' % x for x in sorted(tex)),
                                                  ' / '.join(sorted(set(n for n, s in its)))))
    hdr = '# key\tname\tsex\tmodels\ttextures\titems  (tools/armor/gen_armor_models.py; game table rows %d)\n' % len(M)
    with open(out, 'wb') as fo, gzip.GzipFile(filename='', mode='wb', fileobj=fo, compresslevel=9, mtime=0) as f:
        f.write((hdr + '\n'.join(rows) + '\n').encode('utf-8'))
    print(len(rows), 'keys;', sum(1 for x in rows if x.split('\t')[3]), 'with models;',
          sum(1 for x in rows if x.split('\t')[5]), 'with names ->', out)


if __name__ == '__main__':
    a = sys.argv[1:]
    if len(a) < 3:
        print(__doc__)
        sys.exit(2)
    main(a[0], a[1], a[2], a[3] if len(a) > 3 else os.path.join(HERE, '..', '..', 'launcher', 'shrine', 'armor_models.tsv.gz'))
