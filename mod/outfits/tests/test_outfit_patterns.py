r"""test_outfit_patterns.py - Outfits tab (outfits_site_calc.h): both signatures the tab needs are unique in the executable
code of 3.01.01, 3.00.02, 3.00.01 and 2.02, and the state site decodes to the transmog global / offset / refresh found by hand. The hits on 2.02
were compared with 3.00.02 function by function: same functions, other struct offsets (SPEC).

    py -I tests/test_outfit_patterns.py [NEW_DUMP] [OLD_DUMP] [2.02_DUMP]

Signatures are read from outfits_site_calc.h, so this always tests what the DLL scans for. Raw offset == RVA in the dumps.
Skips (exit 0) without the dumps. Exit 1 on any failure.
"""
import json
import os
import pathlib
import re
import struct
import sys

MOD = pathlib.Path(__file__).resolve().parent.parent
NEW = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else r"D:\nioh3-re\exe-dlc2-30002\Nioh3.dump.exe")
OLD = pathlib.Path(sys.argv[2] if len(sys.argv) > 2 else r"D:\nioh3-re\exe-dlc2-day1\Nioh3.dump.exe")
V202 = pathlib.Path(sys.argv[3] if len(sys.argv) > 3 else r"D:\nioh3-re\exe-baseline-pre-dlc2-e22c4a63\Nioh3.dump.exe")
V30101 = pathlib.Path(os.environ.get("NIOH3_DUMP_30101") or r"D:\nioh3-re\exe-dlc3-30101\Nioh3.dump.exe")
DUMPS = (("3.01.01", V30101), ("3.00.02", NEW), ("3.00.01", OLD), ("2.02", V202))

# build -> (state site, global, offset, set word call, refresh, slot index)
EXPECT = {
    "3.01.01": (0x25CF804, 0x4EB9DB0, 0x23F9F0, 0x114B8E4, 0x25DE40C, 0x30355C),
    "3.00.02": (0x25CB668, 0x4EB4DA0, 0x23F9F0, 0x1149B44, 0x25DA270, 0x3034FC),
    "3.00.01": (0x25CA0D0, 0x4EB3DA0, 0x23F9F0, 0x1149464, 0x25D8CD8, 0x3034FC),
    "2.02": (0x234A290, 0x4751530, 0x23F9F0, 0x107C5C8, 0x2358F10, 0xF4100),
}
# build -> look-busy state / pending, GetPlayer, item table directory, sex, look fill call, player table entry 0
SPEC = {
    "3.01.01": (0xAB94, 0xA968, 0x1A2234, 0x48F1630, 0xACA8, 0x3469E0, 0x1360),
    "3.00.02": (0xAB94, 0xA968, 0x1A2234, 0x48EC640, 0xACA8, 0x346940, 0x1360),
    "3.00.01": (0xAB94, 0xA968, 0x1A2234, 0x48EB620, 0xACA8, 0x346940, 0x1360),
    "2.02": (0xAB84, 0xA958, 0x20A914, 0x45B9E30, 0xAC98, 0x551E50, 0x1338),
}
# build -> the character viewer's own call of the look fill (outfitany_calc.h kViewerSig)
VIEWER = {"3.01.01": 0x21C1166, "3.00.02": 0x21BD58A, "3.00.01": 0x21BC05E, "2.02": 0x1F5D628}
# The online flags (of_game.h): the row's pattern in rvas.json, and another place of the game that reads the field we use off the same pointer
MODE_ONLINE = "48 8B 05 ?? ?? ?? ?? 48 85 C0 74 04 8B 40 34 C3"  # play mode +34h
GET_PLAYER = {0x1360: "48 8D 0C 40 48 8B 84 CA 60 13 00 00", 0x1338: "48 05 CD 00 00 00 48 8D 04 40 48 8B 04 C2"}  # [table + i * 18h + entry 0]


def rx(pattern):
    return re.compile(b"".join(b"." if t == "??" else re.escape(bytes([int(t, 16)])) for t in pattern.split()), re.S)


def session(d, ranges, get_player, slot0):
    """The three pointers of the online / player check; '' = all right on this build."""
    rows = {int(e["rva"], 16): e for e in json.loads((MOD / "rvas.json").read_text(encoding="utf-8"))["rvas"]}
    at = {}
    for name, rva, pattern in [("net", 0x45C84F8, None), ("mode", 0x4709B50, None), ("players", 0x4745348, None), ("mode +34h", 0, MODE_ONLINE)]:
        h = hits(d, rx(pattern or rows[rva]["pattern"]), ranges)
        if len(h) != 1:
            return "%s matches %d times" % (name, len(h))
        at[name] = h[0] + 7 + struct.unpack_from("<i", d, h[0] + 3)[0]
    if rows[0x45C84F8]["pattern"].split()[14:16] != ["DC", "01"]:
        return "the net pattern does not hold the connected byte's offset"
    if at["mode"] != at["mode +34h"]:
        return "two play modes: %X %X" % (at["mode"], at["mode +34h"])
    head = d[get_player:get_player + 0x40]
    g = head.find(bytes.fromhex("48 8B 15"))
    if g < 0 or get_player + g + 7 + struct.unpack_from("<i", head, g + 3)[0] != at["players"] or not rx(GET_PLAYER[slot0]).search(head):
        return "GetPlayer reads another table"
    return ""


