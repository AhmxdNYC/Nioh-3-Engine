r"""test_anybuild_menu_sites.py - #anybuild (anyb/ui): the mod menu's engine features (menu.cpp AnyBuildCheck -> g_anyb) find
and verify their game code on BOTH DLC2 dumps, so they run on 3.00.01 as well as 3.00.02:

  * every rvas.json address the menu's gates name (freeze.h, hooks.h, titlegate.h / titlegate_core.h and the
    overlay readouts osd::kAnyBuildOsd) resolves by its unique pattern (uniqueness + displacement-only wildcards of those
    patterns: tests/test_anybuild_sites.py);
  * the XInputGetState IAT slot (rvas.json 38E2C50) is XINPUT1_4 ordinal 2 on both builds.

    py -I tests/test_anybuild_menu_sites.py [DUMP_30002] [DUMP_30001]

The game menu / pause / control-off / input-block signals are the GameState tool's (mod/tools/gamestate/tests).
Raw offset == RVA in the dumps (mapped read-only, one at a time). Skips (exit 0) without the dumps.
"""
import json
import pathlib
import re
import struct
import sys

HERE = pathlib.Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import menu_src  # noqa: E402
import test_anybuild_boot_patterns as bp  # noqa: E402  (helpers only: main() runs under __main__)

MOD = HERE.parent
bp.RVAS.update({int(e["rva"], 16): e for e in json.loads((menu_src.DIR / "rvas.json").read_text(encoding="utf-8"))["rvas"]})  # the menu's own table
STOP = (menu_src.DIR / "menu" / "engine_stopflags.h").read_text(encoding="utf-8")
MENU = (menu_src.DIR / "menu.cpp").read_text(encoding="utf-8-sig")
OSD_H = (MOD.parent / "overlay" / "osd.h").read_text(encoding="utf-8")
FG_H = (HERE.parent / "src/ef_fgstate.h").read_text(encoding="utf-8")
DUMPS = bp.DUMPS


def const(src, name):
    m = re.search(r"\b%s\s*=\s*(0x[0-9A-Fa-f]+|\d+)" % name, src)
    assert m, name
    return int(m.group(1), 0)


def gate_files():
    """the source files of the menu's kAnyBuildMenu* lists, osd.h kAnyBuildOsd and ef_fgstate.h kSites"""
    out = []
    for src, rx in ((MENU, r"\bkAnyBuildMenu\w*\s*\[\s*\]\s*=\s*\{([^}]*)\}"), (OSD_H, r"\bkAnyBuildOsd\s*\[\s*\]\s*=\s*\{([^}]*)\}"),
                    (FG_H, r"\bkSites\s*\[\s*\]\s*=\s*\{([^}]*)\}")):
        for m in re.finditer(rx, src):
            out += re.findall(r"\"([^\"]+)\"", m.group(1))
    return out


def main():
    files = gate_files()
    bp.check(set(files) >= {"freeze.h", "hooks.h", "titlegate.h", "titlegate_core.h", "osd.cpp", "addresses.h"},
             "menu any-build gates name %s" % files)
    need = sorted({int(e["rva"], 16) for e in bp.RVAS.values() if set(e.get("used_in", [])) & set(files)})
    xinIat = const(STOP, "kRvaXInputIat")
    if not all(p.exists() for p in DUMPS.values()):
        print("test_anybuild_menu_sites: SKIP (dumps not found)")
        return 0
    for build, path in DUMPS.items():
        img = bp.map_dump(path)
        try:
            secs = bp.exec_sections(img)
            at = {}
            for r in need:
                e = bp.RVAS[r]
                if e["kind"] == "iat":
                    continue
                a, n = bp.resolve_rva(img, secs, r)
                if bp.check(a is not None, "%s: rvas.json %X (%s) not found (%d hits)" % (build, r, ", ".join(e.get("used_in", [])), n)):
                    at[r] = a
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
            print("  %s: %d menu addresses found; XInput slot %X" % (
                build, len(at), found or 0))
        finally:
            img.close()
    return 0


if __name__ == "__main__":
    main()
    print("test_anybuild_menu_sites: %s" % ("ALL OK" if not bp.bad else "%d FAILURE(S)" % bp.bad))
    sys.exit(1 if bp.bad else 0)
