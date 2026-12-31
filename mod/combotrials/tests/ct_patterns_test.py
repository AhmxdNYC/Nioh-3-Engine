r"""ct_patterns_test.py - Combo Trials finds the stance, the buttons and the stick by byte pattern on any game version (ct_sites.h).

On the dumps of 3.00.02, 3.00.01 and 2.02 (the ones tools/anybuild_patterns.py uses):
  1. the pattern matches exactly once in the executable sections, and every ?? is a field offset (disassembly, needs capstone);
  2. the live stance is where it is known to be; the input object, its two bit sets, the stick and where front is give the same offsets on every version.
Which number is High, Mid or Low is NOT proven here: the mod works it out in the game from the moves' names (CtVotes) and logs the count.
  3. One by one: the standstill, "who is the player", his direction, "put him there" and "is it an event scene" are found (Training's rvas.json, with the
     patterns of older versions) and do the same on every version; the offsets the mod uses with them stand in that code.
The places of the current move are Attack Names' (mod/attacknames/tests/an_patterns_test.py). Also checks that the mod has no game address.
Skips a dump that is not there.

    py -I mod/combotrials/tests/ct_patterns_test.py
"""
import json
import pathlib
import re
import struct
import sys

ROOT = pathlib.Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / "tools"))
import anybuild_patterns as ab  # noqa: E402

MOD = ROOT / "mod/combotrials"
SRC = "".join((MOD / f).read_text(encoding="utf-8") for f in ("ct_sites.h", "../common/weapon_hand_calc.h"))
PATS = dict(re.findall(r'(kCt\w+Pat)\[\] = "([0-9A-F? ]+)"', SRC))
SHARED = "".join((ROOT / "mod/common" / f).read_text(encoding="utf-8") for f in ("player_put.h", "item_counts.h"))
PATS.update(re.findall(r'(kN3\w+Pat)\[\] = "([0-9A-F? ]+)"', SHARED))  # riding, and the item table: base, number of records, bytes of one
PAT = PATS["kCtStancePat"]
# where the ?? are and what they must be: input object +18 / +10, went down +4A8, is down +4C8, front ([+A0] or [+20])+A4 plus +310, stick +18
KNOWN = {"kCtCausePat": ((4, 4, 0x290), (12, 4, 0x260), (24, 4, 0x290)), "kCtAsksPat": ((2, 1, 0x16), (6, 1, 0x10), (16, 1, 0x17), (20, 1, 0x12), (25, 1, 0x18), (29, 1, 0x14)),
         "kCtFramePat": ((8, 1, 0x60), (18, 1, 0x7C)), "kCtWindowPat": ((9, 4, 0x102),), "kCtInputPat": ((3, 1, 0x18), (16, 1, 0x10)), "kCtPressPat": ((8, 4, 0x4A8), (21, 4, 0x548)), "kCtHeldPat": ((8, 4, 0x4C8), (18, 4, 0x550)),
         "kCtFrontPat": ((3, 4, 0xA0), (15, 1, 0x20), (20, 4, 0xA4), (30, 4, 0x310)), "kCtStickPat": ((7, 1, 0x18),),
         "kCtUpdatePat": ((22, 4, 0x178), (37, 4, 0x180)), "kCtRingPat": ((3, 4, 0x9B0),), "kCtPushPat": ((13, 4, 0x110),), "kCtLatePat": ((6, 4, 0xFB8),), "kCtPutPat": ((2, 1, 0x38),),
         "kCtCameraPat": ((4, 4, 0x9A2),), "kCtFadePat": ((4, 4, 0x248),),
         "kCtSummonPat": (), "kCtQueuePat": (), "kCtHarmPat": ((6, 4, 0xEB3), (14, 4, 0xEB3), (26, 4, 0xEB4), (34, 4, 0xEB4), (46, 4, 0xEB5), (54, 4, 0xEB5)), "kCtPushOffPat": ((18, 4, 0x124),), "kCtLockOffPat": (),
         "kCtSettlePat": ((19, 4, 0x160),), "kCtUnusedPat": ((7, 4, 0x2F8),), "kCtCopyPat": (), "kCtAgePat": (), "kCtPartsPat": ((40, 4, 0x9F40),), "kCtThingPat": ((11, 4, 0xF1),), "kCtThingsPat": ((3, 4, 0xEE0), (22, 4, 0xEE0)),
         "kCtKindPat": ((38, 4, 0x410),), "kCtSkelPat": ((7, 4, 0x160),), "kCtBuiltPat": ((16, 4, 0x94),),
         "kN3ItemPat": ((6, 4, 0x1E0AD0), (15, 4, 0xB540), (24, 4, 0xE8)), "kN3RidePat": (),
         # the weapon in hand: character +3A0, style +2470, bytes of one style, which of its two weapons; a set's count and list, a move in it is valid; the sets
         "kCtHandPat": ((8, 4, 0x3A0), (20, 4, 0x2470), (27, 4, 0xF70), (35, 4, 0x14F8)), "kCtSetPat": ((12, 4, 0x1F0), (27, 4, 0x1E8), (45, 1, 0x38)),
         "kCtSetsPat": ((3, 4, 0x178),)}
