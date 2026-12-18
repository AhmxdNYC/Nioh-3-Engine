r"""test_outfit_patterns.py - Outfits tab (src/outfits_core.h): both signatures the tab needs are unique in the executable
code of 3.00.02 and 3.00.01, and the state site decodes to the transmog global / offset / refresh found by hand.

    py -I tests/test_outfit_patterns.py [NEW_DUMP] [OLD_DUMP]

Signatures are read from src/outfits_core.h, so this always tests what the DLL scans for. Raw offset == RVA in the dumps.
Skips (exit 0) without the dumps. Exit 1 on any failure.
"""
import pathlib
import re
import struct
import sys

MOD = pathlib.Path(__file__).resolve().parent.parent
NEW = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else r"D:\nioh3-re\exe-dlc2-30002\Nioh3.dump.exe")
OLD = pathlib.Path(sys.argv[2] if len(sys.argv) > 2 else r"D:\nioh3-re\exe-dlc2-day1\Nioh3.dump.exe")

# build -> (state site, global, offset, set word call, refresh, slot index)
EXPECT = {
    "3.00.02": (0x25CB668, 0x4EB4DA0, 0x23F9F0, 0x1149B44, 0x25DA270, 0x3034FC),
    "3.00.01": (0x25CA0D0, 0x4EB3DA0, 0x23F9F0, 0x1149464, 0x25D8CD8, 0x3034FC),
}


def sig(name):
    src = (MOD / "src" / "outfits_core.h").read_text(encoding="utf-8")
    m = re.search(r"%s\s*=\s*\"([0-9A-F? ]+)\"" % name, src)
    if not m:
        raise SystemExit("FAIL: %s not found in outfits_core.h" % name)
    toks = m.group(1).split()
    for i, t in enumerate(toks):  # wildcards only on displacements: never the first byte, never a lone opcode byte
        if t != "??" and not re.fullmatch(r"[0-9A-F]{2}", t):
            raise SystemExit("FAIL: bad token %r in %s" % (t, name))
    return re.compile(b"".join(b"." if t == "??" else re.escape(bytes([int(t, 16)])) for t in toks), re.S)


def exec_ranges(d):
    pe = struct.unpack_from("<I", d, 0x3C)[0]
    nsec = struct.unpack_from("<H", d, pe + 6)[0]
    opt = struct.unpack_from("<H", d, pe + 20)[0]
    sec = pe + 24 + opt
    out = []
    for i in range(nsec):
        vs, va = struct.unpack_from("<II", d, sec + i * 40 + 8)
        ch = struct.unpack_from("<I", d, sec + i * 40 + 36)[0]
        if ch & 0x20000000:
            out.append((va, min(va + vs, len(d))))
    return out


def hits(d, rx, ranges):
    found = []
    for a, b in ranges:
        found += [m.start() for m in rx.finditer(d, a, b)]
    return found


def main():
    if not NEW.exists() or not OLD.exists():
        print("SKIP: dumps not found (%s, %s)" % (NEW, OLD))
        return 0
    state, slot = sig("kStateSig"), sig("kSlotSig")
    bad = 0
    for build, path in (("3.00.02", NEW), ("3.00.01", OLD)):
        d = path.read_bytes()
        ranges = exec_ranges(d)
        hs, hk = hits(d, state, ranges), hits(d, slot, ranges)
        exp = EXPECT[build]
        if len(hs) != 1 or len(hk) != 1:
            print("FAIL %s: state %s, slot %s (need exactly 1 each)" % (build, [hex(x) for x in hs], [hex(x) for x in hk]))
            bad += 1
            continue
        p = hs[0]
        g = p + 7 + struct.unpack_from("<i", d, p + 3)[0]
        off = struct.unpack_from("<I", d, p + 25)[0]
        sw = p + 34 + struct.unpack_from("<i", d, p + 30)[0]
        rf = p + 39 + struct.unpack_from("<i", d, p + 35)[0]
        got = (p, g, off, sw, rf, hk[0])
        if got != exp:
            print("FAIL %s: got %s expected %s" % (build, [hex(x) for x in got], [hex(x) for x in exp]))
            bad += 1
            continue
        print("ok %s: state %X -> [%X]+%X set %X refresh %X, slot index %X" % (build, *got))
    print("outfit patterns: %s" % ("FAIL" if bad else "ok"))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
