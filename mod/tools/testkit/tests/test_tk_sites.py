r"""test_tk_sites.py - TestKit's game addresses on the dumps of 3.00.02, 3.00.01 and 2.02 (the ones tools/anybuild_patterns.py uses).

    py -I tests/test_tk_sites.py

1. Every pattern of rvas.json matches exactly once (3.00.x; the full proof with disassembly is suite anybuild:tools/testkit:patterns).
2. The three save-write calls and the pad-active call go to the functions the code expects.
3. The function heads tour.cpp checks before it calls anything are there.
4. "Is this mission cleared" is the function the game's own SetMissionClearFlag asks: record byte +38h, bit 0, 30 and more callers. A
   look-alike with the same start returns byte +21h (a menu value, 2 callers). On 2.02 it is that function or none, never the look-alike.
5. The game imports the file functions the tour's save guard replaces, and XInputGetState, by a name the code looks up.
6. The sources name no other mod and look up no other module's DLL.
Skips 1-5 (exit 0) without the dumps. Must end ALL PASSED.
"""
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
ENTS = {e["rva"]: e for e in ab.rvas_entries(ROOT / "rvas.json")}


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


def cleared(ver, img, secs, at, strict):
    """the one function called by SetMissionClearFlag that returns record +38h bit 0 (movsxd rcx,eax; mov al,[rcx+rdx+38h]; and al,1)"""
    def callee(a):
        return a + 5 + struct.unpack_from("<i", img, a + 1)[0] if img[a] == 0xE8 else -1
    hit = ab.scan(img, secs, SET_CLEAR) if strict else [SET_CLEAR_202]
    if not check(len(hit) == 1, "%s: SetMissionClearFlag: pattern hits %d" % (ver, len(hit))):
        return
    asked = {c for a in range(hit[0], hit[0] + 0x80) if any(lo <= (c := callee(a)) < hi for lo, hi in secs)}
    real = [c for c in asked if b"\x48\x63\xC8\x8A\x44\x11\x38\x24\x01" in img[c:c + 0xA0]]
    if not check(len(real) == 1, "%s: SetMissionClearFlag asks %d functions that return record +38h bit 0, not 1" % (ver, len(real))):
        return
    n = sum(1 for lo, hi in secs for m in re.finditer(b"\xE8", img[lo:hi - 4]) if callee(lo + m.start()) == real[0])
    check(n >= 30, "%s: the mission-cleared function %X has only %d callers" % (ver, real[0], n))
    got = at[const(tour, "kMissionCleared")]
    check(got == real[0] or (got is None and not strict), "%s: kMissionCleared is %s, the game asks %X" % (ver, got and "%X" % got, real[0]))
    print("  %s: mission cleared = %X, %d callers%s" % (ver, real[0], n, "" if got else "; not found by TestKit (the tour refuses versions before 3.00.01)"))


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


def dump(ver, path, strict):
    img = ab.map_dump(path)
    try:
        secs = ab.exec_sections(img)
        at = {}
        for r, e in ENTS.items():
            at[r], _, why = ab.resolve(img, secs, {}, e)
            if strict:
                check(at[r] is not None, "%s: %X: %s" % (ver, r, why))
        ok = 0
        for site, callee in ((const(tour, "kSb1Site"), const(tour, "kSb1Callee")), (const(tour, "kSb2Site"), const(tour, "kSbBackupCallee")),
                             (const(tour, "kSb3Site"), const(tour, "kSbBackupCallee")),
                             (const(vpad, "kRvaPadActiveCall"), const(vpad, "kRvaIsActive"))):
            s, c = at[site], at[callee]
            good = s is not None and c is not None and img[s] == 0xE8 and s + 5 + struct.unpack_from("<i", img, s + 1)[0] == c
            ok += good
            check(good or not strict, "%s: the call at %X does not go to %X" % (ver, site, callee))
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
            check(good or not strict, "%s: the head of %X differs" % (ver, fn))
        cleared(ver, img, secs, at, strict)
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
    mods = {p.parent.name.replace("Nioh3", "") for p in (REPO / "mod").glob("*/manifest*.ini")} | {"EngineFix", "Training", "BossRematch"}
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
            dump(v, p, True)
        if ab.V202.exists():
            dump("2.02 (report only)", ab.V202, False)
    else:
        print("  dumps: SKIP (not on this PC)")
    print("TK SITES: %d FAILED" % ab.bad if ab.bad else "TK SITES: ALL PASSED")
    sys.exit(bool(ab.bad))
