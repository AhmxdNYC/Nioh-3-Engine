"""carnage_patterns_test.py - Carnage Select's byte patterns (carnage_depths.h, and the start's in mod/tools/trips/trips_carnage.h) against game dumps (rule 5: any build, no build gates).
Each DLC2 build must hold CarnageRequest and CarnageTemplate exactly once; a pre-DLC2 build holds no
CarnageRequest / CarnageTemplate (the mod then refuses with "not on this game version"). Raw-file scan, offline.
Run: py -I tests/carnage_patterns_test.py <dump dir>  (skipped when the dumps are not there).
"""
import pathlib
import re
import struct
import sys

HERE = pathlib.Path(__file__).resolve().parent
SRC = (HERE.parents[1] / "tools/trips/trips_carnage.h").read_text(encoding="utf-8")  # the start is the Trips tool's
DEPTHS = (HERE.parent / "carnage_depths.h").read_text(encoding="utf-8")
# 'Depths: all floor bosses': BossInfo once, called from exactly two places, its table read where kDepthsDbAt says
DEPTHS_PAT = "".join(re.findall(r'"([^"]+)"', re.search(r"kDepthsInfoPat =(.*?);", DEPTHS, re.S).group(1)))
DEPTHS_DB = int(re.search(r"kDepthsDbAt = (0x[0-9A-Fa-f]+)", DEPTHS).group(1), 16)
PATS = {k: re.search(r'#define %s "([^"]+)"' % k, SRC).group(1) for k in ("TCA_REQ", "TCA_TPL")}


def rx(p):
    return re.compile(b"".join(b"." if t == "??" else re.escape(bytes([int(t, 16)])) for t in p.split()), re.S)


def callers(data, fn):
    n, i = 0, data.find(b"\xE8", 0x1000)
    while 0 <= i < len(data) - 5:
        n += i + 5 + struct.unpack_from("<i", data, i + 1)[0] == fn
        i = data.find(b"\xE8", i + 1)
    return n


def main():
    root = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else r"D:\nioh3-re")
    want = {"exe-dlc3-30101": 1, "exe-dlc2-30002": 1, "exe-dlc2-day1": 1, "exe-baseline-pre-dlc2-e22c4a63": 0}
    bad = ran = 0
    for d, n in want.items():
        f = root / d / "Nioh3.dump.exe"
        if not f.exists():
            continue
        ran += 1
        data = f.read_bytes()
        got = {k: len(rx(v).findall(data)) for k, v in PATS.items()}
        exp = {"TCA_REQ": n, "TCA_TPL": n}
        info = [m.start() for m in rx(DEPTHS_PAT).finditer(data)]
        got["BossInfo"], exp["BossInfo"] = len(info), n
        if info:
            got["BossInfo callers"], exp["BossInfo callers"] = callers(data, info[0]), 2
            got["mov rbp,[rip]"], exp["mov rbp,[rip]"] = data[info[0] + DEPTHS_DB:info[0] + DEPTHS_DB + 3], b"\x48\x8B\x2D"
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
