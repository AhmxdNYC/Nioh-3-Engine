r"""test_anybuild_menu_sites.py - #anybuild (anyb/ui): the mod menu's engine features (menu.cpp AnyBuildCheck -> g_anyb) find
and verify their game code on BOTH DLC2 dumps, so they run on 3.00.01 as well as 3.00.02:

  * every rvas.json address the menu's gates name (freeze.h, present.h, hooks.h, titlegate.h / titlegate_core.h and the
    overlay readouts osd::kAnyBuildOsd) resolves by its unique pattern (uniqueness + displacement-only wildcards of those
    patterns: tests/test_anybuild_sites.py);
  * the byte checks the menu runs before it calls / reads game code pass at the pattern-found places, the way the menu runs
    them: the game-menu getters 5A37D4 / D63C0 and the control-off wrap 23AB184 (src/menu/engine_stopflags.h, ripsig: every
    byte but the disp32, which must point at the rvas.json global 45C84A8 / 45BBD58 resp. into .data), and the input-block
    probe (src/menu/present.h: SetInputBlock head + tail with its rel32 into .data, InputBlockAdd, the key gate's DLC2 bytes);
  * the XInputGetState IAT slot (rvas.json 38E2C50) is XINPUT1_4 ordinal 2 on both builds.

    py -I tests/test_anybuild_menu_sites.py [DUMP_30002] [DUMP_30001]

Raw offset == RVA in the dumps (mapped read-only, one at a time). Skips (exit 0) without the dumps.
"""
import pathlib
import re
import struct
import sys

HERE = pathlib.Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import test_anybuild_boot_patterns as bp  # noqa: E402  (helpers only: main() runs under __main__)

MOD = HERE.parent
STOP = (MOD / "src" / "menu" / "engine_stopflags.h").read_text(encoding="utf-8")
PRESENT = (MOD / "src" / "menu" / "present.h").read_text(encoding="utf-8")
MENU = (MOD / "src" / "menu.cpp").read_text(encoding="utf-8-sig")
OSD_H = (MOD.parent / "overlay" / "osd.h").read_text(encoding="utf-8")
DUMPS = bp.DUMPS


def arr(src, name):
    m = re.search(r"\b%s\[\]\s*=\s*\{([^}]*)\}" % name, src)
    assert m, name
    return bytes(int(x, 16) for x in re.findall(r"0x([0-9A-Fa-f]{1,2})\b", m.group(1)))


def const(src, name):
    m = re.search(r"\b%s\s*=\s*(0x[0-9A-Fa-f]+|\d+)" % name, src)
    assert m, name
    return int(m.group(1), 0)


def data_section(img):
    e = struct.unpack_from("<I", img, 0x3C)[0]
    nsec = struct.unpack_from("<H", img, e + 6)[0]
    sh = e + 24 + struct.unpack_from("<H", img, e + 20)[0]
    for i in range(nsec):
        if bytes(img[sh + i * 40:sh + i * 40 + 8]).rstrip(b"\0") == b".data":
            vsize, va = struct.unpack_from("<II", img, sh + i * 40 + 8)
            return va, va + vsize
    return 0, 0


def gate_files():
    """the source files of the menu's kAnyBuildMenu* lists and osd.h kAnyBuildOsd"""
    out = []
    for src, rx in ((MENU, r"\bkAnyBuildMenu\w*\s*\[\s*\]\s*=\s*\{([^}]*)\}"), (OSD_H, r"\bkAnyBuildOsd\s*\[\s*\]\s*=\s*\{([^}]*)\}")):
        for m in re.finditer(rx, src):
            out += re.findall(r"\"([^\"]+)\"", m.group(1))
    return out


def rip_sig(img, at, expect, disp):
    """ripsig::Match on the dump: every byte but [disp, disp+4) equal; returns the disp32 target (RVA) or None"""
    cur = bytes(img[at:at + len(expect)])
    if cur[:disp] != expect[:disp] or cur[disp + 4:] != expect[disp + 4:]:
        return None
    return at + disp + 4 + struct.unpack_from("<i", cur, disp)[0]


