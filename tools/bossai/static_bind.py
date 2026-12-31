r"""Static boss -> action-file binding from the game's own character tables (TASK #158394, human #157000; no game, no per-boss rows #87625).

    py -I tools/bossai/static_bind.py [--check]     print the binding per catalog boss; --check compares with the runtime sweep

Bosses the autobind sweep (notes/auto-movelist/summary.tsv) and the live fight logs (notes/boss-brain-live.tsv) never saw had no
action files, so the census listed them moves=no. The game data carries the same link the runtime follows:
  1. catalog placement_id -> notes/rematch-enemy-index.csv char_id (the placement's character row); the boss name in
     notes/boss-names.csv is the fallback when the placement is not in the index.
  2. chara table archive_03/C4/E1CBAE.. (header 00 22 04 20, u32 count, entries of 0x398 from +8):
       +0x008 u32 char_id
       +0x124 u32 weapon type id (human NPCs)
       +0x254 / +0x258 / +0x25C / +0x260 u32 action-setting character keys (kidshash of the CHARA name, data/stage_names.tsv)
  3. weapon table archive_03/5F/FA7D6B.. (same header, 19 entries of 0x1C): +0x00 weapon type id, +0x14 CP_HUMAN_<weapon> key.
     Human template: when the slots hold CP_HUMAN_COMMON, the runtime layers COMMON + the weapon type's CP_HUMAN layer
     (sweep: Marubashi slot KATANA_NINJA but weapon YARI -> runtime YARI file); without COMMON the slots are used as they are
     (Kajiwara slot CP_HUMAN_TEONO -> TEONO file).
  5. (TASK #172846) a layer whose key owns no file takes the file the game loads by id: chara row +0x21C (slot keys) or weapon
     table +0x08 (the weapon layer) is a u32 file id; the file-id table archive_08 AE/50B70535.. (u32 0, u32 count, count x
     {u32 id, i32 offset of the path string from the record}, the one LFM path hard-coded in the exe, read by 0x3F5BA0/0x3F5C30)
     gives its archive path. Proven on data: Yoritomo row +0x21C 0x8380 = FA/5FBD421B.., KATANA weapon +0x08 0x7069 = C36664C0..;
     the 8 yokai keys with no setting DB (CE_TESSO_00 ..) get exactly the files the live sweep saw.
  4. character key -> action file: owner column of mod/Nioh3Training/Nioh3Training_actionsets.tsv (tools/gen_actionsets.py);
     of several files of one owner the primary one = most action hashes found in the owner's setting DB
     (notes/boss-action-bind-auto.tsv 'hit'), else most action hashes in the file.
"""
import argparse
import collections
import csv
import glob
import os
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))  # py -I drops the script dir

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
# Private inputs (data/extract, data/stage_names.tsv, notes/*) are not in the public tree: --data <dir> adds roots searched after
# ROOT, first hit wins (dpath). Nothing in fastrel runs these tools; without the data they stop with a FileNotFoundError naming
# the missing input.
DATA = []


def dpath(*rel):
    for r in [ROOT] + DATA:
        p = os.path.join(r, *rel)
        if os.path.exists(p):
            return p
    raise FileNotFoundError('private input %s not found under %s (pass --data <dir holding it>)' % ('/'.join(rel), [ROOT] + DATA))


def dpath_opt(*rel):
    try:
        return dpath(*rel)
    except FileNotFoundError:
        return ''
CHARA = 'C4/E1CBAE0841F7ECE87BD581BA0998F242FE69C4449DB57A473D072E0EB85FAC'
WEAPON = '5F/FA7D6BB01549B687317D1*'
FILEIDS = 'AE/50B70535D0EDD19523951019C533295915AE7D4F65FE37E351E09D3858A8C5'   # archive_08 entry 0
ROW_FILE, WEAPON_FILE = 0x21C, 0x08
ENT, WENT = 0x398, 0x1C
SLOTS = (0x254, 0x258, 0x25C, 0x260)


