r"""cn_patterns_test.py - Cancel finds its places by byte pattern on any game version (mod/combatflow/cn_sites.h).

On the dumps of 3.00.02, 3.00.01 and 2.02 (the ones tools/anybuild_patterns.py uses):
  1. every pattern matches exactly once in the executable sections, and every ?? is a branch target or a distance (disassembly, needs capstone);
  2. the two places in the key scan are the game's own bytes, as the mod checks them, and the two calls return where it expects;
  3. exactly one function table has both functions at the two places the mod changes.
Also checks that the mod has no game address. Skips a dump that is not there.

    py -I mod/combatflow/tests/cn_patterns_test.py
"""
import pathlib
import re
import struct
import sys

ROOT = pathlib.Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / "tools"))
import anybuild_patterns as ab  # noqa: E402

MOD = ROOT / "mod/combatflow"
SITES = (MOD / "cn_sites.h").read_text(encoding="utf-8")
CALC = (MOD / "cn_calc.h").read_text(encoding="utf-8")
PAT = dict(re.findall(r'#define CN_(\w+) "([0-9A-F? ]+)"', SITES))
DEF = {k: int(v, 0) for k, v in re.findall(r"#define (CN_\w+) (0x[0-9A-F]+|\d+)\b", SITES + CALC)}
check = ab.check


def stock(name):
    text = re.search(r"%s\[\] = \{([^}]+)\}" % name, CALC)[1]
    return bytes(int(x, 0) for x in text.replace("\n", " ").split(","))


def main():
    check(set(PAT) == {"SCAN", "COND", "KEEP", "MOVES", "NEXT", "FIRST", "OPENS", "POOL", "WIN"}, "cn_sites.h patterns: %s" % list(PAT))
    for f in ("cn_game.h", "cn_calc.h", "cn_sites.h"):
        src = re.sub(r"//[^\n]*", "", (MOD / f).read_text(encoding="utf-8"))
        big = [x for x in re.findall(r"\b0x([0-9A-Fa-f]{5,8})u?\b", src) if not x.startswith("00")]
        check(not big, "a game address in %s: %s" % (f, big))
    try:
        import capstone
        cs = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_64)
        cs.detail = True
    except ImportError:
        cs = None
        print("  capstone missing, wildcard check skipped")
    done = 0
    for ver, path in list(ab.DUMPS.items()) + [("2.02", ab.V202)]:
        if not path.exists():
            print("  %s: dump not found - SKIP" % ver)
            continue
        img = ab.map_dump(path)
        secs = ab.exec_sections(img)
        at = {}
        for n, pat in PAT.items():
            h = ab.scan(img, secs, pat)
            if check(len(h) == 1, "%s: %s matches %d times" % (ver, n, len(h))):
                at[n] = h[0]
                w = ab.wildcard_fields(img, h[0], pat.split(), cs) if cs else None
                check(w is None, "%s: %s byte +%s is a wildcard outside a branch target or distance" % (ver, n, w))
        if len(at) != len(PAT):
            continue
        one = at["SCAN"] - DEF["CN_SCAN_AT"]
        two = one + DEF["CN_GATE2"]
        check(at["SCAN"] + len(PAT["SCAN"].split()) == two, "%s: the pattern does not end at the second place" % ver)
        check(img[one:one + len(stock("one"))] == stock("one") and img[two:two + len(stock("two"))] == stock("two"), "%s: the two places hold other code" % ver)
        check(two + len(stock("two")) <= one + DEF["CN_GATES"], "%s: CN_GATES is too small" % ver)
        check(img[one - 0x17:one - 0x11] == b"\xFF\x90" + struct.pack("<I", DEF["CN_SLOT_BUTTON"]), "%s: the button is not asked before the conditions" % ver)
        mv = at["MOVES"]
        call = mv + len(PAT["MOVES"].split()) - 1
        head = call + 5 + struct.unpack_from("<i", img, call + 1)[0]
        check(0 < one - head < 0x480, "%s: the pattern of the move does not call the key scan" % ver)
        check(struct.unpack_from("<I", img, mv + 4)[0] == DEF["CN_MOVE"], "%s: CN_MOVE" % ver)
        for ret, slot in (("CN_RET1", "CN_SLOT_COND"), ("CN_RET2", "CN_SLOT_KEEP")):
            call = one + DEF[ret] - 6
            check(img[call:call + 6] == b"\xFF\x90" + struct.pack("<I", DEF[slot]), "%s: %s is not behind the call" % (ver, ret))
        # Mist: the call the mod answers, and every offset it reads, as they stand in the game's code
        ret = at["NEXT"] + DEF["CN_NEXT_RET"]
        check(img[ret - 6:ret + 2] == b"\xFF\x90" + struct.pack("<I", DEF["CN_SLOT_COND"]) + b"\x84\xC0", "%s: CN_NEXT_RET is not behind the call" % ver)
        check(0 < at["NEXT"] - at["FIRST"] < 0x200, "%s: the two Mist places are not in one function" % ver)
        check(struct.unpack_from("<I", img, at["FIRST"] + 4)[0] == DEF["CN_STARTED"], "%s: CN_STARTED" % ver)
        p = PAT["OPENS"].split()
        where = lambda text: at["OPENS"] + next(i for i in range(len(p)) if p[i:i + len(text.split())] == text.split()) + len(text.split())  # noqa: E731
        check(struct.unpack_from("<I", img, where("48 8B 81"))[0] == DEF["CN_MOVE"] and img[where("48 8B 50")] == DEF["CN_ROW"], "%s: CN_ROW" % ver)
        check(struct.unpack_from("<I", img, where("48 8B B8"))[0] == DEF["CN_STATUS"] and struct.unpack_from("<I", img, where("80 BA"))[0] == DEF["CN_ROW_BACK"], "%s: CN_STATUS or CN_ROW_BACK" % ver)
        ki = struct.unpack_from("<I", img, where("48 8D 8F"))[0]
        call = at["OPENS"] + len(p) - 1
        check(call + 5 + struct.unpack_from("<i", img, call + 1)[0] == at["POOL"], "%s: the window does not ask for the Ki to win back" % ver)
        check(ki + img[at["WIN"] + 18] == DEF["CN_KI"], "%s: CN_KI" % ver)
        e = struct.unpack_from("<I", img, 0x3C)[0]
        base = struct.unpack_from("<Q", img, e + 24 + 24)[0]
        want, other = (struct.pack("<Q", base + at[n]) for n in ("COND", "KEEP"))
        tables, p = [], img.find(want)
        while p >= 0:
            t = p - DEF["CN_SLOT_COND"]
            if p % 8 == 0 and img[t + DEF["CN_SLOT_KEEP"]:t + DEF["CN_SLOT_KEEP"] + 8] == other:
                tables.append(t)
            p = img.find(want, p + 1)
        check(len(tables) == 1, "%s: %d controller tables" % (ver, len(tables)))
        done += 1
        print("  %s: key scan %X, conditions %X, keep %X, controller table %s" % (ver, one, at["COND"], at["KEEP"], ["%X" % t for t in tables]))
    print("cn_patterns_test: %s (%d dumps)" % ("FAILED" if ab.bad else "ok", done))
    return 1 if ab.bad else 0


if __name__ == "__main__":
    sys.exit(main())
