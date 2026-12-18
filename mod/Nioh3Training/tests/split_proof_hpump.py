"""rw/tr-hpump-160754 proof: h_pump (training_pump.h, the game-thread pump hook) split into 2 helpers.

Glue undone by the rebuild (nothing else):
- PumpModeTicks: the guarded `__try { XTick(); } __except ...` lines from TrailTick through KiBreakTick, verbatim, in order.
- PumpFightTicks: the guarded lines from MvTick/ActLogTick through AggroTick/ResetPosTick, verbatim, in order.
Each call line is replaced by its helper's body. The helpers take no arguments and the moved lines use no h_pump locals or
parameters and contain no return (checked: each helper's body must not mention c, d, r8, r9, buf or return). The rebuilt h_pump
must equal base h_pump token for token, and the rest of the file must be unchanged.
Usage: python3 tests/split_proof_hpump.py [base-rev, default BASE 3ad48055c (the claim commit 2fe42fa2)]
"""
import re
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from split_proof_lib import TRAINING, base_text, compare, func_text, functions, tokens  # noqa: E402
BASE = "3ad48055c"

REL = "mod/Nioh3Training/src/training/training_pump.h"
MAIN = "h_pump"
HELPERS = ["PumpModeTicks", "PumpFightTicks"]


def rebuild(src):
    out = []
    for l in func_text(src, MAIN).split("\n"):
        m = re.match(r"\s*(" + "|".join(HELPERS) + r")\(\);\s*$", l)
        out += func_text(src, m.group(1)).split("\n")[1:-1] if m else [l]
    return "\n".join(out)


def rest(src):
    lines = src.split("\n")
    drop = set()
    for nm, a, b in functions(src):
        if nm in HELPERS or nm == MAIN:
            drop.update(range(a - 1, b))
    return "\n".join(l for k, l in enumerate(lines) if k not in drop)


def binds(src, label):
    r = 0
    for nm in HELPERS:
        t = func_text(src, nm)
        if not re.match(r"static __attribute__\(\(noinline\)\) void " + nm + r"\(void\) \{", t):
            print(f"{label} {nm} signature changed"); r = 1
        bad = {"c", "d", "r8", "r9", "buf", "s", "return"} & set(tokens("\n".join(t.split("\n")[1:-1])))
        if bad:
            print(f"{label} {nm} uses {sorted(bad)}"); r = 1
        if len(re.findall(r"\b" + nm + r"\(\);", func_text(src, MAIN))) != 1:
            print(f"{label} {nm} not called exactly once"); r = 1
    return r


def check(src, base_src, label):
    r = binds(src, label)
    r |= compare(f"{label} {MAIN}", func_text(base_src, MAIN), rebuild(src))
    r |= compare(f"{label} rest of file", rest(base_src), rest(src))
    return r


rev = sys.argv[1] if len(sys.argv) > 1 else BASE
base_src = base_text(rev, REL)
new_src = (TRAINING / "src/training/training_pump.h").read_text(encoding="utf-8")
bad = check(new_src, base_src, "split")
for old, new in [("    PumpModeTicks();\n    PumpFightTicks();", "    PumpFightTicks();\n    PumpModeTicks();"),
                 ("    PumpFightTicks();\n", "    PumpFightTicks();\n    PumpFightTicks();\n"),
                 ("__try { NfTick(); }", "__try { NfTick(); if (!r8) return; }"),
                 ("__try { GateTick(); } __except (EXCEPTION_EXECUTE_HANDLER) { Log(\"GATE tick exception %08lX\", GetExceptionCode()); g_gate.tried = 3; }",
                  "__try { GateTick(); } __except (EXCEPTION_EXECUTE_HANDLER) { Log(\"GATE tick exception %08lX\", GetExceptionCode()); g_gate.tried = 2; }"),
                 ("    __try { BossTick(); }", "    __try { ArenaTick(); }\n    __try { BossTick(); }"),
                 ("    __try { KiBreakTick(); } __except (EXCEPTION_EXECUTE_HANDLER) { }\n", ""),
                 ("    return o_pump(c, d, r8, r9);", "    return o_pump(c, d, r9, r8);")]:
    assert new_src.count(old) == 1, old
    if not check(new_src.replace(old, new), base_src, f"tamper {old[:40]!r}"):
        print(f"tamper {old!r} NOT detected"); bad = 1
print("PASS" if not bad else "FAIL")
_os = __import__("os"); _t = _os.path.dirname(_os.path.abspath(__file__))  # binding gate (#162364)
sys.path.insert(0, _os.path.join(_t, "..", "..", "shared"))
from split_bind import gated_exit  # noqa: E402
gated_exit(1 if bad else 0, next((a for a in sys.argv[1:] if not a.startswith("-")), BASE), ".", ["mod/Nioh3Training/src"], cwd=_os.path.join(_t, "..", "..", ".."))
