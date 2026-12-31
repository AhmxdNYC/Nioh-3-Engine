r"""present_patterns_test.py - #anybuild proof for what the Present tool reads from the game (mod/tools/present/present_game.h).

On the dumps of 3.00.02, 3.00.01 and 2.02 (the ones tools/anybuild_patterns.py uses): every pattern matches exactly once in the
executable sections, every ?? is a displacement, and the addresses and offsets read out of the code are the ones Engine Fix's rvas.json
and the engine's layout say. Also checks that the tool has no game address of its own. Skips (exit 0) without the dumps.

    py -I mod/tools/present/tests/present_patterns_test.py
"""
import pathlib
import re
import struct
import sys

ROOT = pathlib.Path(__file__).resolve().parents[4]
sys.path.insert(0, str(ROOT / "tools"))
import anybuild_patterns as ab  # noqa: E402

TOOL = ROOT / "mod/tools/present"
SITES = dict(re.findall(r'\{"(\w+)", "([0-9A-F? ]+)", "', (TOOL / "present_game.h").read_text(encoding="utf-8")))
NAMES = ["game", "frames", "gfx", "chain"]
FRAMES = {"3.01.01": 0x618, "3.00.02": 0x618, "3.00.01": 0x618, "2.02": 0x610}  # GameMain + ...: the frame counter
CHAIN = 0x7730  # graphics device + ...: the swapchain the present thread presents
EF = {"game": 0x4759910, "gfx": 0x45BA588}  # the pointers' 2.02 addresses, the keys of rvas.json
check = ab.check


def main():
    check(list(SITES) == NAMES, "present_game.h table changed: %s" % list(SITES))
    src = "".join(re.sub(r"//[^\n]*", "", f.read_text(encoding="utf-8")) for f in sorted(TOOL.glob("*.[ch]")))
    big = [x for x in re.findall(r"\b0x([0-9A-Fa-f]{5,8})\b", src) if int(x, 16) != 0x10000 and not re.match(r"(?i)887A00", x)]
    check(big == ["ADEC44E2"], "a game address in the tool: %s" % big)  # Streamline's interface id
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
            if not check(len(h) == 1, "%s: %s matches %d times" % (ver, n, len(h))):
                continue
            at[n] = h[0]
            if cs:
                w = ab.wildcard_fields(img, h[0], pat.split(), cs)
                check(w is None, "%s: %s byte +%s is a wildcard outside a displacement" % (ver, n, w))
        if len(at) != len(NAMES):
            continue
        disp = {n: struct.unpack_from("<i", img, a + 3)[0] for n, a in at.items()}
        check(disp["frames"] == FRAMES[ver] and disp["chain"] == CHAIN, "%s: offsets %X, %X" % (ver, disp["frames"], disp["chain"]))
        for n, rva in EF.items():
            want = rva if ver == "2.02" else ab.resolve(img, secs, {}, ef[rva])[0]
            check(at[n] + 7 + disp[n] == want, "%s: %s points to %X, Engine Fix reads %s" % (ver, n, at[n] + 7 + disp[n], want and hex(want)))
        print("  %s: 4 sites, frame counter +%X, swapchain +%X" % (ver, disp["frames"], disp["chain"]))


main()
print("present patterns: %s" % ("ALL OK" if not ab.bad else "%d FAILURE(S)" % ab.bad))
sys.exit(1 if ab.bad else 0)
