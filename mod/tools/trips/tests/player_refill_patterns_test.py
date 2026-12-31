r"""player_refill_patterns_test.py - what gives the player his things back is found on any game version (mod/common/player_refill_calc.h,
player_items_calc.h for elixirs and ammo).

On the dumps of 3.00.02, 3.00.01 and 2.02: the three script functions are there by name, each pattern matches at one place, the soul core list and the
storehouse part of the recovery are told apart, and everything is what is known of that version. Skips a dump that is not there.

    py -I mod/tools/trips/tests/player_refill_patterns_test.py
"""
import pathlib
import re
import struct
import sys

ROOT = pathlib.Path(__file__).resolve().parents[4]
sys.path[:0] = [str(ROOT / "tools"), str(ROOT / "mod/common/tests")]
import anybuild_patterns as ab  # noqa: E402
from player_style_patterns_test import LOOK, functions  # noqa: E402

SRC = (ROOT / "mod/common/player_refill_calc.h").read_text(encoding="utf-8")
FNS = re.findall(r'\{"(Player::\w+)", "([0-9A-F? ]+)"\}', SRC)
ITEMS = re.search(r'kN3RfItems\[\] = "([0-9A-F? ]+)"', SRC).group(1)
DEEP = int(re.search(r"#define N3RF_LOOK (0x[0-9A-F]+)", SRC).group(1), 16)
ISRC = (ROOT / "mod/common/player_items_calc.h").read_text(encoding="utf-8")
HEAL, SETS, ROOM = [re.search(r'kN3Rf%s\[\] = "([0-9A-F? ]+)"' % k, SRC).group(1) for k in ("Heal", "Set", "Room")]
PARTS = re.findall(r'^    "([0-9A-F? ]+)",', ISRC, re.M)  # inside stock(), in the order of the enum
ONE = dict(re.findall(r'kN3It(\w+)\[\] = "([0-9A-F? ]+)"', ISRC))
SIZE = {k: int(v, 16) for k, v in re.findall(r"#define N3IT_(\w+)_LOOK (0x[0-9A-F]+)", ISRC)}
DLC2 = (0x5836C4, 0x715CF4, 0x715D54, 0x34694C, 0x582204, 0x303384, 0xAD6FE8, 0x348ECC, 0x246284)
IKNOWN = {  # known, count, count of one line, make, add, item record, the elixir's base number, carry limit, byte of the mode with its own elixir
    "3.01.01": (0x583754, 0x716654, 0x7166B4, 0x3469EC, 0x582294, 0x3033E4, 0xAD7138, 0x348F5C, 0x246284),
    "3.00.02": DLC2, "3.00.01": DLC2, "2.02": (0x54F124, 0x2FA4C4, 0x2FA554, 0x54CCD0, 0x54D324, 0xF4DBC, 0xA36D24, 0x54E48C, 0)}
check = ab.check
KNOWN = {  # recover, soul core list, storehouse, Arts Proficiency
    "3.01.01": (0x71B82C, 0x71F290, 0x583570, 0x3918),
    "3.00.02": (0x71AE30, 0x71E7F0, 0x5834E0, 0x3918), "3.00.01": (0x71AE30, 0x71E7F0, 0x5834E0, 0x3918), "2.02": (0x54AFBC, 0x54B734, 0x54EFA0, 0x3748)}


def rx(pat):
    return re.compile(b"(?=(" + b"".join(b"." if t == "??" else re.escape(bytes([int(t, 16)])) for t in pat.split()) + b"))", re.S)


