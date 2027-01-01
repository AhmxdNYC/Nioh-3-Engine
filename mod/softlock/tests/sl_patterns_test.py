r"""sl_patterns_test.py - Soft Lock finds its places by byte pattern on any game version (mod/softlock/sl_sites.h).

On the game dumps tools/anybuild_patterns.py uses:
  1. every pattern matches exactly once in the executable sections, and every ?? is a branch target or a distance (disassembly, needs capstone);
     nolock and shotlock have two ?? that are the offset the mod reads there; in events the size of its stack frame is ??, the mod reads nothing there;
  2. the places lie at the distances the mod asks for;
  3. exactly one function table has the turn step, "is this input there" and the start of a move in the three entries the mod changes;
  4. the attack marks in sl_calc.h are the ones the game's turn step asks for.
Also checks that the mod has no game address. Skips a dump that is not there.

    py -I mod/softlock/tests/sl_patterns_test.py
"""
import pathlib
import re
import struct
import sys

ROOT = pathlib.Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / "tools"))
import anybuild_patterns as ab  # noqa: E402

MOD = ROOT / "mod/softlock"
TEXT = (MOD / "sl_sites.h").read_text(encoding="utf-8")
SITES = dict(re.findall(r'\{"(\w+)", "([0-9A-F? ]+)"\}', TEXT))
DEF = {k: int(v, 0) for k, v in re.findall(r"#define (SL_\w+) (0x[0-9A-F]+|\d+)\b", TEXT)}
check = ab.check


def main():
    names = re.search(r"enum \{ ([^}]*) \};", TEXT)[1].split(",")
    check(len(names) == len(SITES) + 2, "%d patterns, %d names" % (len(SITES), len(names) - 2))
    for f in ("softlock.c", "sl_calc.h", "sl_sites.h"):
        src = re.sub(r"//[^\n]*", "", (MOD / f).read_text(encoding="utf-8"))
        big = [x for x in re.findall(r"\b0x([0-9A-Fa-f]{5,8})u?\b", src) if x not in ("20000",)]
        check(not big, "a game address in %s: %s" % (f, big))
    try:
        import capstone
        cs = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_64)
        cs.detail = True
    except ImportError:
        cs = None
        print("  capstone missing, wildcard check skipped")
    done = 0
    for ver, path in list(ab.DUMPS.items()):
        if not path.exists():
            print("  %s: dump not found - SKIP" % ver)
            continue
        img = ab.map_dump(path)
        secs = ab.exec_sections(img)
        at = {}
        for n, pat in SITES.items():
            h = ab.scan(img, secs, pat)
            if check(len(h) == 1, "%s: %s matches %d times" % (ver, n, len(h))):
                at[n] = h[0]
                w = ab.wildcard_fields(img, h[0], pat.split(), cs) if cs and n not in ("nolock", "shotlock", "events") else None
                check(w is None, "%s: %s byte +%s is a wildcard outside a branch target or distance" % (ver, n, w))
        if len(at) != len(SITES):
            continue
        turn, start, press, fwd = at["turn"] - DEF["SL_HEAD"], at["start"] - DEF["SL_HEAD"], at["press"] - DEF["SL_PRESS_HEAD"], at["forward"] - DEF["SL_HEAD"]
        for n, base, d in (("yaw", turn, "YAW"), ("attack", turn, "ATTACK"), ("stick", turn, "STICK"), ("key", start, "KEY"), ("face", start, "FACE"),
                           ("front", press, "FRONT"), ("ids", press, "IDS"), ("forward1", fwd, "FWD1"), ("forward2", fwd, "FWD2")):
            check(at[n] == base + DEF["SL_AT_" + d], "%s: %s is not where it belongs" % (ver, n))
        check(img[fwd:fwd + 7] == bytes.fromhex("488BC448895808"), "%s: forward starts with other instructions" % ver)
        check(img[at["quiet"] + DEF["SL_AT_ISLOCKED"]] == 0xE8 and img[at["ray"] + 48] == 0xE8, "%s: a call is missing" % ver)
        check(img[at["hitlock"] + DEF["SL_AT_HITLOCK"]] == 0xE8, "%s: hitlock: no call there" % ver)
        s = at["shot"] + DEF["SL_AT_SHOT"]
        who = s + 5 + struct.unpack_from("<i", img, s + 1)[0]
        check(img[s] == 0xE8 and at["shotlock"] == who + DEF["SL_AT_SHOTLOCK"] and img[who + DEF["SL_AT_SHOTOWN"]] == 0xE8, "%s: shot: not where it belongs" % ver)
        check(struct.unpack_from("<H", img, at["shotlock"] + DEF["SL_AT_SHOTFLAG"])[0] < 0x400, "%s: shot: the flag's offset" % ver)
        check(img[at["events"]:at["events"] + 5] == bytes.fromhex("48895c2418") and img[at["aim"]:at["aim"] + 5] == bytes.fromhex("48895c2408"), "%s: events or aim: another first instruction" % ver)
        off = struct.unpack_from("<I", img, at["nolock"] + DEF["SL_AT_NOLOCK"])[0]
        check(0x8000 < off < 0x20000, "%s: no lock-on at +%X" % (ver, off))
        bits = struct.unpack_from("<Q", img, at["attack"] + 2)[0]
        check("#define SL_ATTACK_BITS 0x%Xull" % bits in (MOD / "sl_calc.h").read_text(encoding="utf-8"), "%s: the attack marks are %X" % (ver, bits))
        # the distances between the three entries, so that it does not matter where the game was loaded when the dump was made
        t, p, k = DEF["SL_SLOT_TURN"], DEF["SL_SLOT_PRESS"], DEF["SL_SLOT_START"]
        n = len(img) // 8 - 0x40
        q = memoryview(bytes(img[:len(img) // 8 * 8])).cast("Q")
        d1, d2 = (press - turn) % 2**64, (start - turn) % 2**64
        tables = [i * 8 for i in range(n) if (q[i + p // 8] - q[i + t // 8]) % 2**64 == d1 and (q[i + k // 8] - q[i + t // 8]) % 2**64 == d2]
        check(len(tables) == 1 and tables[0] > 0, "%s: %d function tables" % (ver, len(tables)))
        done += 1
        print("  %s: turn %X, start %X, input %X, forward %X, table %s, no lock-on +%X" % (ver, turn, start, press, fwd, ["%X" % t for t in tables], off))
    print("sl_patterns_test: %s (%d dumps)" % ("FAILED" if ab.bad else "ok", done))
    return 1 if ab.bad else 0


if __name__ == "__main__":
    sys.exit(main())
