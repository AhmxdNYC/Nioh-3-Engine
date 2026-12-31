"""run_asyncslots_harness.py - AS caves (../perf/asyncslots.asm) against the game's own AsyncSlotGetCtx and slot-4 producer, on every
game image that is there (_gamedump.py). Not a game test. Each image must end ALL PASSED.

    py -I tests/run_asyncslots_harness.py [dump ...]

See asyncslots_harness.cpp. Here: the place where the cave goes back into the game, and that the game does not read rax (the slot-4
cave changes it) after the slot-4 producer's test.
"""
import pathlib
import sys

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
from _gamedump import dumps, matches
from _harness import build_and_run_caves


def rax_is_free(img, site):
    """test (7 B); je TAKEN (6 B): the next instruction loads rax, and TAKEN leads to one that does, without reading it before"""
    je = site + 7
    taken = je + 6 + img.i32(je + 2)
    if not matches(img[je:je + 13], "0F 84 ?? ?? ?? ?? 48 63 83 8C 01 00 00"):  # movsxd rax,[rbx+18Ch]
        return False
    if not matches(img[taken:taken + 8], "45 33 F6 E9 ?? ?? ?? ??"):  # xor r14d,r14d; jmp
        return False
    back = img.callee(taken + 3)
    return matches(img[back:back + 11], "4C 8B 4D 88 48 8D 85 ?? ?? ?? ??")  # mov r9,[rbp-78h]; lea rax,[rbp+..]


bad = 0
for img in dumps(sys.argv[1:]):
    ctx, slot4 = img.grva(0x52BE1C), img.grva(0x14906E)
    if img.grva(0x52BE22) != ctx + 6:
        bad += 1
        print(f"FAIL {img.version}: the caves go back to {img.grva(0x52BE22):X}, not to {ctx + 6:X}")
    if img.callee(slot4) == ctx:
        slot4 = 0  # asyncslots.cpp installs no slot-4 cave there
    elif not rax_is_free(img, slot4):
        bad += 1
        print(f"FAIL {img.version}: the code after the slot-4 producer {slot4:X} is not the known one: is rax free there?")
    print(f"{img.version}: AsyncSlotGetCtx {ctx:X}, slot-4 producer {slot4:X}")
    bad += build_and_run_caves("asyncslots_harness", "astest", "asyncslots", [str(img.path), f"{ctx:X}", f"{slot4:X}"]) != 0
sys.exit(1 if bad else 0)
