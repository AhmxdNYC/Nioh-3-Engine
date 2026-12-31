r"""hm_patterns_test.py - Heavier Movement finds its places by byte pattern on any game version (mod/heaviermove/hm_sites.h).

On the dumps of 3.00.02, 3.00.01 and 2.02 (the ones tools/anybuild_patterns.py uses):
  1. every pattern matches exactly once in the executable sections, and every ?? is a branch target or a distance (disassembly, needs capstone);
  2. the three gravity places belong together, as the mod asks: the step, its sum, the limiter it calls; the first two instructions of the
     step, which the hook moves, are the expected ones and use no address;
  2b. the play speed factor has one caller, which keeps the character's own controller in rbx, and the function that hands a play speed to the animation is the one the game uses for it;
  2c. the turn step (Turn speed, Turn speed in attacks): its six patterns lie at the distances the mod asks for, and it is in exactly one function table;
  3. both parameters go through the same lookup function, and the gravity step is in a function table (it is called through it).
Also checks that the mod has no game address. Skips a dump that is not there.

    py -I mod/heaviermove/tests/hm_patterns_test.py
"""
import pathlib
import re
import struct
import sys

ROOT = pathlib.Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / "tools"))
import anybuild_patterns as ab  # noqa: E402

MOD = ROOT / "mod/heaviermove"
TEXT = (MOD / "hm_sites.h").read_text(encoding="utf-8")
SITES = dict(re.findall(r'\{"(\w+)", "([0-9A-F? ]+)"\}', TEXT))
DEF = {k: int(v, 0) for k, v in re.findall(r"#define (HM_\w+) (0x[0-9A-F]+|\d+)\b", TEXT)}
OWNER = re.search(r'#define HM_OWNER_CALL "([0-9A-F? ]+)"', TEXT)[1]
HEAD = bytes.fromhex("488BC448895808")  # mov rax,rsp; mov [rax+8],rbx
KNOWN = {"3.01.01": 0x1834E8, "3.00.02": 0x1834E8, "3.00.01": 0x1834E8, "2.02": 0x66C65C}
check = ab.check


