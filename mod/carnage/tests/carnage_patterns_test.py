"""carnage_patterns_test.py - Carnage Select's byte patterns (carnage_game.h) against game dumps (rule 5: any build, no build gates).
Each DLC2 build must hold CarnageRequest, CarnageTemplate and the mission-queue load exactly once; a pre-DLC2 build holds no
CarnageRequest / CarnageTemplate (the mod then refuses with "not on this game version"). Raw-file scan, offline.
Run: py -I tests/carnage_patterns_test.py <dump dir>  (skipped when the dumps are not there).
"""
import pathlib
import re
import sys

HERE = pathlib.Path(__file__).resolve().parent
SRC = (HERE.parent / "carnage_game.h").read_text(encoding="utf-8")
PATS = {k: re.search(r'%s = "([^"]+)"' % k, SRC).group(1) for k in ("kCwReqPat", "kCwTplPat", "kCwQueuePat")}


def rx(p):
    return re.compile(b"".join(b"." if t == "??" else re.escape(bytes([int(t, 16)])) for t in p.split()), re.S)


def main():
    root = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else r"D:\nioh3-re")
    want = {"exe-dlc2-30002": 1, "exe-dlc2-day1": 1, "exe-baseline-pre-dlc2-e22c4a63": 0}
    bad = ran = 0
    for d, n in want.items():
        f = root / d / "Nioh3.dump.exe"
        if not f.exists():
            continue
        ran += 1
        data = f.read_bytes()
        got = {k: len(rx(v).findall(data)) for k, v in PATS.items()}
        exp = {"kCwReqPat": n, "kCwTplPat": n, "kCwQueuePat": 1}
        ok = got == exp
        bad += not ok
        print("%s %s: %s" % ("ok  " if ok else "FAIL", d, got))
    if not ran:
        print("carnage_patterns_test: skipped (no dumps under %s)" % root)
        return 0
    print("carnage_patterns_test: %d dumps, %d failed" % (ran, bad))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
