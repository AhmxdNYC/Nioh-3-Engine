#!/usr/bin/env python3
"""gen_dlc_chars.py - which DLC a character belongs to, from the game's own archives -> mod/common/dlc_chars_gen.h.

    py -I tools/gen_dlc_chars.py <Nioh3 game folder> [--check]      (read only on the game folder)

Proof, in this order; whoever none of it covers is not in the table and is never locked by it:
  placed   every mission that places him is a DLC mission (record +0x160: 8 = Keian / DLC 1, 9 = Shimabara / DLC 2). The floors of the
           Battlefield of Carnage carry no DLC in their record; the mode is DLC 2's, so they count as DLC 2.
  map      not placed by a mission, but named in the per-map figure table of a DLC map only (216-byte rows, character at +0x44).
  name     neither, but the game places his name text (+0xA0) in DLC missions only: a sibling row of the same enemy.
A character of both DLCs has both bits: one of them is enough. Somebody a base game map or the base game's part of the Picture Scroll
line-ups names is never listed.
"""
import collections, os, struct, sys
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path[:0] = [os.path.join(ROOT, "tools"), os.path.join(ROOT, "tools", "re")]
import n3lfm, skill_names

OUT = os.path.join(ROOT, "mod", "common", "dlc_chars_gen.h")
MAGIC = b"\x00\x22\x04\x20"
IDTAB = "/AE/50B70535D0EDD19523951019C533295915AE7D4F65FE37E351E09D3858A8C5"
CHARS = "/C4/E1CBAE0841F7ECE87BD581BA0998F242FE69C4449DB57A473D072E0EB85FAC"
MISSIONS = "/52/BD29D45533CFACBFA2D6EC80A3B9F40E07CBF9183727358B0B3C3ABE3E4FC2"
MAPLIST = "/EE/FE13CA"  # u32 key per map of the figure tables; 6 = Keian, 7 = Shimabara
SCROLLS = "/6C/00D63A"  # line-ups of the Picture Scroll waves: 12 bytes a row, three characters. The DLCs added theirs behind the base game's
SCROLLS_BASE, SCROLLS_NEXT = 327, 412493  # so many rows are the base game's; the next one starts with DLC 1's Yagyu Jubei
CARNAGE = "Battlefield of Carnage"
u32 = lambda b, o: struct.unpack_from("<I", b, o)[0]


def text(s):
    while "~" in s and "^" in s:
        a = s.index("^"); b = s.find("~", s.find("~", a) + 1)
        if b < 0: break
        s = s[:a] + s[b + 1:]
    return s.encode("ascii", "ignore").decode().strip()


def table(L, path, row):
    b = L.get(path) if path else None
    if not b or len(b) < 8 or b[:4] != MAGIC: return []
    n = u32(b, 4)
    return [b[8 + i * row:8 + (i + 1) * row] for i in range(n)] if 8 + n * row <= len(b) else []


def find(game):
    L = n3lfm.Lfm(game); en = skill_names.english(L)
    it = L.get(IDTAB); path = {}
    for i in range(u32(it, 4)):
        off = 8 + i * 8; k, o = struct.unpack_from("<Ii", it, off)
        path[k] = "/" + it[off + o:it.index(b"\0", off + o)].decode("latin1").upper()
    ch = L.get(CHARS); n = u32(ch, 4); cs = (len(ch) - 8) // n
    cs = 0x39C if cs >= 0x39C else 0x398
    name = {}
    for i in range(n):
        r = ch[8 + i * cs:8 + (i + 1) * cs]; name.setdefault(u32(r, 0x64), u32(r, 0xA0))
    placed = collections.defaultdict(set); worlds = collections.defaultdict(set)
    for m in table(L, MISSIONS, 0x198):
        era, carnage = m[0x160], text(en.get(u32(m, 0x70), "")) == CARNAGE
        worlds[m[0x15C]].add(9 if carnage else era)
        for e in table(L, path.get(u32(m, 0x54)), 0x138): placed[u32(e, 4)].add(9 if carnage else era)
    maps = [p for p in L.index if p.startswith(MAPLIST)]; assert len(maps) == 1
    figure = collections.defaultdict(set)
    for i, r in enumerate(table(L, maps[0], 4)):
        for f in table(L, path.get(u32(r, 0)), 216):
            if u32(f, 0x44) in name: figure[u32(f, 0x44)].add({6: 8, 7: 9}.get(i, 0))
    ups = [p for p in L.index if p.startswith(SCROLLS)]; assert len(ups) == 1
    ups = [struct.unpack("<3I", r) for r in table(L, ups[0], 12)]; assert ups[SCROLLS_BASE][0] == SCROLLS_NEXT, ups[SCROLLS_BASE]
    base = {c for r in ups[:SCROLLS_BASE] for c in r} | {c for c, e in figure.items() if 0 in e}
    dlc = {8: 1, 9: 2}; mask = lambda eras: sum(dlc[e] for e in eras) if eras and eras <= {8, 9} else 0
    out = {}
    for c in name:
        if c in base: continue
        eras = placed.get(c, set()) | figure.get(c, set())
        if mask(eras): out[c] = (mask(eras), "placed" if c in placed else "map")
    by = collections.defaultdict(list)
    for c, t in name.items():
        if t and text(en.get(t, "")) and text(en.get(t, "")) != "Enemy A": by[t].append(c)  # "Enemy A": the test rows of every version
    for t, cs_ in by.items():
        if any(c not in out and (c in placed or c in base) for c in cs_): continue
        known = [out[c][0] for c in cs_ if c in out]
        if not known: continue
        m = 0
        for k in known: m |= k
        for c in cs_:
            if c not in out: out[c] = (m, "name")
    assert worlds[0x35] == {8, 9} and worlds[0xEA] == {9}, (worlds[0x35], worlds[0xEA])  # Edo: Keian and one Carnage floor
    return out, {c: text(en.get(t, "")) for c, t in name.items()}


def header(out, name):
    how = collections.Counter(h for _, h in out.values())
    s = ["// GENERATED by tools/gen_dlc_chars.py from the game's archives - do not edit. The characters that only the DLCs use.",
         "// mask: 1 = DLC 1 (Keian), 2 = DLC 2 (Shimabara, the Battlefield of Carnage), 3 = both use him, one of them is enough.",
         "// Proof: %d placed by DLC missions only, %d named by a DLC map only, %d (marked ~) carry a name the game places in DLC missions only." % (how["placed"], how["map"], how["name"]),
         "#ifndef N3_DLC_CHARS_GEN_H", "#define N3_DLC_CHARS_GEN_H", "#include <stdint.h>",
         "typedef struct { uint32_t chr, mask; } N3DlcChr;", "static const N3DlcChr kN3DlcChr[] = {  // sorted"]
    for c in sorted(out): s.append("    {%d, %d},  // %s%s" % (c, out[c][0], "~" if out[c][1] == "name" else "", name[c] or "(no name)"))
    return "\n".join(s + ["};", "#endif", ""])


def main(argv):
    if len(argv) < 2: print(__doc__); return 2
    s = header(*find(argv[1]))
    if "--check" in argv:
        same = open(OUT, encoding="utf-8").read() == s; print("up to date" if same else "DIFFERENT"); return 0 if same else 1
    open(OUT, "w", encoding="utf-8", newline="\n").write(s); print("wrote", OUT, s.count("},  //"), "characters")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