RIDE = {"2.02": 0xAB84}  # else 0xAB94
LOWER = {("2.02", "kCtHarmPat"): 4}  # there these fields come this much earlier; the mod reads them out of the match
LIVE, LAST = 0x85C, 0x86C
check = ab.check
ROWS = {int(e["rva"], 16): e for e in json.loads((ROOT / "mod/Nioh3Training/rvas.json").read_text(encoding="utf-8"))["rvas"]}
STOP_FLAGS = {"2.02": 0x588}  # else 0x590; ct_freeze.h reads it out of the code


def one_by_one(ver, img, secs, ride):
    """the game code ct_freeze.h, ct_back.h and common/player_put.h use, looked at for what it does. ride = the match of kN3RidePat, inside Player::SetPos"""
    a = {r: ab.find_row(img, secs, ROWS[r]) for r in (0x5AD64A, 0x4759910, 0x20A914, 0x4745348, 0x356018, 0x1C27010, 0x20CF24, 0xDA7C0, 0x85930, 0x3B3B1C, 0x4751530)}
    lost = ["%X" % r for r, at in a.items() if not at]
    if not check(not lost, "%s: One by one: not found: %s" % (ver, " ".join(lost))):
        return

    def rel(at):  # where the disp32 / rel32 at `at` points
        return at + 4 + struct.unpack_from("<i", img, at)[0]

    def code(at, text):
        return re.compile(b"".join(b"." if t == "??" else re.escape(bytes([int(t, 16)])) for t in text.split()), re.S).match(img, at) is not None

    # the standstill: "lea rcx,[manager + flags]; call latch", and the latch goes through six counters that begin behind the 8 bytes of flags
    s = a[0x5AD64A]
    check(code(s - 7, "48 8D 8F ?? ?? 00 00 E8") and struct.unpack_from("<I", img, s - 4)[0] == STOP_FLAGS.get(ver, 0x590), "%s: the stop flags are elsewhere" % ver)
    check(code(rel(s + 1), "48 8D 51 08 41 B8 06 00 00 00"), "%s: the latch is another function" % ver)
    # Player::SetPos: asks for player 0, then "is he riding", puts him there, then the controller's update
    put = img.find(b"\x48\x8B\xCB\xE8", ride, ride + 300)
    check(code(ride - 22, "33 C9 0F 28 F0 E8") and rel(ride - 16) == a[0x20A914], "%s: 'the player' is not what SetPos asks" % ver)
    check(rel(ride + img[ride:ride + 100].find(b"\xE8") + 1) == a[0x20CF24], "%s: 'is he riding' is not what SetPos asks" % ver)
    check(put > 0 and rel(put + 4) == a[0x1C27010] and code(put + 8, "48 8B 83 B0 03 00 00 48 8B 48 28 48 85 C9 75 04 48 8B 48 18 48 8B 01 FF 90 D0 00 00 00"), "%s: SetPos puts him there in another way" % ver)
    check(code(a[0x20A914], "48 8B 15 ?? ?? ?? ?? 33 C0 48 85 D2") and rel(a[0x20A914] + 3) == a[0x4745348], "%s: the players' table is another one" % ver)
    # "put him there": turns the character's matrix (+120), stops when he is dead (+3A0, +48), and his controller (+3B0, +8) goes to idle
    m = bytes(img[a[0x1C27010]:a[0x1C27010] + 160])
    check(all(bytes.fromhex(x) in m for x in ("488B83A0030000", "0F118320010000", "83784801", "488B8BB0030000", "488B4908")), "%s: 'put him there' uses other fields" % ver)
    # his direction: the same matrix, times "front", and the angle of x and z
    y = bytes(img[a[0x356018]:a[0x356018] + 0x58])
    end = y.find(bytes.fromhex("F30F104C2428F30F104424204883C4305BE9"))
    check(end > 0 and any(bytes.fromhex(x) in y[:end] for x in ("488D9920010000", "488D9320010000")), "%s: the direction is read in another way" % ver)
    # an event scene: no object = none; else its kind (8, 11..16) and +1C
    q = a[0xDA7C0]
    check(code(q, "48 8B 0D ?? ?? ?? ?? 48 85 C9 0F 85 ?? ?? ?? ?? 32 C0 C3") and bytes.fromhex("8B411CEB") in bytes(img[q:q + 64]), "%s: the event scene check is another one" % ver)


