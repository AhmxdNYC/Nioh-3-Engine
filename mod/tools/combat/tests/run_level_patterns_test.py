r"""run_level_patterns_test.py - #anybuild for the endless run's levels (combat_level.h), on 2.02, 3.00.01 and 3.00.02:
  1. every function RlInit / RlInitWrite and RushTimerOff find by pattern is there exactly once (rush_reallevel_patterns_test.py covers 3.00.x only);
  2. the game's own re-level sequence calls exactly those, in RlApply's order;
  3. the level field [status+34h] really drives health, attack, defence: the getter reads it, and the three curve readers ask the same table for
     columns 2, 3 and 4 by that level;
  4. HP set 66C188 is an address of the shared table (checked by anybuild_patterns itself).

    py -I tests/run_level_patterns_test.py
"""
import pathlib
import re
import struct
import sys

HERE = pathlib.Path(__file__).resolve().parent
ROOT = HERE.parents[3]
sys.path.insert(0, str(ROOT / "tools"))
import anybuild_patterns as ab  # noqa: E402

text = (HERE / "rush_reallevel_patterns_test.py").read_text(encoding="utf-8")
IDIOM = "".join(re.findall(r'"([0-9A-F? ]+)"', re.search(r"^IDIOM = \((.*?)\)$", text, re.S | re.M)[1]))
CALLS = [(int(a), b) for a, b in re.findall(r"\((\d+), \"(\w+)\"\)", re.search(r"^IDIOM_CALLS = \[(.*?)\]$", text, re.M)[1])]
src = (HERE.parent / "combat_rush.h").read_text(encoding="utf-8")
pats = dict(re.findall(r'\bRlFind\s*\(\s*"(\w+)"\s*,\s*"([0-9A-Fa-f? ]+)"', src))
timer = re.search(r'RushTimerOff.*?GrParse\("([0-9A-F? ]+)"', src, re.S)
bad = seen = 0


def check(ok, msg):
    global bad
    if not ok:
        bad += 1
        print("FAIL", msg)
    return ok


check(len(pats) == 8 and timer and len(CALLS) == 6, "the sources are not read right")
pats["AttackCountdown"] = timer[1]
pats["LevelOf"] = "48 8B 81 D8 07 00 00 48 85 C0 75 ?? 48 8B 41 08 8B 40 34 C3"  # mov rax,[rcx+7D8]; none: mov rax,[rcx+8]; mov eax,[rax+34]
for name, col in (("Attack", 3), ("Defence", 4)):
    pats[name] = "40 53 48 83 EC 20 44 0F B7 C1 48 8B 0D ?? ?? ?? ?? 8B DA BA %02X 00 00 00" % col  # LevelCurve's twins
for ver, path in {"2.02": ab.V202, **ab.DUMPS}.items():
    if not path.exists():
        print("run_level_patterns_test: %s dump absent, skipped" % ver)
        continue
    seen += 1
    img = ab.map_dump(path)
    secs = ab.exec_sections(img)
    got = {}
    for n, p in pats.items():
        h = ab.scan(img, secs, p)
        if check(len(h) == 1, "%s: %s found %d times" % (ver, n, len(h))):
            got[n] = h[0]
    if len(got) != len(pats):
        continue

    def rel(at, n):
        return at + n + struct.unpack_from("<i", img, at + n - 4)[0]

    seqs = ab.scan(img, secs, IDIOM, 8)
    check(seqs, "%s: the game's re-level sequence is not there" % ver)
    for s in seqs:
        for off, fn in CALLS:
            check(img[s + off] == 0xE8 and rel(s + off, 5) == got[fn], "%s: re-level at %X calls something else than %s" % (ver, s, fn))
    # one table: the same global, the same place in it, the same reader
    tab = {(rel(got[n] + 10, 7), bytes(img[got[n] + 24:got[n] + 31]), rel(got[n] + 31, 5)) for n in ("LevelCurve", "Attack", "Defence")}
    check(len(tab) == 1, "%s: health, attack and defence do not read one table" % ver)
    off = struct.unpack_from("<I", img, got["AttackCountdown"] + 2)[0]
    check(0x800 <= off <= 0x2000 and off % 4 == 0, "%s: attack countdown at +%X" % (ver, off))
    print("  %s: re-level at %s, health / attack / defence %X / %X / %X from one table, level getter %X, countdown +%X" % (
        ver, ", ".join("%X" % s for s in seqs), got["LevelCurve"], got["Attack"], got["Defence"], got["LevelOf"], off))
rvas = (ROOT / "mod" / "Nioh3Training" / "rvas.json").read_text(encoding="utf-8")
check('"0x66C188"' in rvas, "66C188 is not in rvas.json")
print("run_level_patterns_test: " + ("%d FAILED" % bad if bad else "ok (%d dumps)" % seen))
sys.exit(1 if bad else 0)
