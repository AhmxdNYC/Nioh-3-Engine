r"""an_patterns_test.py - Attack Names finds its places by byte pattern on any game version (mod/common/move_names/an_sites.h).

On the dumps of 3.00.02, 3.00.01 and 2.02 (the ones tools/anybuild_patterns.py uses):
  1. every pattern matches exactly once in the executable sections, and every ?? is a field offset (disassembly, needs capstone);
  2. the offsets read out of the matches agree with each other and are the known ones, and a third place in the game's code, not used by
     the mod, says the same;
  3. the game itself takes bit 31 of the skill word as "no skill" and its low 16 bits as the id, as the mod does.
Also checks that the mod has no game address. Skips a dump that is not there.

    py -I mod/attacknames/tests/an_patterns_test.py
"""
import pathlib
import re
import struct
import sys

ROOT = pathlib.Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / "tools"))
import anybuild_patterns as ab  # noqa: E402

MOD = ROOT / "mod/attacknames"
NAMES = ROOT / "mod/common/move_names"
SITES = dict(re.findall(r'\{"(\w+)", "([0-9A-F? ]+)"\}', (NAMES / "an_sites.h").read_text(encoding="utf-8")))
OTHER = "48 8B 88 ?? ?? 00 00 33 C0 48 85 C9 74 04 48 8B 41 ?? 8B 80 ?? ?? 00 00 C1 E8 1F 34 01 C3"  # "has a skill": not bit 31
KNOWN = (0xE8, 0x20, 0xDC, 0x0C)
check = ab.check


def main():
    check(list(SITES) == ["skill", "rowid"], "an_sites.h table changed: %s" % list(SITES))
    for f in (MOD / "attacknames.cpp", MOD / "an_list_calc.h", MOD / "an_look_calc.h", MOD / "an_draw.h", NAMES / "an_row_calc.h", NAMES / "an_name_calc.h",
              NAMES / "an_sites.h", NAMES / "an_read.h"):
        src = re.sub(r"//[^\n]*", "", f.read_text(encoding="utf-8"))
        big = [x for x in re.findall(r"\b0x([0-9A-Fa-f]{5,7})u?\b", src) if len(x) != 6 and int(x, 16) != 0x10000]  # 6 digits = colours
        check(not big, "a game address in %s: %s" % (f.name, big))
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
        for n, pat in {**SITES, "other": OTHER}.items():
            h = ab.scan(img, secs, pat)
            if check(len(h) == 1, "%s: %s matches %d times" % (ver, n, len(h))):
                at[n] = h[0]
                w = ab.wildcard_fields(img, h[0], pat.split(), cs) if cs else None
                check(w is None, "%s: %s byte +%s is a wildcard outside a field offset" % (ver, n, w))
        if len(at) != 3:
            continue

        def u32(a):
            return struct.unpack_from("<I", img, a)[0]
        s, r, o = at["skill"], at["rowid"], at["other"]
        got = (u32(s + 3), img[s + 17], u32(s + 20), img[r + 26])
        check(got == KNOWN, "%s: offsets %s" % (ver, [hex(x) for x in got]))
        check(u32(s + 38) == got[2] and u32(r + 3) == got[0] and img[r + 15] == img[r + 22] == got[1], "%s: the two sites disagree" % ver)
        check((u32(o + 3), img[o + 17], u32(o + 20)) == got[:3], "%s: a third place in the game says otherwise" % ver)
        done += 1
        print("  %s: +0x%X -> +0x%X -> skill +0x%X, id +0x%X" % ((ver,) + got))
    print("an_patterns_test: %s (%d dumps)" % ("FAILED" if ab.bad else "ok", done))
    return 1 if ab.bad else 0


if __name__ == "__main__":
    sys.exit(main())