def kh(s):
    h, p = 0, 31
    for c in s.encode():
        h = (h + c * p) & 0xFFFFFFFF
        p = (p * 31) & 0xFFFFFFFF
    return h


def _table(path, stride):
    b = open(path, 'rb').read()
    if b[:4] != b'\x00\x22\x04\x20':
        raise ValueError('not a 00 22 04 20 table: %s' % path)
    n = struct.unpack_from('<I', b, 4)[0]
    if 8 + n * stride > len(b):
        raise ValueError('table %s: %d x 0x%X does not fit %d bytes' % (path, n, stride, len(b)))
    return b, [8 + i * stride for i in range(n)]


def file_ids(path):
    """archive_08 file-id table -> {u32 file id: 64-hex archive key}"""
    b = open(path, 'rb').read()
    out = {}
    for i in range(struct.unpack_from('<I', b, 4)[0]):
        e = 8 + i * 8
        fid, off = struct.unpack_from('<Ii', b, e)
        q = b[e + off:b.index(b'\0', e + off)].decode()
        out[fid] = q.replace('archive/', '').replace('/', '').upper()
    return out


def _archive03(roots):
    for r in roots:
        p = os.path.join(r, 'data', 'extract', 'lfm', 'archive_03')
        if os.path.isfile(os.path.join(p, CHARA)):
            return p
    return None


