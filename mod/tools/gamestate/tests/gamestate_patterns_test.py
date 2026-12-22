r"""gamestate_patterns_test.py - #anybuild proof for the GameState tool (mod/tools/gamestate/gamestate_sites.h).

On the dumps of 3.00.02, 3.00.01 and 2.02 (the ones tools/anybuild_patterns.py uses):
  1. every pattern matches exactly once in the executable sections (the key gate: exactly one of its two register forms);
  2. every ?? is a displacement or a branch target (disassembly, needs capstone);
  3. the code says where the data is: the offsets read out of it are the known ones, and the two control-off loaders, the input
     block setter and its list function agree with each other;
  4. the menu and the tool read the same things: each resolved address equals the one Engine Fix's rvas.json gives (3.00.x).
Also checks that the tool has no game address of its own. Skips (exit 0) without the dumps.

    py -I mod/tools/gamestate/tests/gamestate_patterns_test.py
"""
import json
import pathlib
import re
import struct
import sys

ROOT = pathlib.Path(__file__).resolve().parents[4]
sys.path.insert(0, str(ROOT / "tools"))
import anybuild_patterns as ab  # noqa: E402

TOOL = ROOT / "mod/tools/gamestate"
SITES = dict(re.findall(r'\{"(\w+)", "([0-9A-F? ]+)"\}', (TOOL / "gamestate_sites.h").read_text(encoding="utf-8")))
NAMES = ["main", "stop", "frame", "menu_a", "menu_b", "control", "control2", "block_set", "block_add", "block_gate", "block_gate_old"]
LAYOUT = {"3.00.02": (0x590, 0x618), "3.00.01": (0x590, 0x618), "2.02": (0x588, 0x610)}
# our name -> the entry of Engine Fix's rvas.json that reads the same thing today (key = its 2.02 address)
EF = {"menu_a": 0x5A37D4, "menu_b": 0xD63C0, "block_set": 0x3AA368, "block_add": 0x9EA884, "block_gate": 0x438617, "control2": 0x23AB184,
      "->main": 0x4759910, "->control": 0x45BBD58, "->menu_a": 0x45C84A8}
check = ab.check


def main():
    check(list(SITES) == NAMES, "gamestate_sites.h table changed: %s" % list(SITES))
    src = "".join(re.sub(r"//[^\n]*", "", (TOOL / f).read_text(encoding="utf-8")) for f in ("gamestate.c", "gamestate_calc.h", "gamestate_sites.h"))
    big = [x for x in re.findall(r"\b0x([0-9A-Fa-f]{5,8})\b", src) if int(x, 16) not in (0x10000, 0xFFFFFFFF, 0x7FFFFFFF)]
    check(not big, "a game address in the tool: %s" % big)
    try:
        import capstone
        cs = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_64)
        cs.detail = True
    except ImportError:
        cs = None
        print("  capstone missing, wildcard check skipped")
    ef = {e["rva"]: e for e in ab.rvas_entries(ROOT / "mod/Nioh3EngineFix/rvas.json")}
    for ver, path in list(ab.DUMPS.items()) + [("2.02", ab.V202)]:
        if not path.exists():
            print("  %s: dump not found - SKIP" % ver)
            continue
        img = ab.map_dump(path)
        secs = ab.exec_sections(img)
        at = {}
        for n, pat in SITES.items():
            h = ab.scan(img, secs, pat)
            if n.startswith("block_gate"):
                check(len(h) <= 1, "%s: %s matches more than once" % (ver, n))
            elif not check(len(h) == 1, "%s: %s matches %d times" % (ver, n, len(h))):
                continue
            if h:
                at[n] = h[0]
                if cs:
                    w = ab.wildcard_fields(img, h[0], pat.split(), cs)
                    check(w is None, "%s: %s byte +%s is a wildcard outside a displacement" % (ver, n, w))
        check(("block_gate" in at) != ("block_gate_old" in at), "%s: the key gate has one of its two forms" % ver)
        if len(at) != len(NAMES) - 1:
            continue

        def i32(a):
            return struct.unpack_from("<i", img, a)[0]

        def rip(n, disp, size):
            return at[n] + size + i32(at[n] + disp)
        b4, sc, b3, sc2, frame = (i32(at["stop"] + 2), i32(at["stop"] + 11), i32(at["stop"] + 21), i32(at["stop"] + 30), i32(at["frame"] + 3))
        check(b4 == b3 + 1 and sc == sc2 and (b3 - 3, frame) == LAYOUT[ver], "%s: layout %X / %X" % (ver, b3 - 3, frame))
        at["->main"], at["->control"], at["->menu_a"] = rip("main", 3, 7), rip("control", 3, 7), rip("menu_a", 9, 13)
        check(rip("control2", 3, 7) == at["->control"], "%s: the two control-off loaders differ" % ver)
        check(rip("block_set", 22, 26) == at["block_add"], "%s: SetInputBlock does not jump to the list function" % ver)
        if ver != "2.02":
            for n, rva in EF.items():
                got = ab.resolve(img, secs, {}, ef[rva])[0]
                check(got == at[n], "%s: %s is %X, Engine Fix reads %s" % (ver, n, at[n], got and hex(got)))
        print("  %s: %d sites, stop bytes %X, frames %X, main +%X" % (ver, len(NAMES) - 1, b3 - 3, frame, at["->main"]))


main()
print("gamestate patterns: %s" % ("ALL OK" if not ab.bad else "%d FAILURE(S)" % ab.bad))
sys.exit(1 if ab.bad else 0)
