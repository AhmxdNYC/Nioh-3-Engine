r"""test_tk_sites.py - TestKit's game addresses on the dumps of 3.00.02, 3.00.01 and 2.02 (the ones tools/anybuild_patterns.py uses).

    py -I tests/test_tk_sites.py

1. Every address is found, on each version by its own pattern (the full proof with disassembly is suite anybuild:tools/testkit:patterns).
2. The three save-write calls and the pad-active call go to the functions the code expects.
3. The function heads tour.cpp checks before it calls anything are there.
4. "Is this mission cleared" is the function the game's own SetMissionClearFlag asks: record byte +38h, bit 0, 30 and more callers. A
   look-alike with the same start returns byte +21h (a menu value, 2 callers).
5. The game imports the file functions the tour's save guard replaces, and XInputGetState, by a name the code looks up.
6. The fields whose place differs before 3.00.01 (kFields): on 2.02 the game's instruction has the number the code uses there, on 3.00.x
   the number the code uses on 3.00.x. The fields the code takes at one place on every version are read there by 2.02 too.
7. The save block is complete on 2.02: one caller of the save writer, two of the backup writer, all three redirected; the writers take and
   return what the thunks do; and the old backup is deleted before the skipped write, so the guard on DeleteFileW has to be in (tour.cpp).
8. The sources name no other mod and look up no other module's DLL.
Skips 1-7 (exit 0) without the dumps. Must end ALL PASSED.
"""
import json
import pathlib
import re
import struct
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
REPO = ROOT.parents[2]
sys.path.insert(0, str(REPO / "tools"))
import anybuild_patterns as ab  # noqa: E402

check = ab.check
tour = (ROOT / "tour.cpp").read_text(encoding="utf-8")
vpad = (ROOT / "vpad.cpp").read_text(encoding="utf-8")
ENTS = {int(e["rva"], 16): e for e in json.loads((ROOT / "rvas.json").read_text(encoding="utf-8"))["rvas"]}


def const(src, name):
    m = re.search(r"\b%s = (0x[0-9A-Fa-f]+)" % name, src)
    if not m:
        sys.exit("constant %s not found" % name)
    return int(m.group(1), 16)


def heads():
    """tour.cpp kHeads: (rva, [bytes, alternate bytes], rip offset or -1, global or 0)"""
    body = tour.split("const HeadCheck kHeads[] = {")[1].split("\n};")[0]
    rx = r"\{(k\w+), (\d+), \{([^}]*)\}, (-?\d+), (\w+), +(\d+), \{([^}]*)\}\}"
    out = []
    for fn, n, b, rip, glob, nalt, alt in re.findall(rx, re.sub(r"\n\s+", " ", body)):
        want = [bytes(int(x, 16) for x in s.split(",")) for s in (b, alt) if s.strip()]
        check(len(want[0]) == int(n) and (len(want) == 2) == (int(nalt) > 0), "head of %s: length" % fn)
        out.append((const(tour, fn), want, int(rip), 0 if glob == "0" else const(tour, glob)))
    return out


SET_CLEAR = "48 8B C4 48 89 58 08 48 89 68 10 48 89 70 18 48 89 78 20 41 54 41 56 41 57 48 81 EC B0 00 00 00 8B F9 8B D1 48 8B 0D"  # 3.00.x
SET_CLEAR_202 = 0x1C1DB88


def cleared(ver, img, secs, at):
    """the one function called by SetMissionClearFlag that returns record +38h bit 0 (movsxd rcx,eax; mov al,[rcx+rdx+38h]; and al,1)"""
    def callee(a):
        return a + 5 + struct.unpack_from("<i", img, a + 1)[0] if img[a] == 0xE8 else -1
    hit = [SET_CLEAR_202] if ver == "2.02" else ab.scan(img, secs, SET_CLEAR)
    if not check(len(hit) == 1, "%s: SetMissionClearFlag: pattern hits %d" % (ver, len(hit))):
        return
    asked = {c for a in range(hit[0], hit[0] + 0x80) if any(lo <= (c := callee(a)) < hi for lo, hi in secs)}
    real = [c for c in asked if b"\x48\x63\xC8\x8A\x44\x11\x38\x24\x01" in img[c:c + 0xA0]]
    if not check(len(real) == 1, "%s: SetMissionClearFlag asks %d functions that return record +38h bit 0, not 1" % (ver, len(real))):
        return
    n = sum(1 for lo, hi in secs for m in re.finditer(b"\xE8", img[lo:hi - 4]) if callee(lo + m.start()) == real[0])
    check(n >= 30, "%s: the mission-cleared function %X has only %d callers" % (ver, real[0], n))
    got = at[const(tour, "kMissionCleared")]
    check(got == real[0], "%s: kMissionCleared is %s, the game asks %X" % (ver, got and "%X" % got, real[0]))
    print("  %s: mission cleared = %X, %d callers" % (ver, real[0], n))


