r"""trips_gate_patterns_test.py - the game's own delete for a placed object is found on any game version (trips_gate_foe.h).

On the dumps of 3.00.02, 3.00.01 and 2.02: the pattern matches at one place, the byte is where the row has it, and the loop round it walks the
rows as TgRow does (list at +18 / +20, 16 bytes a row, the object's type at +74). The call in it leads to the delete: the game's scripts call the
same one (DeleteMissionAllGadget), its manager is the one GadgetCreateFromRecord asks, and it waits while [manager + E4] is not 0. Skips a dump that is not there.

The game's time to hold a button (trips_gate_press.h): its row in rvas.json matches at one place, leads to a function that begins with the bytes the hook
asks for, reads the type at +B0, touches only eax and edx, and answers 15, 120 or 75.

    py -I mod/tools/trips/tests/trips_gate_patterns_test.py
"""
import json
import pathlib
import re
import struct
import sys

ROOT = pathlib.Path(__file__).resolve().parents[4]
sys.path.insert(0, str(ROOT / "tools"))
import anybuild_patterns as ab  # noqa: E402

SRC = (ROOT / "mod/tools/trips/trips_gate_foe.h").read_text(encoding="utf-8")
PAT, MGR, BUSY = (re.search(r'%s\[\] = "([0-9A-F? ]+)"' % n, SRC).group(1) for n in ("kTgGone", "kTgGoneMgr", "kTgGoneBusy"))


HOLD = next(r for r in json.loads((ROOT / "mod/Nioh3Training/rvas.json").read_text(encoding="utf-8"))["rvas"] if int(r["rva"], 16) == 0x2251A78)


def rx(pat):
    return re.compile(b"".join(b"." if t == "??" else re.escape(bytes([int(t, 16)])) for t in pat.split()), re.S)


# GadgetCreateFromRecord: the type out of the record, the manager, then type << 4 | 6 (2.02, 3.00)
BORN = re.compile(b"|".join(rx(p).pattern for p in (
    "8B 41 08 85 C0 0F 84 ?? ?? ?? ?? 48 8B 0D ?? ?? ?? ?? C1 E0 04 83 C8 06",
    "8B 59 08 85 DB 0F 84 ?? ?? ?? ?? 48 8B 0D ?? ?? ?? ?? 8B C3 C1 E0 04 83 C8 06")), re.S)


def main():
    done = 0
    for ver, path in list(ab.DUMPS.items()) + [("2.02", ab.V202)]:
        if not path.exists():
            print("  %s: dump not found - SKIP" % ver)
            continue
        img = ab.map_dump(path)
        at = [lo + m.start() for lo, hi in ab.exec_sections(img) for m in rx(PAT).finditer(img[lo:min(hi, len(img))])]
        if not ab.check(len(at) == 1, "%s: %d places" % (ver, len(at))):
            continue
        a, head, tail = at[0], bytes(img[at[0] - 0xB0:at[0]]), bytes(img[at[0]:at[0] + 0x90])
        ab.check(struct.unpack_from("<I", img, a + 3)[0] == 0x162, "%s: the byte's place" % ver)
        ab.check(rx("49 8B 5E 18 49 8B 46 20 48 C1 E0 04 49 03 46 18").search(head) is not None, "%s: the list of rows" % ver)
        ab.check(rx("48 8B 7B 08").search(head) is not None and rx("8B 57 74").search(head) is not None, "%s: the row and its type" % ver)
        ab.check(rx("48 83 C3 10").search(tail) is not None, "%s: 16 bytes a row" % ver)
        rel = lambda p: p + 4 + struct.unpack_from("<i", img, p)[0]  # noqa: E731
        d = rel(a + 30)
        m = rx(MGR).search(bytes(img[d:d + 0x60]))
        w = rx(BUSY).search(bytes(img[rel(d + m.start() + 16):rel(d + m.start() + 16) + 0x60])) if m else None
        ab.check(bool(m and w) and m.start() < 0x40 and w.start() < 0x40, "%s: the delete" % ver)
        if m and w:
            ab.check(struct.unpack_from("<I", w.group(0), 2)[0] == 0xE4, "%s: the manager is busy" % ver)
            mgr = rel(d + m.start() + 3)
            born = [lo + x.start() for lo, hi in ab.exec_sections(img) for x in BORN.finditer(img[lo:min(hi, len(img))])]
            ab.check(any(rel(x + 14) == mgr for x in born), "%s: the manager of 7D39E8" % ver)
        call = [lo + x.start() for lo, hi in ab.exec_sections(img) for x in rx(HOLD["pattern"]).finditer(img[lo:min(hi, len(img))])]
        if ab.check(len(call) == 1, "%s: the time to hold is asked at %d places" % (ver, len(call))):
            f = rel(call[0] + HOLD["offset"] + HOLD["disp_off"])
            code = bytes(img[f:f + 0x40])
            far = bytes(img[f + 14 + struct.unpack_from("<i", code, 10)[0]:][:0x20]) if code[8:10] == b"\x0f\x85" else code[10:]  # types 1 and 2: 3.00 has them far away
            ab.check(code.startswith(bytes.fromhex("8B91B000000085D2")), "%s: its first bytes" % ver)
            ab.check(bytes.fromhex("B80F000000C3") in code, "%s: 15 for a thing on the ground" % ver)
            ab.check(re.match(rx("83 EA 01 74").pattern + b"." + rx("83 FA 01").pattern + b"(?:\x75.|\x0f\x85....)" + rx("8D 42 4A C3 B8 78 00 00 00 C3").pattern, far, re.S) is not None,
                     "%s: 120 for type 1, 75 for type 2" % ver)
        done += 1
        print("  %s: at %X" % (ver, a))
    print("trips_gate_patterns_test: %s (%d dumps)" % ("FAILED" if ab.bad else "ok", done))
    return 1 if ab.bad else 0


if __name__ == "__main__":
    sys.exit(main())