def sig(name, header="outfits_site_calc.h"):
    src = (MOD / header).read_text(encoding="utf-8")
    m = re.search(r"%s\s*=\s*\"([0-9A-F? ]+)\"" % name, src) or re.search(r"%s\s*=\s*\n\s*\"([0-9A-F? ]+)\"" % name, src)
    if not m:
        raise SystemExit("FAIL: %s not found in outfits_site_calc.h" % name)
    toks = m.group(1).split()
    for i, t in enumerate(toks):  # wildcards only on displacements: never the first byte, never a lone opcode byte
        if t != "??" and not re.fullmatch(r"[0-9A-F]{2}", t):
            raise SystemExit("FAIL: bad token %r in %s" % (t, name))
    return re.compile(b"".join(b"." if t == "??" else re.escape(bytes([int(t, 16)])) for t in toks), re.S)


TICK_CALLEE = re.compile(re.escape(bytes.fromhex("48 83 EC 28 48 8B D1 48 8B 0D")) + b"...." + re.escape(bytes.fromhex("48 85 C9 74 05 E8 08 00 00 00 48 83 C4 28 C3 CC CC CC 48 89 5C 24 10 48 89 74 24 18 55 57")), re.S)


def exec_ranges(d):
    pe = struct.unpack_from("<I", d, 0x3C)[0]
    nsec = struct.unpack_from("<H", d, pe + 6)[0]
    opt = struct.unpack_from("<H", d, pe + 20)[0]
    sec = pe + 24 + opt
    out = []
    for i in range(nsec):
        vs, va = struct.unpack_from("<II", d, sec + i * 40 + 8)
        ch = struct.unpack_from("<I", d, sec + i * 40 + 36)[0]
        if ch & 0x20000000:
            out.append((va, min(va + vs, len(d))))
    return out


def hits(d, rx, ranges):
    found = []
    for a, b in ranges:
        found += [m.start() for m in rx.finditer(d, a, b)]
    return found


