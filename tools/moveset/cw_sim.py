#!/usr/bin/env python3
r"""cw_sim.py - simulate every byte check of Nioh3Training custom_weapon_game.h (Custom weapon M1 + M2a) on decrypted game dumps.

Grva() as the runtime does it: the v2.02 build (TimeDateStamp 0x6AA7C106) uses the RVA as written (and the pattern must sit there);
any other build resolves each rvas.json pattern (exactly one hit in the executable sections, else 0 = feature off). Then the checks of
CwTextWhy, CwBuildReady and CwM2VerifyWhy (plus the EwVerifyWhy / EwDupVerifyWhy / MsVerifyWhy outputs they use) run on the dump bytes,
and the entry hooks are written into a copy of the image to show that the hook-aware checks (EwBytesH) still pass and the plain ones
would not. Live-data checks (text ids give "", katana form row, pack 1F0 unused, ctx != 0) need the game and are only listed.

    py tools/moveset/cw_sim.py mod/Nioh3Training/rvas.json <v2.02 dump> <DLC2 dump>      (needs pefile)
"""
import json
import re
import struct
import sys

import pefile

KNOWN_STAMP = 0x6AA7C106


def run(rvas, path):
    pe = pefile.PE(path, fast_load=True)
    M = bytearray(open(path, "rb").read())
    SOI = pe.OPTIONAL_HEADER.SizeOfImage
    ex = [(s.VirtualAddress, s.Misc_VirtualSize) for s in pe.sections if s.Characteristics & 0x20000000]
    known = pe.FILE_HEADER.TimeDateStamp == KNOWN_STAMP
    defs = {int(e["rva"], 16): e for e in rvas}
    rx = lambda p: re.compile(b"".join(b"." if t == "??" else re.escape(bytes([int(t, 16)])) for t in p.split()), re.S)
    cache = {}

    def By(a, p, mem=None):
        mem = mem if mem is not None else M
        if not a:
            return False
        return all(t == "??" or mem[a + i] == int(t, 16) for i, t in enumerate(p.split()))

    def Grva(r):
        if r in cache:
            return cache[r]
        e = defs.get(r)
        res = 0
        if e and e["kind"] == "code":
            if known:
                res = r if By(r - e.get("offset", 0), e["pattern"]) else 0
            else:
                hits = []
                for va, n in ex:
                    for m in rx(e["pattern"]).finditer(M, va, va + n):
                        hits.append(m.start())
                        if len(hits) > 1:
                            break
                res = hits[0] + e.get("offset", 0) if len(hits) == 1 else 0
        elif e and e["kind"] == "global":
            res = r if known else -1  # not needed by these checks
        cache[r] = res
        return res

    Rel = lambda a, d, l: a + l + struct.unpack_from("<i", M, a + d)[0]
    In = lambda a: 0x1000 < a < SOI
    out = {}
    # prerequisites (EwVerifyWhy / EwDupVerifyWhy / MsVerifyWhy outputs)
    eq = Grva(0x215BE10)
    core = Rel(eq + 0x2D, 1, 5)
    assert By(core + 0x63, "48 8B 0D ?? ?? ?? ?? 48 8B 49 68 E8"), "equip core"
    gDb, fnRow = Rel(core + 0x63, 3, 7), Rel(core + 0x6E, 1, 5)
    fm = Grva(0x74C1DC)
    sf = Rel(fm + 0xDC, 1, 5)
    pl = Rel(sf + 0x38, 1, 5)
    gPacks = Rel(pl + 0xA6, 3, 7)
    key = Grva(0x11793D0)
    ser = Grva(0x54CD6A)
    assert ser and By(ser, "48 8B 0D ?? ?? ?? ?? 48 8B 5C 24 30 48 8B 6C 24 38 48 8B 74 24 40 48 8B 11 48 8B 4A 08 48 8D 41 01 48 89 42 08 48 8B C7 48 89 4F 28"), "serial site"
    out["prereq"] = "db %X row %X 74C1DC %X 74C608 %X packs %X key %X serial %X" % (gDb, fnRow, fm, pl, gPacks, key, ser)

    def text():
        s = Grva(0x5A4B04)
        if not By(s, "44 8B C1 48 8B 0D ?? ?? ?? ?? 8B 91 ?? ?? 00 00 E9 ?? ?? ?? ??"):
            return "TextGetById 5A4B04 bytes differ"
        mg, fn, off = Rel(s + 3, 3, 7), Rel(s + 16, 1, 5), struct.unpack_from("<I", M, s + 12)[0]
        if not In(mg) or not In(fn) or off < 0x100 or off > 0x10000:
            return "not in image"
        return "ok: site %X textMgr [%X] lang +0x%X lookup %X" % (s, mg, off, fn)

    def build():
        b = Grva(0x54CCD0)
        if not By(b, "48 89 5C 24 08 48 89 6C 24 10 48 89 74 24 18 57 48 83 EC 20 33 ED C7 41 0E 00 40 00 00 48 89 29 48 8B F9"):
            return "prologue differs"
        if not By(b + 0x5C, "48 8B 0D ?? ?? ?? ?? 0F B7 D3 66 89 1F 66 89 5F 02 48 8B 49 68 E8"):
            return "item row read differs"
        if Rel(b + 0x5C, 3, 7) != gDb or Rel(b + 0x71, 1, 5) != fnRow:
            return "another item table"
        if b + 0x9A != ser:
            return "serial site not at +0x9A"
        return "ok: build %X (+0x9A = serial site %X)" % (b, ser)

    hooks = {}

    def m2():
        st, p = Grva(0x2944862), Grva(0x1C32773)
        if not By(st, "8B 91 B8 02 00 00 48 8B 0D ?? ?? ?? ?? 48 8B 89 90 01 00 00 E8 ?? ?? ?? ?? 45 33 F6 48 8B D8 48 85 C0 0F 84"):
            return "pack Start bytes differ"
        if not By(p, "66 39 30 7D 2C E8 ?? ?? ?? ?? 41 0F B7 10 48 B9 00 00 00 00 06 00 00 00 48 03 D1 4C 8B C0 48 8B 0D ?? ?? ?? ?? E8 ?? ?? ?? ?? 4C 8B 0D ?? ?? ?? ?? 49 8B 81 90 01 00 00"):
            return "pack preload bytes differ"
        dm, f95 = Rel(st + 6, 3, 7), Rel(st + 0x14, 1, 5)
        if dm != gDb:
            return "Start DataMgr %X != item db %X" % (dm, gDb)
        if not In(f95) or not By(f95, "40 53 48 83 EC 20 48 8B D9 48 8B 49 20 E8 ?? ?? ?? ?? 48 8B 13 3B 42 04 73 13 8B C0 48 6B C8 1C 48 8D 42 08 48 03 C1 48 83 C4 20 5B C3"):
            return "95ED60 differs"
        ctx, acq = Rel(p + 5, 1, 5), Rel(p + 0x25, 1, 5)
        if Rel(p + 0x1E, 3, 7) != gPacks or Rel(p + 0x2A, 3, 7) != dm:
            return "preload: another object manager / DataMgr"
        if not In(ctx) or not By(ctx, "48 8B 05 ?? ?? ?? ?? 48 85 C0 74 08 48 8B 80 ?? ?? ?? ?? C3 C3"):
            return "ctx getter differs"
        if not In(acq) or not By(acq, "48 89 5C 24 18 48 89 54 24 10 56 57 41 56 48 83 EC 30 48 8B F1 49 8B D8"):
            return "acquire differs"
        mp = Rel(key + 4, 1, 5)
        if not In(mp) or not By(mp, "40 55 41 54 41 56 48 8D 6C 24 D0 48 81 EC 30 01 00 00 48 8B 05"):
            return "11793F0 entry differs"
        if not By(fm, "48 89 5C 24 08 48 89 6C 24 10 48 89 74 24 18 57"):
            return "74C1DC entry differs"
        hooks.update({f95: 13, mp: 18, fm: 15, Grva(0x5A4B04): 12})
        return "ok: H1 95ED60=%X H2 74C1DC=%X H3 11793F0=%X ctx %X (arena +0x%X) acquire %X DataMgr %X ObjMgr %X" % (
            f95, fm, mp, ctx, struct.unpack_from("<I", M, ctx + 15)[0], acq, dm, gPacks)

    out["text 5A4B04"] = text()
    out["build 54CCD0"] = build()
    out["M2a"] = m2()
    # hooks written into a copy: the plain checks fail, the hook-aware view (saved first bytes) passes
    H = bytearray(M)
    orig = {a: bytes(M[a:a + n]) for a, n in hooks.items()}
    for a, n in hooks.items():
        H[a:a + 12] = b"\x48\xB8" + struct.pack("<Q", 0x7FF0DEADBEEF) + b"\xFF\xE0"
        H[a + 12:a + n] = b"\x90" * (n - 12)

    def ByH(a, p):
        view = bytearray(H[a:a + 64])
        if a in orig:
            view[:len(orig[a])] = orig[a]
        return all(t == "??" or view[i] == int(t, 16) for i, t in enumerate(p.split()))
    chk = [("MsVerifyWhy 74C1DC prologue", fm, "48 89 5C 24 08 48 89 6C 24 10 48 89 74 24 18 57 48 83 EC 20 4C 8B 81 E0 00 00 00 33 ED 48 8B D9"),
           ("MsVerifyWhy 11793D0 target", Rel(key + 4, 1, 5), "40 55 41 54 41 56 48 8D 6C 24 D0 48 81 EC 30 01 00 00"),
           ("EwSwapNow 74C1DC", fm, "48 89 5C 24 08 48 89 6C 24 10 48 89 74 24 18 57 48 83 EC 20 4C 8B 81 E0")]
    out["after hooks"] = "; ".join("%s: plain %s, hook-aware %s" % (n, "pass" if By(a, p, H) else "FAIL", "pass" if ByH(a, p) else "FAIL") for n, a, p in chk)
    # instruction boundaries of the copied entry bytes (the trampolines run them elsewhere: no rip-relative, whole instructions)
    try:
        import capstone
        md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_64)
        bnd = []
        for a, n in hooks.items():
            if n == 12:
                continue  # 5A4B04: no trampoline (the detour does what the entry did)
            ends, riprel = [], False
            for i in md.disasm(bytes(M[a:a + 32]), a):
                ends.append(i.address + i.size - a)
                riprel |= "rip" in i.op_str and i.address - a < n
                if ends[-1] >= n:
                    break
            bnd.append("%X:%d %s" % (a, n, "ok" if n in ends and not riprel else "BAD"))
        out["trampoline copies"] = ", ".join(bnd)
    except ImportError:
        pass
    return ("v2.02 (known build)" if known else "other build (patterns)"), out


def main(argv):
    rv = json.load(open(argv[1], encoding="utf-8"))["rvas"]
    bad = 0
    for p in argv[2:]:
        kind, out = run(rv, p)
        print("==", p, "-", kind)
        for k, v in out.items():
            print("  %-18s %s" % (k, v))
            bad += ("ok" not in v and k not in ("prereq", "after hooks", "trampoline copies")) or "FAIL: hook-aware" in v or "hook-aware FAIL" in v or "BAD" in v
    print("live-only (in the game): text ids %X / %X give \"\"; katana form row (pack 184) clone; pack 1F0 has no row and no object; ctx != 0" % (0x17FFFF0, 0x17FFFF1))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
