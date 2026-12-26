r"""rl_kit_patterns_test.py - everything the Roguelike kit touches in the game is found on any game version (mod/roguelike/rl_kit_calc.h, kPlaces).

On the dumps of 3.00.02, 3.00.01 and 2.02: every place matches once in the function it belongs to (the level reset once in all code), every ?? is a displacement
or a branch, and each call and field is the known one of that version. Skips a dump that is not there. -v prints every field.

    py -I mod/roguelike/tests/rl_kit_patterns_test.py
"""
import pathlib
import re
import struct
import sys

ROOT = pathlib.Path(__file__).resolve().parents[3]
sys.path[:0] = [str(ROOT / "tools"), str(ROOT / "mod/common/tests")]
import anybuild_patterns as ab  # noqa: E402
from player_style_patterns_test import functions  # noqa: E402

SRC = (ROOT / "mod/roguelike/rl_kit_calc.h").read_text(encoding="utf-8")
GAME = (ROOT / "mod/roguelike/rl_kit_game.h").read_text(encoding="utf-8")
DROPS = dict(re.findall(r'#define (RL_DROP_\w+) "([0-9A-F? ]+)"', (ROOT / "mod/roguelike/rl_drops.h").read_text(encoding="utf-8")))
NAMES = re.search(r"enum PlaceId : int \{(.*?)kPlaceCount", SRC, re.S).group(1).replace(" = 0", "").replace("\n", " ").split(",")
NAMES = [n.strip() for n in NAMES if n.strip()]
ROWS = re.findall(r'^    \{(nullptr|"[\w:]+"), (-1|kPl\w+), (\d+), (0x[0-9A-F]+|0), "([0-9A-F? ]+)", (nullptr|"[0-9A-F? ]+")\},$', SRC, re.M)
check = ab.check
# place, offset of the four bytes (a call or a rip displacement) -> what it is on 3.00.02, 3.00.01, 2.02
CALLS = {
    ("kPlMake", 12): (0xE9D474, 0xE9D474, 0xDE3358), ("kPlMake", 24): (0x1DED0AC, 0x1DEBE2C, 0x1BDD780), ("kPlMake", 33): (0x25056AC, 0x2504180, 0x2285BF0),
    ("kPlMake", 44): (0x4EB4DA0, 0x4EB3DA0, 0x4751530), ("kPlMake", 70): (0x582204, 0x582204, 0x54D324), ("kPlWear", 3): (0x48EC640, 0x48EB620, 0x45B9E30),
    ("kPlWear", 16): (0x303384, 0x303384, 0xF4DBC), ("kPlWear", 59): (0x23EC468, 0x23EAF3C, 0x215BE10), ("kPlDrop", 33): (0x2406A8C, 0x2405560, 0x2175608),
    ("kPlDropBag", 11): (0x30294C, 0x30294C, 0xF464C), ("kPlDropCount", 4): (0x715D54, 0x715D54, 0x2FA554),
    ("kPlSkill", 3): (0x4EB50D0, 0x4EB40D0, 0x4751860), ("kPlSkill", 16): (0x31A018, 0x31A018, 0x555EB8), ("kPlSkill", 51): (0x3F0494, 0x3F0494, 0x215460C),
    ("kPlSkill", 62): (0x24A2FCC, 0x24A1AA0, 0x2222950), ("kPlSkill", 102): (0x319E84, 0x319E84, 0x556E0C), ("kPlButtonGet", 4): (0x31AE00, 0x31AE00, 0x556D44),
    ("kPlButtonSet", 14): (0x240BF4C, 0x240AA20, 0x217A7C8), ("kPlNin", 16): (0x2411694, 0x2410168, 0x21801A4), ("kPlSpirit", 13): (0x240F40C, 0x240DEE0, 0x217D8B4),
    ("kPlSpiritSet", 20): (0x71BBEC, 0x71BBEC, 0x2174F44), ("kPlAmrita", 3): (0x4EB50D0, 0x4EB40D0, 0x4751860), ("kPlReset", 0): (0x2409100, 0x2407BD4, 0x2177BB0), ("kPlReset", 181): (0x346C68, 0x346C68, 0x5529D8),
    ("kPlReset", 196): (0x2505704, 0x25041D8, 0x2285C48), ("kPlReset", 217): (0x23F0FDC, 0x23EFAB0, 0x21607D8), ("kPlGauge", 3): (0x1A2234, 0x1A2234, 0x20A914),
    ("kPlGauge", 41): (0x257008, 0x257008, 0x5FE49C), ("kPlMagic", 11): (0x34694C, 0x34694C, 0x54CCD0), ("kPlMagic", 38): (0x71EF24, 0x71EF24, 0x54BE68),
    ("kPlRecover", 13): (0x71AE30, 0x71AE30, 0x54AFBC), ("kPlCore", 6): (0x23FD260, 0x23FBD34, 0x216B7D8), ("kPlCore", 43): (0x2414A18, 0x24134EC, 0x2183744),
    ("kPlSpiritRow", 17): (0x58508C, 0x58508C, 0x3748E0),
    ("kPlAmritaGauge", 38): (0x71AD80, 0x71AD80, 0x3EDB1C),
    ("kPlSpiritForce", 40): (0x9A742C, 0x9A742C, 0x916FAC), ("kPlSpiritForceEnt", 44): (0x18C238, 0x18C238, 0x377D30),
    ("kPlQuick", 107): (0x2413C98, 0x241276C, 0x21828B0), ("kPlQuick", 86): (0x23FF9E8, 0x23FE4BC, 0x216E43C), ("kPlQuickPut", 10): (0x23EC4C4, 0x23EAF98, 0x215BE6C)}
