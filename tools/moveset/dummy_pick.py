#!/usr/bin/env python3
r"""dummy_pick.py - pick a free DUMMY katana row for the Custom weapon (Nioh3Training custom_weapon.h, CW_ITEM_DEFAULT).

Read-only, stdlib only. Reads the item table (archive_03 /2E/D4E1DB3B..., 0x1A0-byte rows, id = u16 +0x152) straight from the
game folder through tools/n3lfm.py (so the installed build is what is checked), then:
  1. candidates: +0x58 == 0x1909 (katana), +0x182 == 1 (weapon), +0xBC != 0 (has a model), name id +0x68 = a DUMMY text id;
  2. drops every candidate another item row links to (+0x160) and every key of the per-item tables moveset-3 s.7 lists;
  3. the per-column check (moveset-3 s.5 TODO): every LFM table (magic 0x20042200, fixed stride) in every archive is cut into u16
     columns; a column is "item-id-like" when >= 50 % of its non-zero values are item ids (>= 3 non-zero values). A candidate that
     appears in any item-id-like column (other than the item table's own key column) is referenced and dropped;
  4. --text ID[,ID..]: checks that those text ids are in no archive_17 text file (the Custom weapon's own name / description ids).

    py -I tools/moveset/dummy_pick.py "<game dir>" [--text 17FFFF0,17FFFF1] [--verbose]
"""
import os
import struct
import sys
import zlib

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
import n3lfm  # noqa: E402

MAGIC = 0x20042200
ITEM_TABLE = "/2E/D4E1DB3B"
DUMMY_NAMES = (17844063, 18269809)
KATANA = 0x1909
# moveset-3 s.7: per-item tables keyed by the u16 item id (path prefix, key column)
KNOWN = [("/2A/EB00F3AC", 0x0), ("/41/9EC0F320", 0x8), ("/D0/D8B53841", 0xC), ("/53/8F8971BA", 0x54)] + \
        [("/2C/9C0C4E0D", c) for c in range(0x14, 0x2E, 2)]
MAX_SIZE = 20_000_000


def head(L, path, n=16):
    """first n bytes of an entry without inflating all of it"""
    e = L.index[path]
    if len(e) == 1:
        with open(e[0], "rb") as f:
            return f.read(n)
    ap, eo, us, cs, cp = e
    a = L._blob(ap)
    if not cp:
        return bytes(a[eo:eo + n])
    try:
        return zlib.decompressobj().decompress(bytes(a[eo + 4:eo + 4 + min(cs, 256)]), n)
    except zlib.error:
        return b""


def tables(L):
    for path in sorted(L.index):
        if L.size(path) is None or L.size(path) > MAX_SIZE:
            continue
        h = head(L, path)
        if len(h) < 8 or struct.unpack_from("<I", h, 0)[0] != MAGIC:
            continue
        d = L.get(path)
        cnt = struct.unpack_from("<I", d, 4)[0]
        if not cnt or (len(d) - 8) % cnt:
            continue
        yield path, d, cnt, (len(d) - 8) // cnt


def main(argv):
    if len(argv) < 2:
        print(__doc__)
        return 2
    verbose = "--verbose" in argv
    text_ids = []
    if "--text" in argv:
        text_ids = [int(x, 16) for x in argv[argv.index("--text") + 1].split(",")]
    L = n3lfm.Lfm(argv[1])
    item_path = next((p for p in L.index if p.startswith(ITEM_TABLE)), None)
    if not item_path:
        print("item table %s... not found" % ITEM_TABLE)
        return 1
    d = L.get(item_path)
    n = struct.unpack_from("<I", d, 4)[0]
    assert struct.unpack_from("<I", d, 0)[0] == MAGIC and len(d) == 8 + n * 0x1A0, "item table layout changed"
    row = lambda i: d[8 + i * 0x1A0:8 + (i + 1) * 0x1A0]
    u16 = lambda r, o: struct.unpack_from("<H", r, o)[0]
    u32 = lambda r, o: struct.unpack_from("<I", r, o)[0]
    ids = {u16(row(i), 0x152): i for i in range(n)}
    print("item table %s: %d rows, %d ids (%s)" % (item_path[:16], n, len(ids), L.source(item_path) if hasattr(L, "source") else "?"))
    cand = []
    for i in range(n):
        r = row(i)
        if u32(r, 0x58) == KATANA and r[0x182] == 1 and u32(r, 0xBC) and u32(r, 0x68) in DUMMY_NAMES:
            cand.append(i)
    print("step 1: %d DUMMY katana rows (+0x58 1909, +0x182 1, +0xBC set, DUMMY name): %s" % (len(cand), [hex(u16(row(i), 0x152)) for i in cand]))
    why = {u16(row(i), 0x152): [] for i in cand}
    for i in range(n):
        k = u16(row(i), 0x160)
        if k in why:
            why[k].append("item row %d (%X) +0x160" % (i, u16(row(i), 0x152)))
    for pre, col in KNOWN:
        p = next((x for x in L.index if x.startswith(pre)), None)
        if not p:
            print("  known table %s not found (skipped)" % pre)
            continue
        t = L.get(p); c = struct.unpack_from("<I", t, 4)[0]; st = (len(t) - 8) // c
        for j in range(c):
            k = u16(t, 8 + j * st + col)
            if k in why:
                why[k].append("%s row %d +0x%X (moveset-3 s.7)" % (pre, j, col))
    ntab = ncol = 0
    for path, t, c, st in tables(L):
        ntab += 1
        for col in range(0, st - 1, 2):
            if path == item_path and col in (0x150, 0x152):
                continue
            vals = [u16(t, 8 + j * st + col) for j in range(c)]
            nz = [v for v in vals if v]
            if len(nz) < 3 or sum(v in ids for v in nz) * 2 < len(nz):
                continue
            ncol += 1
            for j, v in enumerate(vals):
                if v in why:
                    why[v].append("%s row %d +0x%X (id-like column)" % (path[:16], j, col))
    print("step 2+3: %d tables, %d item-id-like u16 columns checked" % (ntab, ncol))
    free = []
    for i in cand:
        k = u16(row(i), 0x152); r = row(i)
        tag = "FREE" if not why[k] else "used"
        if not why[k]:
            free.append(i)
        print("  row %4d id %04X %s: +0xBC %08X +0xC0 %08X icon %08X +0xB0 %08X +0x84 %08X +0x184 %02X%s" % (
            i, k, tag, u32(r, 0xBC), u32(r, 0xC0), u32(r, 0x128), u32(r, 0xB0), u32(r, 0x84), r[0x184],
            "" if not why[k] else " <- " + "; ".join(why[k][:3 if not verbose else 99]) + (" (+%d)" % (len(why[k]) - 3) if len(why[k]) > 3 and not verbose else "")))
    print("free DUMMY katana rows: %s" % ", ".join("row %d = id %04X" % (i, u16(row(i), 0x152)) for i in free))
    if text_ids:
        hit = {t: [] for t in text_ids}
        nf = 0
        for p in L.index:
            e = L.index[p]
            if len(e) == 1 or not os.path.basename(e[0]).startswith("archive_17"):
                continue
            b = L.get(p); nf += 1
            for t in text_ids:
                if struct.pack("<I", t) in b:
                    hit[t].append(p[:16])
        for t in text_ids:
            print("text id %X (group %d): %s in %d archive_17 files" % (t, t >> 22, "FREE - not" if not hit[t] else "USED - " + ", ".join(hit[t][:4]), nf))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