def main():
    check(list(SITES) == ["gravity", "add", "limit", "leap1", "leap2", "form", "rate", "play", "push", "height", "action", "hit", "freezeA", "freezeB", "turn", "turnyaw", "turnmove", "turnspeed", "turnstick", "turnattack"], "hm_sites.h table changed: %s" % list(SITES))
    for f in ("heaviermove.c", "hm_calc.h", "hm_sites.h", "hm_unproven.h"):
        src = re.sub(r"//[^\n]*", "", (MOD / f).read_text(encoding="utf-8"))
        big = [x for x in re.findall(r"\b0x([0-9A-Fa-f]{5,8})u?\b", src)]
        check(not big, "a game address in %s: %s" % (f, big))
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
        secs = ab.exec_sections(img)
        at = {}
        for n, pat in SITES.items():
            h = ab.scan(img, secs, pat)
            if check(len(h) == 1, "%s: %s matches %d times" % (ver, n, len(h))):
                at[n] = h[0]
                w = ab.wildcard_fields(img, h[0], pat.split(), cs) if cs else None
                check(w is None, "%s: %s byte +%s is a wildcard outside a branch target or distance" % (ver, n, w))
        if len(at) != len(SITES):
            continue

        def callee(a):
            check(img[a] == 0xE8, "%s: no call at %X" % (ver, a))
            return a + 5 + struct.unpack_from("<i", img, a + 1)[0]
        step = at["gravity"] - DEF["HM_HEAD"]
        check(img[step:step + 7] == HEAD, "%s: the gravity step starts with other instructions" % ver)
        check(step == KNOWN[ver], "%s: gravity step at %X" % (ver, step))
        check(at["add"] == step + DEF["HM_ADD_AT"], "%s: the sum is not in the gravity step" % ver)
        check(callee(at["add"] + DEF["HM_ADD_LIMITER"]) + DEF["HM_LIMIT_AT"] == at["limit"], "%s: the gravity step calls another limiter" % ver)
        table = at["add"] + DEF["HM_ADD_TABLE"] + 4 + struct.unpack_from("<i", img, at["add"] + DEF["HM_ADD_TABLE"])[0]
        check(table % 8 == 0 and not any(lo <= table < hi for lo, hi in secs), "%s: the parameter table pointer is at %X" % (ver, table))
        look = callee(at["add"] + DEF["HM_ADD_LOOKUP"])
        check(callee(at["limit"] + 14) == look, "%s: the limit is looked up elsewhere" % ver)
        check(callee(at["push"] + DEF["HM_PUSH_CALL"]) == at["play"], "%s: the game hands the play speed to something else" % ver)
        rate = at["rate"] - DEF["HM_HEAD"]
        check(img[rate:rate + 7] == HEAD, "%s: the play speed factor starts with other instructions" % ver)
        users = [a for lo, hi in secs for a in range(lo, hi - 5) if img[a] in (0xE8, 0xE9) and a + 5 + struct.unpack_from("<i", img, a + 1)[0] == rate]
        check(len(users) == 1, "%s: the play speed factor has %d callers" % (ver, len(users)))
        call = ab.scan(img, secs, OWNER)
        check(len(call) == 1 and call[0] + DEF["HM_OWNER_CALL_AT"] == users[0], "%s: the call of the play speed factor does not keep the character's own controller in rbx" % ver)
        e = struct.unpack_from("<I", img, 0x3C)[0]
        base = struct.unpack_from("<Q", img, e + 24 + 24)[0]
        hit = at["hit"] - DEF["HM_HIT_HEAD"]
        own = hit + DEF["HM_HIT_OWN"]
        check(img[hit:hit + 5] == bytes.fromhex("48895C2408"), "%s: the hit function starts with other instructions" % ver)
        check(callee(hit + DEF["HM_HIT_FREEZE_A"]) == at["freezeA"] and callee(hit + DEF["HM_HIT_FREEZE_B"]) == at["freezeB"], "%s: the hit function sets the freeze elsewhere" % ver)
        check(callee(hit + DEF["HM_HIT_A"]) != callee(hit + DEF["HM_HIT_B"]) and callee(hit + DEF["HM_HIT_COUNTS"]) > 0, "%s: the hit function asks for others" % ver)
        check(img[own:own + 3] == bytes.fromhex("448B93") and img[own + 7:own + 12] == bytes.fromhex("4183FA0277") and img[own + 13:own + 17] == bytes.fromhex("F30F1093"), "%s: the hit's own time is read differently" % ver)
        who, when = struct.unpack_from("<I", img, own + 3)[0], struct.unpack_from("<I", img, own + 17)[0]
        check(when == who + 4 and who == {"2.02": 0x2E4}.get(ver, 0x2F4), "%s: the hit's own time is at +%X" % (ver, who))
        # what the two timers do: "is one of them running" is asked by the play speed function, which then answers 0
        froze = ab.scan(img, secs, "F3 0F 10 81 8C 04 00 00 0F 57 C9 0F 2F C1 77 ?? F3 0F 10 81 88 04 00 00 0F 2F C1 0F 97 C0 C3")
        check(len(froze) == 1, "%s: nobody asks for the freeze of the one who is hit" % ver)
        turn = at["turn"] - DEF["HM_HEAD"]
        check(img[turn:turn + 7] == HEAD[:6] + b"\x18", "%s: the turn step starts with other instructions" % ver)
        for k in ("YAW", "MOVE", "SPEED", "STICK", "ATTACK"):
            check(at["turn" + k.lower()] == turn + DEF["HM_TURN_" + k], "%s: turn%s is not in the turn step" % (ver, k.lower()))
        bits = struct.unpack_from("<Q", img, at["turnattack"] + 2)[0]
        check("#define HM_ATTACK_BITS 0x%Xull" % bits in (MOD / "hm_calc.h").read_text(encoding="utf-8"), "%s: the attack marks are %X" % (ver, bits))
        # one class for every character: the turn step is in one function table only
        p = struct.pack("<Q", base + turn)
        k = img.find(p)
        check(k >= 0 and k % 8 == 0 and img.find(p, k + 1) < 0, "%s: the turn step is not in exactly one function table" % ver)
        want, n, p = struct.pack("<Q", base + step), 0, 0
        while (p := img.find(want, p)) >= 0:
            n, p = n + (p % 8 == 0), p + 1
        check(n >= 1, "%s: the gravity step is in no function table" % ver)
        done += 1
        print("  %s: gravity step %X (in %d function tables), lookup %X, table pointer %X, hit stop %X (own time at +%X)" % (ver, step, n, look, table, hit, when))
    print("hm_patterns_test: %s (%d dumps)" % ("FAILED" if ab.bad else "ok", done))
    return 1 if ab.bad else 0


if __name__ == "__main__":
    sys.exit(main())
