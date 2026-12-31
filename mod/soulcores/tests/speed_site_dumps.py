"""speed_site.h kHeadlessPattern on the game dumps: exactly one match, the same function rvas.json's full pattern finds, with the head as the
game ships it and with another module's entry hook over it. Skips (exit 0) without the dumps."""
import json
import re
import struct
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
DUMPS = [Path(r"D:\nioh3-re") / d / "Nioh3.dump.exe" for d in ("exe-dlc3-30101", "exe-dlc2-30002", "exe-dlc2-day1", "exe-baseline-pre-dlc2-e22c4a63")]


def rx(pat):
    return re.compile(b"".join(b"." if t == "??" else re.escape(bytes([int(t, 16)])) for t in pat.split()), re.S)


def execs(img):
    e = struct.unpack_from("<I", img, 0x3C)[0]
    sh = e + 24 + struct.unpack_from("<H", img, e + 20)[0]
    for i in range(struct.unpack_from("<H", img, e + 6)[0]):
        n, va = struct.unpack_from("<II", img, sh + i * 40 + 8)
        if struct.unpack_from("<I", img, sh + i * 40 + 36)[0] & 0x20000000:
            yield va, va + n


def hits(img, pat):
    r = rx(pat)
    return [m.start() for lo, hi in execs(img) for m in r.finditer(img, lo, hi)]


def main():
    full = next(e["pattern"] for e in json.loads((HERE.parent / "rvas.json").read_text(encoding="utf-8"))["rvas"] if e["rva"] == "0x134E68")
    less = re.search(r'kHeadlessPattern =\s*"([^"]+)"', (HERE.parent / "speed_site.h").read_text(encoding="utf-8")).group(1)
    a, b = full.split(), less.split()
    bad = 0 if len(a) == len(b) == 36 and b[:19] == ["??"] * 19 and a[19:] == b[19:] else 1
    seen = 0
    for p in DUMPS:
        if not p.exists():
            continue
        seen += 1
        img = bytearray(p.read_bytes())
        at = hits(img, full)
        ok = len(at) == 1 and hits(img, less) == at
        if ok:
            img[at[0]:at[0] + 7] = b"\xE9\x11\x22\x33\x44\x90\x90"  # the Combat tool's hook
            ok = hits(img, full) == [] and hits(img, less) == at
        print(f"{p.parent.name}: {'ok' if ok else 'FAIL'} {[hex(x) for x in at]}")
        bad += not ok
    print(f"speed_site_dumps: {'FAIL' if bad else 'ok'}" + ("" if seen else " (SKIP: no dumps)"))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