class Binder:
    def __init__(self, root=ROOT, extra_roots=()):
        DATA.extend(r for r in extra_roots if r and r not in DATA)
        sib = [os.path.join(os.path.dirname(root), n) for n in ('nioh3-engine', 'nioh3-autobind', 'nioh3-autoframe')]
        a3 = _archive03([root] + DATA + sib)
        if not a3:
            raise FileNotFoundError('archive_03 chara table not extracted (data/extract/lfm/archive_03/%s)' % CHARA)
        self.names = {}
        for ln in open(dpath('data', 'stage_names.tsv'), encoding='utf-8'):
            f = ln.rstrip('\n').split('\t')
            if len(f) > 2 and f[1] == 'chara':
                self.names[kh(f[2])] = f[2]
        # TASK #160790 (human #160784), notes/chara-key-settings.tsv (chara_key_settings.py): keys whose loader DB is in no package of
        # the game (CE_BANDIT_01, the human soldiers' key: loader 5f02a3e7) and keys whose setting DB actions all lie in the
        # CP_HUMAN_COMMON files (CE_SKELETON_M_00: 69 of 69)
        self.noloader, self.commononly = set(), set()
        p = dpath_opt('notes', 'chara-key-settings.tsv')
        if p:
            for r in csv.DictReader(open(p, encoding='utf-8'), delimiter='\t'):
                if r['loader'] == 'absent':
                    self.noloader.add(r['key'])
                elif int(r['actions']) and r['actions'] == r['in_common']:
                    self.commononly.add(r['key'])
        self.known = set(self.names.values())
        b, offs = _table(os.path.join(a3, CHARA), ENT)
        self.chara = {struct.unpack_from('<I', b, o + 8)[0]: (b, o) for o in offs}
        wp = glob.glob(os.path.join(a3, WEAPON))
        wb, woffs = _table(wp[0], WENT)
        self.weapon = {struct.unpack_from('<I', wb, o)[0]: struct.unpack_from('<I', wb, o + 0x14)[0] for o in woffs}
        self.weapon.pop(0, None)
        self.wfile = {struct.unpack_from('<I', wb, o + 0x14)[0]: struct.unpack_from('<I', wb, o + WEAPON_FILE)[0] for o in woffs}
        fp = os.path.join(os.path.dirname(a3), 'archive_08', FILEIDS)
        self.fileid = file_ids(fp) if os.path.isfile(fp) else {}
        hit = {}
        for r in csv.DictReader(open(dpath('notes', 'boss-action-bind-auto.tsv'), encoding='utf-8'), delimiter='\t'):
            hit[r['file'].replace('/', '').upper()[:64]] = int(r['hit'])
        by = collections.defaultdict(list)
        for ln in open(os.path.join(root, 'mod', 'Nioh3Training', 'Nioh3Training_actionsets.tsv'), encoding='utf-8'):
            f = ln.rstrip('\n').split('\t')
            if ln.startswith('#') or len(f) < 4 or f[1] == '?':
                continue
            k = f[0].upper()
            by[f[1]].append((hit.get(k, -1), len([x for x in f[3].split(',') if x]), k))
        self.primary = {n: max(v)[2] for n, v in by.items()}
        # TASK #160280: owners auto_bind found that the shipped actionsets list leaves '?' (regular enemies: their setting DBs were
        # never named, and a file that also carries shared actions missed the file-hash owner score); the actionsets owner wins
        own = collections.defaultdict(list)
        for r in csv.DictReader(open(dpath('notes', 'boss-action-bind-auto.tsv'), encoding='utf-8'), delimiter='\t'):
            for n in filter(None, r['char_name'].split(',')):
                own[n].append((int(r['hit']), float(r['score']), r['file'].replace('/', '').upper()[:64]))
        for n, v in own.items():
            self.primary.setdefault(n, max(v)[2])
        self.rows = {k: (o, int(r)) for o, v in by.items() for _, r, k in v}       # file key -> (owner, action hash count)
        self.rows.update({k: ('?', r) for k, (o, r) in self._ownerless(root).items()})
        self.place = {}
        for r in csv.DictReader(open(dpath('notes', 'rematch-enemy-index.csv'), encoding='utf-8')):
            self.place.setdefault(r['placement_id'], int(r['char_id']))
        self.byname = collections.defaultdict(list)
        for r in csv.DictReader(open(dpath('notes', 'boss-names.csv'), encoding='utf-8')):
            self.byname[r['english_name']].append(int(r['char_id']))
        self.lname = collections.defaultdict(list)   # lower-case name -> char ids (catalog 'Tsurara-Onna' = table 'Tsurara-onna', #159744)
        for n, v in self.byname.items():
            self.lname[n.lower()].extend(v)
        place, self.alias = {}, {}
        for r in csv.DictReader(open(dpath('notes', 'rematch-all-bosses.csv'), encoding='utf-8')):
            place.setdefault(r['boss'], r['placement_id'])
            self.alias.setdefault(r['boss'], [a.split(' (')[0].strip() for a in r.get('aliases', '').split(';') if a.strip()])
        p = dpath_opt('notes', 'auto-movelist', 'summary.tsv')
        sweep = [(r['boss'].split(' (')[0], r['files'])
                 for r in csv.DictReader(open(p, encoding='utf-8'), delimiter='\t')] if p else []
        # record key (+0x64) -> row, and the chr(s) Boss Match spawns per boss (brain_census.boss_chrs, #159640/#159744)
        self.bykey = {struct.unpack_from('<I', b_, o_ + 0x64)[0]: c for c, (b_, o_) in self.chara.items()}
        import brain_census
        self.chrs = brain_census.boss_chrs()
        self.learned = self.learn(sweep, place)

    @staticmethod
    def _ownerless(root):
        out = {}
        for ln in open(os.path.join(root, 'mod', 'Nioh3Training', 'Nioh3Training_actionsets.tsv'), encoding='utf-8'):
            f = ln.rstrip('\n').split('\t')
            if not ln.startswith('#') and len(f) >= 4 and f[1] == '?':
                out[f[0].upper()] = ('?', len([x for x in f[3].split(',') if x]))
        return out

    def learn(self, sweep, place):
        """Layer -> file from the runtime sweep (notes/auto-movelist/summary.tsv), for layers whose setting DB names no file
        (kit stubs such as CP_HUMAN_KATANA_NINJA: setting DB has 0 action hashes, so gen_actionsets has no owner for its file).
        Rule, no boss list: a swept boss whose static layers leave exactly ONE layer without a file, and whose loaded files
        include owner-less ('?') files, gives that layer the owner-less file with the most action hashes. Votes over all
        swept bosses; a layer with two different winners is left unbound (reported by --check)."""
        full = collections.defaultdict(list)
        for k in self.rows:
            full[k[:8]].append(k)
        votes = collections.defaultdict(collections.Counter)
        for boss, files in sweep:
            if files in ('', '-'):
                continue
            cid, _ = self.char_id(boss, place.get(boss, ''))
            if cid is None:
                continue
            missing = [n for n in self.layers(cid) if n not in self.primary]
            free = [k for s in files.split('+') for k in full.get(s.upper(), []) if self.rows[k][0] == '?']
            if len(missing) == 1 and free:
                votes[missing[0]][max(free, key=lambda k: (self.rows[k][1], k))] += 1
        self.conflict = {n: sorted(c) for n, c in votes.items() if len(c) > 1}
        out = {n: next(iter(c)) for n, c in votes.items() if len(c) == 1}
        self.primary.update(out)
        return out

    def char_id(self, boss, placement_id):
        c = self.place.get(placement_id or '')
        if c in self.chara:
            return c, 'placement'
        ks = getattr(self, 'chrs', {}).get(boss, set())
        if len(ks) == 1 and self.bykey.get(next(iter(ks))) in self.chara:   # no placement: the one roster chr's row (#159744)
            return self.bykey[next(iter(ks))], 'chr'
        for c in self.name_rows(boss):   # first table row of that name (lowest char_id: the base form)
            if c in self.chara:
                return c, 'name'
        return None, 'no char id'

    def name_rows(self, boss):
        """char ids of the boss name: exact name first, else the name case-insensitive, else its catalog aliases (case-insensitive;
        'Hattori Takeo' = table 'Shinsengumi Member Hattori Takeo'). No boss list: the catalog's own alias column (#159744)."""
        if self.byname.get(boss):
            return list(self.byname[boss])
        out = []
        for n in [boss] + getattr(self, 'alias', {}).get(boss, []):
            out += [c for c in getattr(self, 'lname', {}).get(n.lower(), []) if c not in out]
        return out

    def layers(self, cid):
        b, o = self.chara[cid]
        keys = [struct.unpack_from('<I', b, o + s)[0] for s in SLOTS]
        names = [self.names.get(k, '%08x' % k) for k in keys if k]
        w = self.weapon.get(struct.unpack_from('<I', b, o + 0x124)[0])
        # Human template: CP_HUMAN_COMMON + the weapon type's CP_HUMAN layer when the slots name COMMON, and also (TASK #160790) for a
        # row with a weapon type whose slot keys own no action file when
        #   - every slot key has no loader DB in the game: soldier rows (slot CE_BANDIT_01 only) run the same AI tree as the soldier
        #     rows that list COMMON + that weapon (tree DC7D994B = KATANA, 26441A14 = YARI), or
        #   - a slot key's setting actions all lie in the CP_HUMAN_COMMON files and every other key has no loader or is not a key of
        #     the chara master list (Skeleton Warrior CE_SKELETON_M_00 + an unlisted key).
        # A no-loader key next to an unlisted key alone is not enough: Giant Toad (CE_GAMA_01 + unlisted key, weapon YARI) runs its
        # own file 98A39544 live (notes/boss-brain-live.tsv), not the human template.
        if w and names and not any(n in self.primary for n in names) and (
                all(n in self.noloader for n in names) or
                (any(n in self.commononly for n in names) and
                 all(n in self.commononly or n in self.noloader or n not in self.known for n in names))):
            names = ['CP_HUMAN_COMMON']
        if 'CP_HUMAN_COMMON' in names:
            names = ['CP_HUMAN_COMMON'] + ([self.names.get(w, '%08x' % w)] if w else [])
        out = []
        for n in names:
            if n not in out:
                out.append(n)
        return out

    def id_file(self, cid, n):
        """file the game loads by id for layer n of chara row cid: the weapon layer -> weapon table +0x08, a slot key (or a row
        with no key) -> row +0x21C; '' when the id table is not extracted or the id is 0 / not in it"""
        fid = getattr(self, 'fileid', {})
        if not fid:
            return ''
        b, o = self.chara[cid]
        w = self.weapon.get(struct.unpack_from('<I', b, o + 0x124)[0])
        i = self.wfile.get(w, 0) if w and self.names.get(w, '%08x' % w) == n else struct.unpack_from('<I', b, o + ROW_FILE)[0]
        return fid.get(i, '') if i else ''

    def row_file(self, cid):
        b, o = self.chara[cid]
        i = struct.unpack_from('<I', b, o + ROW_FILE)[0]
        return getattr(self, 'fileid', {}).get(i, '') if i else ''

    def bind(self, boss, placement_id):
        """-> (char_id or None, how, layer names, file keys (64 hex), reason when no file)"""
        cid, how = self.char_id(boss, placement_id)
        if cid is None:
            return None, how, [], [], 'no char id: the name matches no chara table row and the placement is not indexed'
        lay = self.layers(cid)
        files = []
        for n in lay or ['']:
            f = self.primary.get(n) or self.id_file(cid, n)
            if f and f not in files:
                files.append(f)
        own = self.row_file(cid)   # the row's own action file (+0x21C) is loaded too: humans = a per-NPC CP_HUMAN_COMMON part
        if own and own not in files:
            files.append(own)
        why = '' if files else 'chara row %d layers %s own no action file (gen_actionsets owner)' % (cid, '+'.join(lay) or '-')
        return cid, how, lay, files, why


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--check', action='store_true')
    ap.add_argument('--data', action='append', default=[], help='dir holding the private data/ and notes/ inputs (repeatable)')
    a = ap.parse_args()
    bd = Binder(extra_roots=a.data)
    sw = {}
    for r in csv.DictReader(open(dpath('notes', 'auto-movelist', 'summary.tsv'), encoding='utf-8'), delimiter='\t'):
        if r['files'] not in ('', '-'):
            sw.setdefault(r['boss'].split(' (')[0], set()).update(r['files'].split('+'))
    agree = diff = rseen = rtot = 0
    for r in csv.DictReader(open(dpath('notes', 'rematch-all-bosses.csv'), encoding='utf-8')):
        if r['type'] == 'not a boss':
            continue
        cid, how, lay, files, why = bd.bind(r['boss'], r['placement_id'])
        short = [f[:8] for f in files]
        tag = ''
        if a.check and r['boss'] in sw and files:
            # the row file (+0x21C) is checked apart: the sweep only records the file of the action running at sample time, and the
            # humans' per-NPC COMMON part (98F9DCE2 ..) never ran in a sweep sample; layer files are what the old check compared
            rf = (bd.row_file(cid) or '')[:8]
            lay_short = [f for f in short if f != rf or f in [bd.primary.get(n, '')[:8] for n in lay]]
            ok = set(lay_short) <= sw[r['boss']]
            agree += ok
            diff += not ok
            rseen += rf in sw[r['boss']]
            rtot += bool(rf)
            tag = 'sweep OK' if ok else 'sweep DIFF ' + '+'.join(sorted(sw[r['boss']]))
        print('%-28s %-9s %-6s %-48s %-18s %s%s' % (r['boss'], how, cid or '', '+'.join(lay), '+'.join(short), why, tag))
    if a.check:
        print('vs sweep: agree %d, differ %d (layer files); row +0x21C file seen live %d of %d' % (agree, diff, rseen, rtot))
        print('learned from sweep: %s; conflicts: %s' % (', '.join('%s=%s' % (n, k[:8]) for n, k in sorted(bd.learned.items())) or '-', bd.conflict or '-'))


if __name__ == '__main__':
    main()