def items(ver, img, stock, inv):
    """player_items_calc.h N3ItDecode, once more"""
    def u32(a):
        return struct.unpack_from("<I", img, a)[0]

    def to(a):
        return a + 4 + struct.unpack_from("<i", img, a)[0]

    def one(at, size, pat, what):
        h = [at + x.start() for x in rx(pat).finditer(img[at:at + size])]
        check(len(h) == 1, "%s: %s: %d places" % (ver, what, len(h)))
        return h[0] if h else None
    p = [one(stock, SIZE["STOCK"], pat, "part %d of the shrine's code" % k) for k, pat in enumerate(PARTS)]
    if None in p or not check(len(p) == 7, "%s: %d parts" % (ver, len(p))):
        return
    table, known, count, make, add, look, elixir = p
    base = [to(to(stock + x.start() + 6) + 1) for x in rx(ONE["OwnBase"]).finditer(img[stock:stock + SIZE["STOCK"]]) if img[to(stock + x.start() + 6)] == 0xE8]
    check(len(base) == 1, "%s: the elixir's base number: %s" % (ver, base))
    other = [stock + x.start() for x in rx(ONE["Other"]).finditer(img[stock:stock + SIZE["STOCK"]])]
    fc, fm, fa = to(count + 7), to(make + 5), to(add + 1)
    lst, lim = one(fa, SIZE["ADD"], ONE["List"], "the bag"), one(fa, SIZE["ADD"], ONE["Limit"], "the carry limit")
    ser, cnt = one(fm, SIZE["MAKE"], ONE["Serial"], "the count of items made"), one(fc, SIZE["COUNT"], ONE["One"], "the number of one line")
    if None in (lst, lim, ser, cnt):
        return
    got = (to(known + 1), fc, to(cnt + 15), fm, fa, to(look + 15), base[0], to(lim + 17), u32(other[0] + 3) if other else 0)
    check(got == IKNOWN[ver], "%s: items: %s" % (ver, [hex(v) for v in got]))
    check((u32(lst + 3), u32(lst + 28), u32(lst + 37), u32(cnt + 3)) == (0x927D8, 0xE8, 1500, 0xE8), "%s: the bag's place" % ver)
    check((u32(table + 16), img[look + 13], u32(elixir + 2) & 0xFFFF, img[ser + 6], img[ser + 14]) == (0x3D8, 0x68, 0x5E7, 8, 8), "%s: the tables" % ver)
    check(to(table + 3) == to(look + 3) and inv, "%s: the two tables are not the game's" % ver)
    print("  %s: elixirs and ammo: add %X, limit %X, free number of the elixir %X" % (ver, fa, got[7], base[0]))


def main():
    check(not re.findall(r"\b0x(?!1000000\b)[0-9A-Fa-f]{5,}", ISRC), "a game address in player_items_calc.h")
    check([n for n, _ in FNS] == ["Player::RecoverFullAndItem", "Player::IsSamuraiReinforceGaugeFull", "Player::FillAmritaGauge"], "the table changed: %s" % FNS)
    check(not re.findall(r"\b0x[0-9A-Fa-f]{5,}", SRC), "a game address in player_refill_calc.h")
    done = 0
    for ver, path in list(ab.DUMPS.items()) + [("2.02", ab.V202)]:
        if not path.exists():
            print("  %s: dump not found - SKIP" % ver)
            continue
        img = ab.map_dump(path)

        def u32(a):
            return struct.unpack_from("<I", img, a)[0]

        def to(a):
            return a + 4 + struct.unpack_from("<i", img, a)[0]
        m = []
        for name, pat in FNS:
            hits = [f + x.start() for f in functions(img, name) for x in rx(pat).finditer(img[f:f + LOOK])]
            if check(len(hits) == 1, "%s: %s: %d places" % (ver, name, len(hits))):
                m.append(hits[0])
        if len(m) != 3:
            continue
        rec = to(m[0] + 13)
        h = [rec + x.start() for x in rx(HEAL).finditer(img[rec:rec + 0x100])]
        s = [to(h[0] + 5) + x.start() for x in rx(SETS).finditer(img[to(h[0] + 5):to(h[0] + 5) + 0x20])] if len(h) == 1 else []
        r = [a for a in (to(to(s[0] + 10) + k + 1) for k in range(0x60) if img[to(s[0] + 10) + k] == 0xE8) if 0 < a < len(img) - 64 and rx(ROOM).match(img[a:a + 64])] if len(s) == 1 else []
        check(len(r) == 1 and (img[h[0] + 3] + img[r[0] + 3], img[h[0] + 3] + img[r[0] + 24]) == (0x50, 0x60), "%s: the health held back: %s %s %s" % (ver, h, s, r))
        at = [rec + x.start() for x in rx(ITEMS).finditer(img[rec:rec + DEEP])]
        if not check(len(at) == 1, "%s: the items' part: %d places" % (ver, len(at))):
            continue
        i = at[0]
        check(to(i + 20) == to(i + 32), "%s: the two calls are not about the same items" % ver)
        got = (rec, to(i + 25), to(i + 37), u32(m[1] + 4))
        check(got == KNOWN[ver], "%s: %s" % (ver, [hex(v) for v in got]))
        check(u32(m[1] + 11) == got[3] + 4 and (u32(m[2] + 9), u32(m[2] + 2)) == (0x148, 0x160), "%s: the gauges" % ver)
        items(ver, img, got[2], to(i + 20))
        done += 1
        print("  %s: recovery %X, soul core list %X, elixirs and storehouse %X" % ((ver,) + got[:3]))
    print("player_refill_patterns_test: %s (%d dumps)" % ("FAILED" if ab.bad else "ok", done))
    return 1 if ab.bad else 0


if __name__ == "__main__":
    sys.exit(main())
