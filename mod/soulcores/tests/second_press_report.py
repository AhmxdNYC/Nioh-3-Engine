"""The window of the second press for EVERY soul core of the game: one row per core.

    py -I tests/second_press_report.py [out.tsv]

Which character a core turns into and which action file that character loads come from the game's own tables (never a list of ours):
item (+0x152 id, +0x64 = 900000000, +0x180 key) -> soul core row (+0x0C key, +0x18 seal item) -> seal item +0x54 = character -> its row
in the character table (+0x64) -> +0x21C file id -> file-id table -> action file. The attack it begins with is what our play logs saw
(second_press_cores.tsv); a core no log has yet gets "not proven". Needs the extracted files (data/extract/lfm, never in git);
without them it skips."""
import collections
import os
import struct
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, '..', '..', '..'))
ITEMS = 'archive_03/2E/D4E1DB3B337317531B772F2D5F1017CA47C8D556D94855532421522EE24A79'
CORES = 'archive_03/23/DAC95BA0146EC13EC2F5D25530800A24F092D403B890FE53419274CEACCBAF'
CHARS = 'archive_03/C4/E1CBAE0841F7ECE87BD581BA0998F242FE69C4449DB57A473D072E0EB85FAC'
FILES = 'archive_08/AE/50B70535D0EDD19523951019C533295915AE7D4F65FE37E351E09D3858A8C5'


def u16(b, o):
    return struct.unpack_from('<H', b, o)[0]


def u32(b, o):
    return struct.unpack_from('<I', b, o)[0]


def data():
    for base in (os.environ.get('NIOH3_DATA_ROOT'), ROOT, os.path.join(os.path.dirname(ROOT), 'nioh3-engine'), os.path.expanduser('~/nioh3-engine')):
        p = base and os.path.join(base, 'data', 'extract', 'lfm')
        if p and all(os.path.isfile(os.path.join(p, f)) for f in (ITEMS, CORES, CHARS, FILES)):
            return p
    return None


def rows(root, rel, stride=0):
    b = open(os.path.join(root, rel), 'rb').read()
    n = u32(b, 4)
    stride = stride or (0x39C if len(b) >= 8 + n * 0x39C else 0x398)
    return [b[8 + i * stride:8 + (i + 1) * stride] for i in range(n)]


def chain(root):
    """[(core item, character or None, [action file, ...])]"""
    b = open(os.path.join(root, FILES), 'rb').read()
    path = {}
    for i in range(u32(b, 4)):
        e = 8 + i * 8
        o = e + struct.unpack_from('<i', b, e + 4)[0]
        path[u32(b, e)] = b[o:b.index(b'\0', o)].decode().replace('archive/', '').upper()
    items = {u16(r, 0x152): r for r in rows(root, ITEMS, 0x1A0)}
    cores = {u32(r, 0x0C): r for r in rows(root, CORES, 0x54)}
    chars = collections.defaultdict(set)
    for r in rows(root, CHARS):
        chars[u32(r, 0x64)].add(u32(r, 0x21C))
    out = []
    for iid, r in sorted(items.items()):
        if u32(r, 0x64) != 900000000:
            continue
        s = cores.get(u16(r, 0x180))
        seal = items.get(u32(s, 0x18)) if s and u32(s, 0x18) <= 0xFFFF else None
        spawn = u32(seal, 0x54) if seal else None
        out.append((iid, spawn, [path.get(f, '') for f in chars.get(spawn, ())]))
    return out


def main():
    root = data()
    if not root:
        print('second_press_report: no extracted game data here - skipped')
        return 0
    seen = {}
    for ln in open(os.path.join(HERE, 'second_press_cores.tsv'), encoding='utf-8'):
        if not ln.startswith('#'):
            f = ln.rstrip('\n').split('\t')
            seen[int(f[0], 16)] = (f[1], f[2])
    todo, link = [], chain(root)
    for sp in sorted({s for _, s, _ in link if s}):
        files = next(f for _, s, f in link if s == sp)
        if sp in seen and len(files) == 1 and os.path.isfile(os.path.join(root, 'archive_01', files[0])):
            todo.append('%X %s %s' % (sp, seen[sp][1], os.path.join(root, 'archive_01', files[0])))
    exe = os.path.join(HERE, '..', 'build', 'second_press_report.exe')
    subprocess.check_call([sys.executable, '-m', 'ziglang', 'c++', '-target', 'x86_64-windows-gnu', '-std=c++17', '-O1', '-fms-extensions',
                           os.path.join(HERE, 'second_press_report.cpp'), '-o', exe])
    fd, lst = tempfile.mkstemp('.txt')
    with os.fdopen(fd, 'w') as f:
        f.write('\n'.join(todo) + '\n')
    try:
        r = subprocess.run([exe, lst], capture_output=True, text=True)
    finally:
        os.remove(lst)
    if r.returncode:
        print(r.stdout[-400:], r.stderr)
        return 1
    speed = {int(x.split('\t')[0], 16): x.split('\t')[1:] for x in r.stderr.splitlines()}
    got = {int(x.split('\t')[0], 16): x.split('\t')[1:] for x in r.stdout.splitlines()}
    head = 'core\tcharacter\tname\taction file\tactions\tstring (action:hits)\thits\tlast hit action\tlast hit frame\tlast hit ms\topens ms\tcloses ms\twindow ms\twind-up speed %\tcase\tsame last hit as the turn back\tremark\tspeed after last hit from ms\tsame, learned before ms\tno speed after last hit because'
    out, n = [head], collections.Counter()
    for iid, sp, files in link:
        f = files[0] if len(files) == 1 else ''
        have = bool(f) and os.path.isfile(os.path.join(root, 'archive_01', f))
        if sp in got:
            c = got[sp]
        else:
            why = 'no Summoning Seal in the game tables, cannot be thrown' if sp is None else 'its action file is on disk, but no log shows which attack it begins with' if have else 'no action file on disk'
            c = ['', '', '', '', '', '', '', '', '', '', 'not proven', '', why]
        n[c[10]] += 1
        out.append('\t'.join(['%X' % iid, '%X' % sp if sp else '', seen.get(sp, ('?',))[0], f[:12]] + c + speed.get(sp, ['', '', ''])))
    text = '\n'.join(out) + '\n'
    if len(sys.argv) > 1:
        open(sys.argv[1], 'w', encoding='utf-8', newline='\n').write(text)
    else:
        print(text)
    print('%d soul cores, %d characters: %s' % (len(link), len({s for _, s, _ in link if s}), ', '.join('%d %s' % (v, k) for k, v in n.most_common())))
    late = {x[1]: x for x in (y.split('\t') for y in out[1:]) if x[-3] and x[-2] and abs(int(x[-3]) - int(x[-2])) > 200}
    print('speed after last hit moves by more than 200 ms: %s' % (', '.join('%s %s %s -> %s' % (k, v[2], v[-2], v[-3]) for k, v in late.items()) or 'none'))
    print('no speed after last hit from their own data: %s' % ', '.join('%s %s (%s)' % k for k in sorted({(x[1], x[2], x[-1]) for x in (y.split('\t') for y in out[1:]) if x[-1]})))
    bad = [x for x in out[1:] if '\tDIFFERS\t' in x]
    print('last hit differs from the turn back rule: %d' % len(bad))
    return 1 if bad else 0


if __name__ == '__main__':
    sys.exit(main())
