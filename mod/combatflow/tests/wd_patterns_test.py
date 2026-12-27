r"""wd_patterns_test.py - the places of the game's weapon display are found by byte pattern on any game version (mod/combatflow/wd_sites.h).

On the dumps of 3.00.02, 3.00.01 and 2.02 (the ones tools/anybuild_patterns.py uses) and any file in N3_MORE_DUMPS (separated by ;):
  1. every pattern matches exactly once in the executable sections, and every ?? is a branch target or a distance (needs capstone);
  2. the call that lights a diamond goes to the function the mod calls for the same;
  3. exactly one function table has both functions at the two places the mod looks at.
Also checks that the mod has no game address here. Skips a dump that is not there.

    py -I mod/combatflow/tests/wd_patterns_test.py
"""
import os
import pathlib
import re
import struct
import sys

ROOT = pathlib.Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / "tools"))
import anybuild_patterns as ab  # noqa: E402

MOD = ROOT / "mod/combatflow"
SITES = (MOD / "wd_sites.h").read_text(encoding="utf-8")
PAT = dict(re.findall(r'#define WD_(\w+) "([0-9A-F? ]+)"', SITES))
DEF = {k: int(v, 0) for k, v in re.findall(r"#define (WD_\w+) (0x[0-9A-F]+|\d+)\b", SITES)}
check = ab.check


def target(img, call):
    return call + 5 + struct.unpack_from("<i", img, call + 1)[0]


def main():
    check(set(PAT) == {"SETUP", "STEP", "LIGHT", "PLAY_END"}, "wd_sites.h patterns: %s" % list(PAT))
    for f in ("wd_game.h", "wd_calc.h", "wd_sites.h"):
        src = re.sub(r"//[^\n]*", "", (MOD / f).read_text(encoding="utf-8"))
        big = [x for x in re.findall(r"\b0x([0-9A-Fa-f]{5,16})(?:u|ull)?\b", src)]
        check(not big, "a game address in %s: %s" % (f, big))
    try:
        import capstone
        cs = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_64)
        cs.detail = True
    except ImportError:
        cs = None
        print("  capstone missing, wildcard check skipped")
    more = [pathlib.Path(p) for p in os.environ.get("N3_MORE_DUMPS", "").split(";") if p]
    done = 0
    for ver, path in list(ab.DUMPS.items()) + [("2.02", ab.V202)] + [(p.name, p) for p in more]:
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
        for n, off in (("SETUP", DEF["WD_SETUP_ADD"]), ("LIGHT", DEF["WD_LIGHT_CALL"])):
            check(img[at[n] + off] == 0xE8, "%s: %s has no call at +%d" % (ver, n, off))
        check(target(img, at["LIGHT"] + DEF["WD_LIGHT_CALL"]) == at["PLAY_END"], "%s: the diamond is lit by another function" % ver)
        e = struct.unpack_from("<I", img, 0x3C)[0]
        base = struct.unpack_from("<Q", img, e + 24 + 24)[0]
        want, tables = struct.pack("<Q", base + at["SETUP"]), []
        p = img.find(want)
        while p >= 0:
            t = p - DEF["WD_SLOT_SETUP"]
            step = struct.unpack_from("<Q", img, t + DEF["WD_SLOT_STEP"])[0] - base
            if p % 8 == 0 and 0 < at["STEP"] - step < DEF["WD_STEP_MAX"]:
                tables.append(t)
            p = img.find(want, p + 1)
        check(len(tables) == 1, "%s: %d tables" % (ver, len(tables)))
        done += 1
        print("  %s: made at %X, step %X, lit by %X, table %s" % (ver, at["SETUP"], at["STEP"], at["PLAY_END"], ["%X" % t for t in tables]))
    print("wd_patterns_test: %s (%d dumps)" % ("FAILED" if ab.bad else "ok", done))
    return 1 if ab.bad else 0


if __name__ == "__main__":
    sys.exit(main())