def main():
    for f in sorted(MOD.glob("*.h")) + [MOD / "combotrials.cpp"]:
        src = re.sub(r"Grva\(0x[0-9A-F]+\)", "", re.sub(r"//[^\n]*", "", f.read_text(encoding="utf-8")))  # Grva looks its place up by pattern
        big = [x for x in re.findall(r"\b0x([0-9A-Fa-f]{5,7})u?\b", src) if len(x) != 6 and int(x, 16) not in (0x10000, 0x2F4D5)]  # 6 digits = colours; 2F4D5 = the number of a character (ct_double.h)
        check(not big, "a game address in %s: %s" % (f.name, big))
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
        h = ab.scan(img, secs, PAT)
        if not check(len(h) == 1, "%s: the stance pattern matches %d times" % (ver, len(h))):
            continue
        w = ab.wildcard_fields(img, h[0], PAT.split(), cs) if cs else None
        check(w is None, "%s: byte +%s is a wildcard outside a field offset" % (ver, w))
        last, live = struct.unpack_from("<I", img, h[0] + 6)[0], struct.unpack_from("<I", img, h[0] + 38)[0]
        check((last, live) == (LAST, LIVE), "%s: stance at %X / %X" % (ver, last, live))
        for name, fields in KNOWN.items():
            h = ab.scan(img, secs, PATS[name])
            if not check(len(h) == 1, "%s: %s matches %d times" % (ver, name, len(h))):
                continue
            w = ab.wildcard_fields(img, h[0], PATS[name].split(), cs) if cs and name not in ("kN3ItemPat", "kCtHandPat") else None  # its ?? are plain numbers, all looked at below
            check(w is None, "%s: %s: byte +%s is a wildcard outside a field offset" % (ver, name, w))
            for at, size, want in fields:
                want -= LOWER.get((ver, name), 0)
                got = int.from_bytes(img[h[0] + at:h[0] + at + size], "little")
                check(got == want, "%s: %s: +%d is %X, not %X" % (ver, name, at, got, want))
            if name == "kCtHandPat":  # the function it calls: mov rax,[rcx+3A0]; test; je; mov eax,[rax+2C]; ret. And the numbers of the sets behind it: 15, twice the hand
                to = h[0] + 51 + int.from_bytes(img[h[0] + 47:h[0] + 51], "little", signed=True)
                check(bytes(img[to:to + 11]) == bytes.fromhex("488B81A00300004885C074") and bytes(img[to + 12:to + 15]) == bytes.fromhex("8B402C"), "%s: the style is read another way" % ver)
                check(bytes(img[h[0] + 51:h[0] + 64]) == bytes.fromhex("F7D81BC9F7D983C10F468D0449"), "%s: the sets are numbered another way" % ver)
            if name == "kN3RidePat":
                got = int.from_bytes(img[h[0] + 2:h[0] + 6], "little")
                check(got == RIDE.get(ver, 0xAB94), "%s: riding is at %X" % (ver, got))
                one_by_one(ver, img, secs, h[0])
        done += 1
        print("  %s: stance +0x%X (last one +0x%X)" % (ver, live, last))
    print("ct_patterns_test: %s (%d dumps)" % ("FAILED" if ab.bad else "ok", done))
    return 1 if ab.bad else 0


if __name__ == "__main__":
    sys.exit(main())