def main():
    files = gate_files()
    bp.check(set(files) >= {"freeze.h", "present.h", "hooks.h", "titlegate.h", "titlegate_core.h", "osd.cpp", "addresses.h"},
             "menu any-build gates name %s" % files)
    need = sorted({int(e["rva"], 16) for e in bp.RVAS.values() if set(e.get("used_in", [])) & set(files)})
    menuA, menuB = const(STOP, "kRvaMenuA"), const(STOP, "kRvaMenuB")
    ctlWrap, ctlMgr = const(STOP, "kRvaCtlOffWrap"), const(STOP, "kRvaCtlMgrPtr")
    menuAGlobal, xinIat = const(STOP, "kRvaMenuAGlobal"), const(STOP, "kRvaXInputIat")
    setBlk, blkAdd, keyGate = const(PRESENT, "kRvaSetInputBlock"), const(PRESENT, "kRvaInputBlockAdd"), const(PRESENT, "kRvaKeyGate")
    sigA, sigB, sigC = arr(STOP, "kMenuABytes"), arr(STOP, "kMenuBBytes"), arr(STOP, "kCtlOffWrap")
    dA, dB, dC = const(STOP, "kMenuADisp"), const(STOP, "kMenuBDisp"), const(STOP, "kCtlOffDisp")
    head, tail, add = arr(PRESENT, "kSetInputBlockHead"), arr(PRESENT, "kSetInputBlockTail"), arr(PRESENT, "kInputBlockAddBytes")
    kg, kgD = arr(PRESENT, "kKeyGateBytes"), arr(PRESENT, "kKeyGateBytesDlc2")
    if not all(p.exists() for p in DUMPS.values()):
        print("test_anybuild_menu_sites: SKIP (dumps not found)")
        return 0
    for build, path in DUMPS.items():
        img = bp.map_dump(path)
        try:
            secs = bp.exec_sections(img)
            lo, hi = data_section(img)
            bp.check(lo < hi, "%s: no .data section" % build)
            at = {}
            for r in need:
                e = bp.RVAS[r]
                if e["kind"] == "iat":
                    continue
                a, n = bp.resolve_rva(img, secs, r)
                if bp.check(a is not None, "%s: rvas.json %X (%s) not found (%d hits)" % (build, r, ", ".join(e.get("used_in", [])), n)):
                    at[r] = a
            for r in (menuA, menuB, ctlWrap, ctlMgr, menuAGlobal, setBlk, blkAdd, keyGate):
                if r not in at:
                    a, _ = bp.resolve_rva(img, secs, r)
                    if bp.check(a is not None, "%s: menu address %X not found" % (build, r)):
                        at[r] = a
            if not all(r in at for r in (menuA, menuB, ctlWrap, ctlMgr, menuAGlobal, setBlk, blkAdd, keyGate)):
                continue
            t = rip_sig(img, at[menuA], sigA, dA)
            bp.check(t is not None and t == at[menuAGlobal], "%s: game menu getter 5A37D4 signature / global (%s vs %X)" % (
                build, "%X" % t if t is not None else "bytes differ", at[menuAGlobal]))
            t = rip_sig(img, at[menuB], sigB, dB)
            bp.check(t is not None and lo <= t < hi, "%s: game menu getter D63C0 signature / .data target" % build)
            t = rip_sig(img, at[ctlWrap], sigC, dC)
            bp.check(t is not None and t == at[ctlMgr], "%s: control-off wrap 23AB184 signature / manager global" % build)
            s = at[setBlk]
            ok = bytes(img[s:s + len(head)]) == head and bytes(img[s + 12:s + 12 + len(tail)]) == tail
            tgt = s + 12 + struct.unpack_from("<i", img, s + 8)[0]
            bp.check(ok and lo <= tgt < hi, "%s: SetInputBlock 3AA368 head / tail bytes or input manager global" % build)
            bp.check(bytes(img[at[blkAdd]:at[blkAdd] + len(add)]) == add, "%s: InputBlockAdd 9EA884 bytes" % build)
            g = bytes(img[at[keyGate]:at[keyGate] + len(kg)])
            bp.check(g in (kg, kgD), "%s: key gate 438617 bytes" % build)
            # XInputGetState: the import the menu's walk finds is also the rvas.json iat entry
            want = bp.RVAS[xinIat]["iat"].lower()
            found = None
            e = struct.unpack_from("<I", img, 0x3C)[0]
            imp = struct.unpack_from("<I", img, e + 24 + 120)[0]
            while imp:
                oft, _, _, name, ft = struct.unpack_from("<IIIII", img, imp)
                if not name:
                    break
                dll = bytes(img[name:name + 64]).split(b"\0")[0].decode().lower()
                if dll.startswith("xinput"):
                    k = 0
                    while True:
                        v = struct.unpack_from("<Q", img, (oft or ft) + 8 * k)[0]
                        if not v:
                            break
                        if (v >> 63 and v & 0xFFFF == 2) or (not v >> 63 and bytes(img[(v & 0xFFFFFFFF) + 2:(v & 0xFFFFFFFF) + 17]) == b"XInputGetState\0"):
                            found = ft + 8 * k
                        k += 1
                imp += 20
            bp.check(found is not None and (bp.iat_name(img, found) or "").lower() == want,
                     "%s: XInputGetState slot (%s) is not %s" % (build, found, want))
            print("  %s: %d menu addresses found; menu / control-off / input-block byte checks pass; XInput slot %X" % (
                build, len(at), found or 0))
        finally:
            img.close()
    return 0


if __name__ == "__main__":
    main()
    print("test_anybuild_menu_sites: %s" % ("ALL OK" if not bp.bad else "%d FAILURE(S)" % bp.bad))
    sys.exit(1 if bp.bad else 0)
