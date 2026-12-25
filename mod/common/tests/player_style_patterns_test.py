r"""player_style_patterns_test.py - the player's style and ninjutsu uses are found on any game version (mod/common/player_style_calc.h).

On the dumps of 3.00.02, 3.00.01 and 2.02 (the ones tools/anybuild_patterns.py uses): each of the four script functions is there by name, its pattern matches at
one place of one function with that name, every ?? is a field offset or a call (disassembly, needs capstone), the offsets agree with each other and are the
known ones. Skips a dump that is not there.

    py -I mod/common/tests/player_style_patterns_test.py
"""
import pathlib
import re
import struct
import sys

ROOT = pathlib.Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / "tools"))
import anybuild_patterns as ab  # noqa: E402

SRC = (ROOT / "mod/common/player_style_calc.h").read_text(encoding="utf-8")
FNS = re.findall(r'\{"(Player::\w+)", "([0-9A-F? ]+)"\}', SRC)
NUMBERS = {("RequestStyleChange", 27), ("FullNinjutsuGauge", 30)}  # plain numbers read out of the code: which action, how many slots
LOOK = int(re.search(r"#define N3PS_LOOK (0x[0-9A-F]+)", SRC).group(1), 16)
check = ab.check


def functions(img, name):
    """every function a table gives this name"""
    base = struct.unpack_from("<Q", img, struct.unpack_from("<I", img, 0x3C)[0] + 48)[0]
    at = img.find(b"\0" + name.encode() + b"\0")
    out, i = set(), 0
    key = struct.pack("<Q", base + at + 1)
    while at >= 0 and (i := img.find(key, i)) >= 0:
        f = struct.unpack_from("<Q", img, i + 8)[0] - base
        if i % 8 == 0 and 0x1000 < f < len(img) - LOOK:
            out.add(f)
        i += 8
    return out


def main():
    check([n.split("::")[1] for n, _ in FNS] == ["IsStyleSamurai", "RequestStyleChange", "SetSealStyleChange", "FullNinjutsuGauge"], "the table changed: %s" % FNS)
    check(not re.findall(r"\b0x[0-9A-Fa-f]{5,}", SRC), "a game address in player_style_calc.h")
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
        m = []
        for name, pat in FNS:
            rx = re.compile(b"(?=(" + b"".join(b"." if t == "??" else re.escape(bytes([int(t, 16)])) for t in pat.split()) + b"))", re.S)
            hits = [f + x.start() for f in functions(img, name) for x in rx.finditer(img[f:f + LOOK])]
            if check(len(hits) == 1, "%s: %s: %d places" % (ver, name, len(hits))):
                m.append(hits[0])
                w = ab.wildcard_fields(img, hits[0], pat.split(), cs) if cs else None
                check(w is None or (name[8:], w) in NUMBERS, "%s: %s byte +%s is a wildcard outside a field" % (ver, name, w))
        if len(m) != 4:
            continue

        def u32(a):
            return struct.unpack_from("<I", img, a)[0]

        def to(a):
            return a + 4 + struct.unpack_from("<i", img, a)[0]
        i, r, s, n = m
        check((u32(i + 3), img[i + 14]) == (0x3A0, 0x2C), "%s: where the style is" % ver)
        check((u32(r + 3), img[r + 15], u32(r + 27)) == (0x3B0, 8, 0x51) and u32(r + 42) == 0x3B0 and to(r + 22) == to(r + 49) != to(r + 35), "%s: the request" % ver)
        check((u32(s + 3), img[s + 15], u32(s + 24)) == (0x3B0, 8, 0xA6C), "%s: the lock" % ver)
        want = (0x3688, 3) if ver == "2.02" else (0x37C8, 6)
        check((u32(n + 3), img[n + 30], img[n + 23], img[n + 26]) == want + (0x18, 0x14), "%s: the ninjutsu uses" % ver)
        done += 1
        print("  %s: style +%X, lock +%X, %d ninjutsu slots at +%X" % (ver, img[i + 14], u32(s + 24), img[n + 30], u32(n + 3)))
    print("player_style_patterns_test: %s (%d dumps)" % ("FAILED" if ab.bad else "ok", done))
    return 1 if ab.bad else 0


if __name__ == "__main__":
    sys.exit(main())
