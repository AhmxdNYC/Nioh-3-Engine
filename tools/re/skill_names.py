#!/usr/bin/env python3
r"""Player move (skill) names from the game files, offline (stdlib only, read-only). TASK #174264 / #173206.

    py -I tools/re/skill_names.py <Nioh3 game dir> [--out skill_names.tsv] [--skill 67D2 ...]

Reads two things straight from the game's LFM archives (tools/n3lfm.py), nothing from a running game:
  1. the skill table /BD/055B6636B5A9B1B9DF76E2AE024BE0B0FF0108831B09DB37AC85008CBBB7D3 (archive_03): header u32 magic 0x20042200,
     u32 count, rows from +8, stride 0x94; row u32 +0x00 = skill id, u32 +0x0C = name text id, u32 +0x10 = description text id.
     The running game holds this same table at GameData+0x560 (the mod's live reader: mod/Nioh3Training/src/player_move_name.h).
  2. the text tables (every archive_17 file), English picked by re/scripts_re/text_dump.py's language detection.
Writes skill_id<TAB>row<TAB>name_id<TAB>name<TAB>desc_id (hex skill id, decimal text ids). --skill prints only those ids.
Basic light/heavy attacks, dodges and idle have NO skill row: the game data has no name for them (see docs/player-move-names.md).
"""
import os, struct, sys, tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.dirname(HERE))  # tools/ (n3lfm)
sys.path.insert(0, os.path.join(os.path.dirname(os.path.dirname(HERE)), 're', 'scripts_re'))  # text_dump
import n3lfm  # noqa: E402
import text_dump  # noqa: E402

SKILL_PATH = '/BD/055B6636B5A9B1B9DF76E2AE024BE0B0FF0108831B09DB37AC85008CBBB7D3'
MAGIC, STRIDE = 0x20042200, 0x94


def skill_rows(b):
    magic, n = struct.unpack_from('<II', b, 0)
    if magic != MAGIC or len(b) != 8 + n * STRIDE:
        raise SystemExit('skill table: magic %08X count %d size %d (want 8 + count x 0x94): game data changed?' % (magic, n, len(b)))
    for i in range(n):
        sid, = struct.unpack_from('<I', b, 8 + i * STRIDE)
        nid, did = struct.unpack_from('<II', b, 8 + i * STRIDE + 0x0C)
        yield i, sid, nid, did


def english(lfm):
    # text_dump works on a folder of archive_17 files: write them to a temp dir once
    with tempfile.TemporaryDirectory(prefix='n3text-') as d:
        k = 0
        for path, e in lfm.index.items():
            if len(e) > 1 and os.path.basename(e[0]) == 'archive_17.bin':
                with open(os.path.join(d, path.strip('/').replace('/', '_')), 'wb') as f:
                    f.write(lfm.get(path))
                k += 1
        if not k:
            raise SystemExit('no archive_17 text files found')
        g = text_dump.load_groups(d)
    en = {}
    for grp in g.values():
        en.update(grp['en'])
    return en


def main(a):
    if not a or a[0].startswith('-'):
        raise SystemExit(__doc__)
    out = a[a.index('--out') + 1] if '--out' in a else None
    want = {int(x, 16) for i, x in enumerate(a) if i and a[i - 1] == '--skill'}
    lfm = n3lfm.Lfm(a[0])
    b = lfm.get(SKILL_PATH)
    if b is None:
        raise SystemExit('skill table %s not in %s' % (SKILL_PATH, a[0]))
    en = english(lfm)
    lines, named, total = [], 0, 0
    for i, sid, nid, did in skill_rows(b):
        total += 1
        name = en.get(nid, '') if nid else ''
        named += bool(name)
        if not want or sid in want:
            lines.append('%X\t%d\t%d\t%s\t%d' % (sid, i, nid, text_dump.esc(name), did))
    head = 'skill_id\trow\tname_id\tname\tdesc_id'
    if out:
        with open(out, 'w', encoding='utf-8', newline='\n') as f:
            f.write(head + '\n' + '\n'.join(lines) + '\n')
    else:
        print(head)
        print('\n'.join(lines))
    print('%d of %d skill rows have an English name' % (named, total), file=sys.stderr)
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
