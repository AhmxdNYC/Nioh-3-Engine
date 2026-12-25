r"""run_turns_test.py - #anybuild for run_attackers (combat_turns_hook.h), on 2.02, 3.00.01 and 3.00.02: the game's question whether another enemy attacks already is there
once, and exactly one call and one tail jump in all of its code lead to it. Both are what the hook takes, so nothing else may.

    py -I tests/run_turns_test.py
"""
import pathlib
import re
import struct
import sys

ROOT = pathlib.Path(__file__).resolve().parents[4]
sys.path.insert(0, str(ROOT / "tools"))
import anybuild_patterns as ab  # noqa: E402

row = re.search(r'\{0xA83D4, GRV_CODE, "([0-9A-F? ]+)"', (ROOT / "mod" / "common" / "rvas_gen.h").read_text(encoding="utf-8"))
bad = seen = 0
if not row:
    sys.exit("run_turns_test: A83D4 is not in rvas_gen.h")
for ver, path in {"2.02": ab.V202, **ab.DUMPS}.items():
    if not path.exists():
        print("run_turns_test: %s dump absent, skipped" % ver)
        continue
    seen += 1
    img = ab.map_dump(path)
    secs = ab.exec_sections(img)
    at = ab.scan(img, secs, row[1])
    if len(at) != 1:
        bad += 1
        print("FAIL %s: the question found %d times" % (ver, len(at)))
        continue
    hits = {0xE8: [], 0xE9: []}
    for s in secs:
        lo, hi = s
        code = bytes(img[lo:hi])
        for m in re.finditer(rb"[\xE8\xE9]", code):
            p = m.start()
            if p + 5 <= len(code) and lo + p + 5 + struct.unpack_from("<i", code, p + 1)[0] == at[0]:
                hits[code[p]].append(lo + p)
    if len(hits[0xE8]) != 1 or len(hits[0xE9]) != 1:
        bad += 1
        print("FAIL %s: calls %s, jumps %s" % (ver, hits[0xE8], hits[0xE9]))
    else:
        print("  %s: the question %X, asked by the call %X and the jump %X" % (ver, at[0], hits[0xE8][0], hits[0xE9][0]))
print("run_turns_test: " + ("%d FAILED" % bad if bad else "ok (%d dumps)" % seen))
sys.exit(1 if bad else 0)
