#!/usr/bin/env python3
r"""Every soul core's yokai name from the game files, offline (stdlib only, read-only). TASK #174264 / #137305.

    py -I tools/re/soulcore_names.py <Nioh3 game dir> [--out soulcore_names.tsv]

The same chain the Training mod walks live (mod/Nioh3Training/src/soul_core_name.h), on the param files in the game's LFM archives
(tools/n3lfm.py). Each file = u32 magic 0x20042200, u32 count, rows from +8 (the running game keeps them at the GameData slot named):
  1. item table      /2E/D4E1DB3B...   GameData+0x68,  stride 0x1A0: u16 +0x152 = item id, u32 +0x64 = 900000000 for a soul core,
                                                                      u16 +0x180 = soul-core key (a core has no name text of its own)
  2. soul-core table /23/DAC95BA0...   GameData+0x118, stride 0x54:  u32 +0x0C = key, u32 +0x18 = Yang item = its Summoning Seal item
  3. seal item row (item table):                                     u32 +0x54 = the seal's spawn character id
  4. character table /C4/E1CBAE08...   (slot found at run time), stride 0x398: u32 +0x64 = spawn id, u32 +0xA0 = name text id (group 1)
  5. text: archive_17, English picked by re/scripts_re/text_dump.py. The game shows "Summoning Seal: {}" filled with that name.
Writes core_item<TAB>spawn<TAB>name_id<TAB>name (hex ids). Nothing is per core; a game patch that keeps the layout keeps working.
"""
import os, struct, sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import skill_names  # noqa: E402  (also sets up n3lfm + text_dump imports)

n3lfm, text_dump = skill_names.n3lfm, skill_names.text_dump
ITEMS = '/2E/D4E1DB3B337317531B772F2D5F1017CA47C8D556D94855532421522EE24A79'
CORES = '/23/DAC95BA0146EC13EC2F5D25530800A24F092D403B890FE53419274CEACCBAF'
CHARS = '/C4/E1CBAE0841F7ECE87BD581BA0998F242FE69C4449DB57A473D072E0EB85FAC'
MAGIC = 0x20042200


def table(lfm, path, stride):
    b = lfm.get(path)
    if b is None:
        raise SystemExit('%s not in the game data' % path)
    magic, n = struct.unpack_from('<II', b, 0)
    if magic != MAGIC or len(b) < 8 + n * stride:
        raise SystemExit('%s: magic %08X count %d size %d, stride 0x%X does not fit: game data changed?' % (path, magic, n, len(b), stride))
    return [b[8 + i * stride:8 + (i + 1) * stride] for i in range(n)]


def char_table(lfm, path, strides=(0x39C, 0x398)):
    """Character param table: stride 0x398 in v2.02, grew to 0x39C in DLC2 (followed by string tail)."""
    b = lfm.get(path)
    if b is None:
        raise SystemExit('%s not in the game data' % path)
    magic, n = struct.unpack_from('<II', b, 0)
    if magic != MAGIC or not n:
        raise SystemExit('%s: magic %08X count %d size %d: game data changed?' % (path, magic, n, len(b)))
    best = (-1, None)
    for st in strides:
        if len(b) < 8 + n * st:
            continue
        rows = [b[8 + i * st:8 + (i + 1) * st] for i in range(n)]
        g1 = sum(1 for r in rows if (u32(r, 0xA0) >> 22) == 1)
        if g1 > best[0]:
            best = (g1, rows)
    if best[1] is None or best[0] <= 0:
        raise SystemExit('%s: none of strides %s matched group-1 names (count %d size %d)' % (path, [hex(s) for s in strides], n, len(b)))
    return best[1]


def u16(r, o):
    return struct.unpack_from('<H', r, o)[0]


def u32(r, o):
    return struct.unpack_from('<I', r, o)[0]


def main(a):
    if not a or a[0].startswith('-'):
        raise SystemExit(__doc__)
    out = a[a.index('--out') + 1] if '--out' in a else None
    lfm = n3lfm.Lfm(a[0])
    items = {u16(r, 0x152): r for r in table(lfm, ITEMS, 0x1A0)}
    cores = {u32(r, 0x0C): r for r in table(lfm, CORES, 0x54)}
    names = {}
    for r in char_table(lfm, CHARS):
        nid = u32(r, 0xA0)
        if nid and nid >> 22 == 1:
            names.setdefault(u32(r, 0x64), nid)  # first row with a group-1 name, as ScnNameInChr
    en = skill_names.english(lfm)
    lines, named = [], 0
    for iid, r in sorted(items.items()):
        if u32(r, 0x64) != 900000000:
            continue
        s = cores.get(u16(r, 0x180))
        seal = items.get(u32(s, 0x18)) if s and u32(s, 0x18) <= 0xFFFF else None
        if seal is None:
            continue  # not a mapped core (the mod logs these as Core <id>)
        spawn = u32(seal, 0x54)
        nid = names.get(spawn, 0)
        name = text_dump.esc(en.get(nid, '')) if nid else ''
        named += bool(name)
        lines.append('%X\t%X\t%d\t%s' % (iid, spawn, nid, name))
    head = 'core_item\tspawn\tname_id\tname'
    if out:
        with open(out, 'w', encoding='utf-8', newline='\n') as f:
            f.write(head + '\n' + '\n'.join(lines) + '\n')
    else:
        print(head)
        print('\n'.join(lines))
    print('%d soul cores, %d with an English name' % (len(lines), named), file=sys.stderr)
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