# what 3.00.x has where kFields says what 2.02 has: (address, byte) -> number, as tour.cpp / vpad.cpp use it (IsDlc2)
NEWER = {(0x233B73, 3): 0x618, (0x10FD6FE, 0x12): 0x590, (0x10FD6FE, 0x2D): 0x592, (0x436CF8, 0xE): 0x1B3, (0x19CD24, 3): 0x1360,
         (0x3B2223, 2): 0x27B8, (0x550959, 2): 0xD38, (0x223955E, 3): 0x68}
# fields at one place on every version: a 2.02 instruction that uses each (address, its bytes)
SAME_202 = (
    (0x85AA1, "80 B8 DC 01 00 00 00"),          # connected: cmp byte [net+1DCh], 0
    (0x85846, "83 78 34 01"),                   # play mode: cmp dword [mode+34h], 1
    (0x85E56, "8A 51 10"),                      # save slot: [mission state+10h]
    (0xAFB91, "80 79 11 C0"),                   # region: [mission state+11h]
    (0x1C32E78, "8B 51 1C"),                    # mission: [mission state+1Ch]
    (0x405ED7, "F3 0F 10 80 AC 00 00 00 F3 0F 5E 80 B0 00 00 00"),  # Ki +ACh of +B0h
    (0x377B5C, "48 69 C8 98 01 00 00 48 8D 42 08"),  # mission record: table + 8 + index * 198h
    (0x377B96, "4C 8B 51 08"),                     # its map: +8 begin, +10h end
    (0x137DE4, "48 8B 58 18 48 8B 78 20"),      # loaded warp points: +18h begin, +20h end
    (0x137F72, "39 90 60 04 00 00"),            # live: +460h
    (0x137F83, "48 8B 80 18 04 00 00"),         # its table: +418h
    (0x137E64, "4C 8B 49 18"),                  # its map: +18h
)


def fields(ver, img, at):
    """kFields of tour.cpp and vpad.cpp against the instructions they name"""
    text = "".join(s.split("FieldAt kFields[] = {")[1].split("\n};")[0] for s in (tour, vpad))
    rows = {(int(r, 16), int(a, 0)): (int(n), int(w, 16)) for r, a, n, w in re.findall(r"\{(0x\w+), (\w+), (\d), (0x\w+)\}", text)}
    check(rows.keys() == NEWER.keys(), "kFields: fields %s, the test knows %s" % (sorted(rows), sorted(NEWER)))
    for (r, a), (n, old) in rows.items():
        want = old if ver == "2.02" else NEWER[r, a]
        got = int.from_bytes(img[at[r] + a:at[r] + a + n], "little") if at[r] else None
        check(got == want, "%s: the field at %X+%X is %s, the code uses %X" % (ver, r, a, got, want))
    # the code has both numbers of every pair
    src = tour + vpad + (REPO / "mod/shared/gamerva.h").read_text(encoding="utf-8") + (REPO / "mod/shared/gamerva_impl.h").read_text(encoding="utf-8")
    for (r, a), (n, old) in rows.items():
        if n == 4 and old != 0x1338:  # player 0 is (0CDh * 18h) in gamerva.h
            check("0x%X" % old in src and "0x%X" % NEWER[r, a] in src, "the code does not use %X / %X" % (old, NEWER[r, a]))
    if ver == "2.02":
        for a, b in SAME_202:
            b = bytes.fromhex(b)
            check(img[a:a + len(b)] == b, "2.02: the instruction at %X is another one" % a)


def save_block(img, secs, at):
    """2.02: the calls that write the save, all of them"""
    def callers(t):
        return sorted(lo + m.start() for lo, hi in secs for m in re.finditer(b"\xE8(?=(....))", img[lo:hi], re.S)
                      if lo + m.start() + 5 + struct.unpack("<i", m.group(1))[0] == t)
    b1, b2 = at[const(tour, "kSb1Callee")], at[const(tour, "kSbBackupCallee")]
    s1, s2, s3 = (at[const(tour, "kSb%dSite" % i)] for i in (1, 2, 3))
    check(callers(b1) == [s1], "2.02: the save writer has other callers: %s" % callers(b1))
    check(callers(b2) == [s2, s3], "2.02: the backup writer has other callers: %s" % callers(b2))
    # the fifth argument is the error (rsp+20h before the call), al the answer: 1 = written; then neg bl / sbb / not / and 0Ch -> state 0
    check(img[s1 - 18:s1 - 13] == b"\x48\x89\x44\x24\x20" and img[s1 + 12:s1 + 14] == b"\x8A\xD8", "2.02: the save writer's arguments")
    check(b"\xF6\xDB\x1B\xC0\xF7\xD0\x83\xE0\x0C" in img[s1:s1 + 0x60], "2.02: the save writer's answer")
    # both backup calls: "is there one", delete it, then the writer
    for s in (s2, s3):
        near = [s - 80 + m.start() for m in re.finditer(b"\xE8", img[s - 80:s])]
        near = [a + 5 + struct.unpack_from("<i", img, a + 1)[0] for a in near]
        check(any(b"\xFF\x15" in img[t:t + 0x20] and t == 0x1FD98BC for t in near), "2.02: no delete before the backup at %X" % s)
    order = [tour.rindex(x) for x in ('HookImport("DeleteFileW"', "if (hooked != 6)", "Retarget(kSb1Site, s1)", "InterlockedExchange(&g_guardOn, 1)", "    *g_blockOn = 1;\n\n")]
    check(order == sorted(order), "tour.cpp: the save block is switched on before the guard is in")