SAME = {"kPlAmrita": {3: "player"}, "kPlMake": {44: "items", 33: "allowed"}, "kPlWear": {3: "data", 44: "items"}, "kPlDrop": {12: "items"}, "kPlSkill": {3: "player", 69: "player", 87: "data"}, "kPlNin": {8: "player"},
        "kPlSpirit": {3: "player"}, "kPlReset": {174: "items", 207: "items", 196: "coreAllowed"}, "kPlMagic": {29: "items", 22: "flag"}, "kPlCore": {22: "coreAllowed", 33: "items"},
        "kPlSpiritRow": {3: "data"}, "kPlQuick": {46: "items"}}
FIELDS = {  # place, offset -> value on 3.00 and on 2.02
    ("kPlDropWorn", 3): (0xE8, 0xE8), ("kPlBag", 5): (0x927C0, 0x927C0), ("kPlBag", 14): (0xF0, 0xF0), ("kPlWear", 27): (0x182, 0x182), ("kPlSkill", 97): (0x130, 0x130),
    ("kPlButton", 13): (0xAC, 0xAC), ("kPlButtonPage", 2): (0xBA, 0xBA), ("kPlSpiritSet", 6): (0x100, 0x100), ("kPlSpiritSet", 15): (0x100, 0x100),
    ("kPlReset", 21): (0x6A50, 0x69DC), ("kPlReset", 82): (0x6A50, 0x69DC), ("kPlReset", 104): (0x94, 0x94), ("kPlReset", 112): (0xA4, 0xA4), ("kPlReset", 118): (0xAC, 0xAC),
    ("kPlReset", 128): (0xB0, 0xB0), ("kPlReset", 136): (0xC0, 0xC0), ("kPlReset", 142): (0xC8, 0xC8), ("kPlGauge", 18): (0x3A0, 0x3A0), ("kPlGauge", 30): (0x37C8, 0x3688),
    ("kPlMagicList", 3): (0x1E0AD0, 0x1E0AD0), ("kPlMagicList", 21): (0xE8, 0xE8),
    ("kPlAmritaGauge", 15): (0x3A0, 0x3A0), ("kPlAmritaGauge", 26): (0x160, 0x160), ("kPlAmritaGauge", 33): (0x148, 0x148), ("kPlAmritaGauge", 45): (0x148, 0x148),
    ("kPlSpiritForce", 15): (0x3A0, 0x3A0), ("kPlSpiritForce", 28): (0x3AC, 0x3AC), ("kPlSpiritForce", 35): (0x1D8, 0x1D8), ("kPlSpiritRow", 12): (0x3F0, 0x3F0), ("kPlSpiritRow", 31): (0xFC, 0xFC)}
BYTES = {("kPlWear", 14): (0x68, 0x68), ("kPlDropBag", 9): (0x10, 0x10), ("kPlButton", 3): (0x2C, 0x2C), ("kPlGauge", 50): (0x18, 0x18), ("kPlGauge", 53): (0x14, 0x14), ("kPlGauge", 57): (6, 3), ("kPlAmrita", 13): (0x10, 0x10), ("kPlMoney", 3): (0x18, 0x18),
         ("kPlAmritaSet", 6): (0x10, 0x10), ("kPlAmritaSet", 23): (0x10, 0x10), ("kPlAmritaSet", 29): (0x10, 0x10)}


def rx(pat):
    return re.compile(b"(?=(" + b"".join(b"." if t == "??" else re.escape(bytes([int(t, 16)])) for t in pat.split()) + b"))", re.S)


def wildcards(img, at, pat, what):
    """every ?? lies in a displacement, or in the target of a branch (one plain number: how many ninjutsu slots there are)"""
    try:
        import capstone
    except ImportError:
        return
    cs = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_64)
    cs.detail = True
    t, free = pat.split(), set()
    for i in cs.disasm(bytes(img[at:at + len(t) + 8]), at):
        o = i.address - at
        if i.disp_size:
            free |= set(range(o + i.disp_offset, o + i.disp_offset + (4 if i.disp_size == 2 else i.disp_size)))  # 2: capstone, with the prefix 66
        if i.mnemonic[0] == "j" or i.mnemonic == "call":
            free |= set(range(o + i.imm_offset, o + i.imm_offset + i.imm_size))
        if i.mnemonic == "add" and i.op_str.startswith("rcx, "):
            free |= set(range(o + i.imm_offset, o + i.imm_offset + i.imm_size))  # where a list starts
        if i.mnemonic == "mov" and i.bytes[0] == 0xBA and what.endswith("kPlMagicList"):
            free |= set(range(o + 1, o + 5))  # the size of one line
        if i.bytes[:3] == b"\x41\x83\xf8":
            free.add(o + 3)
    bad = [k for k, b in enumerate(t) if b == "??" and k not in free]
    check(not bad, "%s: ?? at %s is not a displacement" % (what, bad))