def main():
    if not NEW.exists() or not OLD.exists():
        print("SKIP: dumps not found (%s, %s)" % (NEW, OLD))
        return 0
    state, slot, busy, tabs = sig("kStateSig"), sig("kSlotSig"), sig("kBusySig"), sig("kTablesSig")
    tsite = sig("kTickPattern", "../n3engine/src/svc_calc.h")  # Core's per-frame tick (tick_add): the game thread the change runs on
    mask = sig("kMaskSig", "outfitbody_site_calc.h")
    anysig = [sig(n, "outfitany_calc.h") for n in ("kFillSig", "kCopySig", "kWordsSig", "kSexSig")]
    viewer = sig("kViewerSig", "outfitany_calc.h")
    bad = 0
    for build, path in DUMPS:
        if not path.exists():
            print("%s: dump not found - SKIP" % build)
            continue
        busy_state, busy_pending, get_player, tdir, sex_off, fill_call, slot0 = SPEC[build]
        d = path.read_bytes()
        ranges = exec_ranges(d)
        hs, hk = hits(d, state, ranges), hits(d, slot, ranges)
        exp = EXPECT[build]
        if len(hs) != 1 or len(hk) != 1:
            print("FAIL %s: state %s, slot %s (need exactly 1 each)" % (build, [hex(x) for x in hs], [hex(x) for x in hk]))
            bad += 1
            continue
        p = hs[0]
        g = p + 7 + struct.unpack_from("<i", d, p + 3)[0]
        off = struct.unpack_from("<I", d, p + 25)[0]
        sw = p + 34 + struct.unpack_from("<i", d, p + 30)[0]
        rf = p + 39 + struct.unpack_from("<i", d, p + 35)[0]
        got = (p, g, off, sw, rf, hk[0])
        if got != exp:
            print("FAIL %s: got %s expected %s" % (build, [hex(x) for x in got], [hex(x) for x in exp]))
            bad += 1
            continue
        print("ok %s: state %X -> [%X]+%X set %X refresh %X, slot index %X" % (build, *got))
        # look-busy fields (inside the rebuild) and the refresh head (GetPlayer + look component offset)
        hb = hits(d, busy, ranges)
        if len(hb) != 1:
            print("FAIL %s: look-busy check %s (need 1)" % (build, [hex(x) for x in hb]))
            bad += 1
        else:
            so, po = struct.unpack_from("<II", d, hb[0] + 21)[0], struct.unpack_from("<I", d, hb[0] + 30)[0]
            if (so, po) != (busy_state, busy_pending):
                print("FAIL %s: look-busy offsets %X %X" % (build, so, po))
                bad += 1
        head = d[rf:rf + 28]
        if head[:12] != bytes.fromhex("40 53 48 81 EC B0 00 00 00 33 C9 E8") or head[21:24] != bytes.fromhex("48 8B 98"):
            print("FAIL %s: refresh head %s" % (build, head.hex(" ")))
            bad += 1
        elif rf + 16 + struct.unpack_from("<i", head, 12)[0] != get_player or struct.unpack_from("<I", head, 24)[0] != 0x3A0:
            print("FAIL %s: refresh head decodes wrong" % build)
            bad += 1
        # item tables reader: unique, [rcx+68h], and every equip lookup (303B4C) reads +58h
        htb = hits(d, tabs, ranges)
        if len(htb) != 1 or d[htb[0] + 17] != 0x68 or htb[0] + 7 + struct.unpack_from("<i", d, htb[0] + 3)[0] != tdir:
            print("FAIL %s: item tables site %s" % (build, [hex(x) for x in htb]))
            bad += 1
        # Outfits > Body (outfitbody_calc.h): the body-mask reader is unique, reads [tables dir + 60h] through the row
        # lookup whose code proves rows of 20 bytes after an 8-byte header, and takes the hideMask word (+8)
        hm = hits(d, mask, ranges)
        if len(hm) != 1:
            print("FAIL %s: body mask site %s (need 1)" % (build, [hex(x) for x in hm]))
            bad += 1
        else:
            m = hm[0]
            mdir = m + 13 + struct.unpack_from("<i", d, m + 9)[0]
            look = m + 22 + struct.unpack_from("<i", d, m + 18)[0]
            f = d[look:look + 40]
            ok = (mdir == tdir and d[m + 16] == 0x60 and d[m + 33] == 8 and struct.unpack_from("<I", d, m + 2)[0] == 0x1F8 and
                  f[:12] == bytes.fromhex("40 53 48 83 EC 20 48 8B D9 48 8B 49") and f[12] == 0x20 and f[13] == 0xE8 and
                  f[18:25] == bytes.fromhex("48 8B 13 3B 42 04 73") and f[26:40] == bytes.fromhex("8B C0 48 8D 04 80 48 8D 40 02 48 8D 04 82"))
            if not ok:
                print("FAIL %s: body mask site %X decodes to dir %X lookup %X" % (build, m, mdir, look))
                bad += 1
            else:
                print("ok %s: body mask site %X -> [[%X]+60h] rows via %X, hideMask +8" % (build, m, mdir, look))
        # show on any armor (outfitany_calc.h): the four sites are unique and agree with each other, as Decode checks them in the game
        ha = [hits(d, s, ranges) for s in anysig]
        u32 = lambda at: struct.unpack_from("<I", d, at)[0]
        i32 = lambda at: struct.unpack_from("<i", d, at)[0]
        if any(len(h) != 1 for h in ha):
            print("FAIL %s: any armor sites %s (need 1 each)" % (build, [[hex(x) for x in h] for h in ha]))
            bad += 1
        else:
            fill, copy, words, sex = (h[0] for h in ha)
            fn = fill + 53 + i32(fill + 49)
            got = (d[fill + 48], fn < copy < fn + 0x400, copy + 34 + i32(copy + 30), u32(copy + 40), u32(copy + 6), u32(words + 18), u32(fill + 44), u32(sex + 52),
                   u32(sex + 3), u32(sex + 19))
            if got != (0xE8, True, exp[1], exp[2], 0x1F00, 0x1F00, 0x590, 0x590, 0x3A0, sex_off) or fill + 48 != fill_call:
                print("FAIL %s: any armor sites decode to %s" % (build, got))
                bad += 1
            else:
                print("ok %s: look fill call %X -> %X, words +1F00, sex +%X" % (build, fill + 48, fn, sex_off))
            hv = hits(d, viewer, ranges)
            v = hv[0] if len(hv) == 1 else 0
            if not v or (v + 23, v + 28 + i32(v + 24), u32(v + 12), u32(v + 19), u32(v + 3)) != (VIEWER[build], fn, 0x3A0, 0x590, u32(v + 31)):
                print("FAIL %s: character viewer site %s" % (build, [hex(x) for x in hv]))
                bad += 1
            else:
                print("ok %s: character viewer calls the same fill at %X" % (build, v + 23))
        why = session(d, ranges, get_player, slot0)
        if why:
            print("FAIL %s: online / player check: %s" % (build, why))
            bad += 1
        # game-thread tick site: unique, and it calls the callee found by its own pattern
        ht, hc = hits(d, tsite, ranges), hits(d, TICK_CALLEE, ranges)
        if len(ht) != 1 or len(hc) != 1 or ht[0] + 5 + struct.unpack_from("<i", d, ht[0] + 1)[0] != hc[0]:
            print("FAIL %s: game tick site %s callee %s" % (build, [hex(x) for x in ht], [hex(x) for x in hc]))
            bad += 1
        else:
            print("ok %s: look-busy +%X/+%X, refresh head ok, game tick %X -> %X" % (build, busy_state, busy_pending, ht[0], hc[0]))
    print("outfit patterns: %s" % ("FAIL" if bad else "ok"))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