def imports(img):
    pe = struct.unpack_from("<I", img, 0x3C)[0]
    d = struct.unpack_from("<I", img, pe + 24 + 112 + 8)[0]
    out = set()

    def text(a):
        return img[a:a + 200].split(b"\0")[0].decode("latin1")
    while struct.unpack_from("<I", img, d + 12)[0]:
        names, _, _, dll, _ = struct.unpack_from("<5I", img, d)
        while names and (q := struct.unpack_from("<Q", img, names)[0]):
            out.add((text(dll).lower().split(".")[0], "#%d" % (q & 0xFFFF) if q >> 63 else text(q + 2)))
            names += 8
        d += 20
    return out


def dump(ver, path):
    img = ab.map_dump(path)
    try:
        secs = ab.exec_sections(img)
        at = {}
        for r, e in ENTS.items():
            at[r] = ab.find_row(img, secs, e)
            check(at[r] is not None and (ver != "2.02" or at[r] == r), "%s: %X: found at %s" % (ver, r, at[r] and "%X" % at[r]))
        ok = 0
        for site, callee in ((const(tour, "kSb1Site"), const(tour, "kSb1Callee")), (const(tour, "kSb2Site"), const(tour, "kSbBackupCallee")),
                             (const(tour, "kSb3Site"), const(tour, "kSbBackupCallee")),
                             (const(vpad, "kRvaPadActiveCall"), const(vpad, "kRvaIsActive"))):
            s, c = at[site], at[callee]
            good = s is not None and c is not None and img[s] == 0xE8 and s + 5 + struct.unpack_from("<i", img, s + 1)[0] == c
            ok += good
            check(good, "%s: the call at %X does not go to %X" % (ver, site, callee))
        hs = heads()
        nh = 0
        for fn, want, rip, glob in hs:
            p = at[fn]
            if p is None:
                continue
            mask = set(range(rip, rip + 4)) if rip >= 0 else set()
            good = any(all(i in mask or img[p + i] == b for i, b in enumerate(w)) for w in want)
            if good and glob:
                good = p + rip + 4 + struct.unpack_from("<i", img, p + rip)[0] == at[glob]
            nh += good
            check(good, "%s: the head of %X differs" % (ver, fn))
        cleared(ver, img, secs, at)
        fields(ver, img, at)
        if ver == "2.02":
            save_block(img, secs, at)
        imp = imports(img)
        guard = re.findall(r'HookImport\("(\w+)"', tour)
        absent = [n for n in guard if ("kernel32", n) not in imp]
        check(len(guard) == 6 and not {"CreateFileW", "MoveFileExW"} & set(absent), "%s: save guard %s, not imported: %s" % (ver, guard, absent))
        check(any(dll.startswith("xinput") and n in ("XInputGetState", "#2") for dll, n in imp), "%s: no XInputGetState import" % ver)
        print("  %s: %d/%d addresses, %d/4 calls, %d/%d function heads, %d/6 guarded imports" % (ver, sum(v is not None for v in at.values()), len(at), ok, nh, len(hs), 6 - len(absent)))
    finally:
        img.close()


def names_no_mod():
    # tools TestKit uses through services are declared in manifest.ini; everything else is another mod's business
    mods = {p.parent.name.replace("Nioh3", "") for p in (REPO / "mod").glob("*/manifest*.ini")} | {"EngineFix", "Training"}
    for p in sorted(ROOT.glob("*.cpp")) + sorted(ROOT.glob("*.h")):
        code = re.sub(r"//[^\n]*|/\*.*?\*/", "", p.read_text(encoding="utf-8"), flags=re.S)
        for m in sorted(mods):
            check(not re.search(r"Nioh3%s\b" % re.escape(m), code, re.I), "%s names the mod %s" % (p.name, m))
        for inc in re.findall(r'#include "([^"]+)"', code):
            check("/" not in inc or inc.startswith(("../../shared/", "../../n3engine/src/core_api.h", "../../common/")), "%s includes %s" % (p.name, inc))
    print("  sources: no other mod named or included")


if __name__ == "__main__":
    names_no_mod()
    check(len(heads()) == 7, "tour.cpp kHeads: %d entries read, 7 expected" % len(heads()))
    if all(p.exists() for p in ab.DUMPS.values()):
        for v, p in ab.DUMPS.items():
            dump(v, p)
        if ab.V202.exists():
            dump("2.02", ab.V202)
        ab.check_older(ENTS.values())
    else:
        print("  dumps: SKIP (not on this PC)")
    print("TK SITES: %d FAILED" % ab.bad if ab.bad else "TK SITES: ALL PASSED")
    sys.exit(bool(ab.bad))