def main():
    for s, n in ((SRC, "rl_kit_calc.h"), (GAME, "rl_kit_game.h")):
        check(not re.findall(r"\b0x[0-9A-Fa-f]{5,}\b", s), "a game address in " + n)
    check(len(ROWS) == len(NAMES), "%d places, %d names" % (len(ROWS), len(NAMES)))
    done = 0
    for v, (ver, path) in enumerate([("3.00.02", ab.DUMPS["3.00.02"]), ("3.00.01", ab.DUMPS["3.00.01"]), ("2.02", ab.V202)]):
        if not path.exists():
            print("  %s: dump not found - SKIP" % ver)
            continue
        img, m, seen = ab.map_dump(path), {}, {}

        def to(a):
            return a + 4 + struct.unpack_from("<i", img, a)[0]
        for name, (fn, up, call, look, pat, alt) in zip(NAMES, ROWS):
            what, look = ver + ": " + name, int(look, 16)
            if fn != "nullptr":
                hits = [f + x.start() for f in functions(img, fn.strip('"')) for x in rx(pat).finditer(img[f:f + look])]
            elif up != "-1":
                f = to(m[up] + int(call)) if up in m else 0
                hits = [f + x.start() for x in rx(pat).finditer(img[f:f + look])]
                if not hits and alt != "nullptr":
                    pat = alt.strip('"')
                    hits = [f + x.start() for x in rx(pat).finditer(img[f:f + look])]
            else:
                hits = [lo + x.start() for lo, hi in ab.exec_sections(img) for x in rx(pat).finditer(img[lo:hi])]
            if name in ("kPlMake", "kPlWear") and len(hits) == 2:  # two tables have the function; both must say the same
                k = 59 if name == "kPlWear" else 70
                check(to(hits[0] + k) == to(hits[1] + k), what + ": the two do not agree")
                hits = hits[:1]
            if check(len(hits) == 1, "%s: %d places" % (what, len(hits))):
                m[name] = hits[0]
                wildcards(img, hits[0], pat, what)
        for (p, o), want in CALLS.items():
            if p in m:
                got = m[p] + o if (p, o) == ("kPlReset", 0) else to(m[p] + o)
                check(want[v] == got, "%s: %s+%d: %X" % (ver, p, o, got))
        for p, d in SAME.items():
            for o, tag in d.items():
                if p in m:
                    check(seen.setdefault(tag, to(m[p] + o)) == to(m[p] + o), "%s: %s+%d is another %s" % (ver, p, o, tag))
        for tab, size in ((FIELDS, 4), (BYTES, 1)):
            for (p, o), want in tab.items():
                if p in m:
                    got = int.from_bytes(img[m[p] + o:m[p] + o + size], "little")
                    check(got == want[v == 2], "%s: %s+%d: field %X" % (ver, p, o, got))
        # rl_drops.h: the roll of an enemy's items, once in all code; the level out of its rules is added once in it
        roll = [lo + x.start() - 15 for lo, hi in ab.exec_sections(img) for x in rx(DROPS["RL_DROP_HEAD"]).finditer(img[lo:hi])]
        check(roll == [(0x597EE4, 0x597EE4, 0x9D92B0)[v]], "%s: drops: %s" % (ver, ["%X" % x for x in roll]))
        for f in roll:
            check(bytes(img[f:f + 15]).hex() == "488bc4555356574154415541564157", ver + ": drops: the first bytes")
            check(any(rx(DROPS["RL_DROP_LEVEL"]).match(img[f + i:f + i + 9]) for i in range(0x200, 0x400)), ver + ": drops: the level")
            sets = {to(f + i + 1) for i in range(0x400, 0xC00) if img[f + i] == 0xE8 and 0x1000 <= to(f + i + 1) < len(img) - 64 and rx(DROPS["RL_DROP_SET"]).match(img[to(f + i + 1):to(f + i + 1) + 64])}
            check(sets == {(0x3475DC, 0x3475DC, 0x5515AC)[v]}, "%s: drops: the level of a piece: %s" % (ver, ["%X" % x for x in sets]))
        if "-v" in sys.argv:
            print({k: "%X" % x for k, x in m.items()})
        done += 1
        print("  %s: %d of %d places" % (ver, len(m), len(NAMES)))
    print("rl_kit_patterns_test: %s (%d dumps)" % ("FAILED" if ab.bad else "ok", done))
    return 1 if ab.bad else 0


if __name__ == "__main__":
    sys.exit(main())
