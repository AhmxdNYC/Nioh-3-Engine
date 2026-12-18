"""rw/tr-worker-160394 proof: Worker (training_pump.h) split into 15 ordered phase helpers.

Glue undone by the rebuild (nothing else):
- each helper call line `WkX();` / `WkX(ini);` in Worker is replaced by the helper's body (signature and closing
  brace dropped). Helpers that read the ini path take `char* ini` = the caller's own `char ini[MAX_PATH]` (the two
  `{ char ini[MAX_PATH]; TrIniPath(ini); ... }` blocks stay in Worker), so the body text is unchanged.
- no helper returns a value, no helper contains continue/break/return out of Worker; the command poll loop stays in
  Worker. Function-scope statics/const arrays moved with their only user (each helper runs once).
The rebuilt Worker must equal base Worker token for token, and the rest of the file must be unchanged.
Usage: python3 tests/split_proof_worker.py [base-rev, default BASE c03ea13ef]
"""
import re
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from split_proof_lib import TRAINING, base_text, cached_text, compare, func_text, functions, tokens  # noqa: E402
# Pinned (#161198): BASE is the fixed pre-split revision. Later splits in the same file change the rest of it, so
# the rest-of-file check compares the file at this split's own commit SPLIT; the function check runs on the tip.
BASE = "c03ea13ef"
SPLIT = "4395a4b5"

REL = "mod/Nioh3Training/src/training/training_pump.h"
HELPERS = ["WkIniDefaults", "WkHookCore", "WkArenaPracticeIni", "WkSummonIni", "WkCrossWorldIni", "WkArenaModeIni",
           "WkFadeExports", "WkArenaReqHook", "WkAreaObjHook", "WkGateKiIni", "WkKiActIni", "WkMovesAiIni",
           "WkGateDbgIni", "WkGateHooks", "WkGoldKiIni"]
CALL = re.compile(r"^\s*(Wk\w+)\((ini)?\);$")


def rebuild(src):
    out, seen = [], []
    for l in func_text(src, "Worker").split("\n"):
        m = CALL.match(l)
        if m:
            assert m.group(1) in HELPERS, m.group(1)
            seen.append(m.group(1))
            out += func_text(src, m.group(1)).split("\n")[1:-1]
        else:
            out.append(l)
    assert seen == HELPERS, seen  # every helper called exactly once, in this order
    return "\n".join(out)


def rest(src, names):
    lines = src.split("\n")
    drop = set()
    for nm, a, b in functions(src):
        if nm in names:
            drop.update(range(a - 1, b))
    return "\n".join(l for i, l in enumerate(lines) if i not in drop)


def check(base_src, new_src):
    bad = compare("Worker rebuilt from helpers vs base Worker", func_text(base_src, "Worker"), rebuild(new_src))
    bad += compare("rest of training_pump.h", rest(base_src, {"Worker"}), rest(cached_text(SPLIT, REL), set(HELPERS) | {"Worker"}))
    return bad


def main():
    rev = sys.argv[1] if len(sys.argv) > 1 else BASE
    base_src = base_text(rev, REL)
    new_src = (TRAINING / "src" / "training_pump.h").read_text(encoding="utf-8")
    bad = check(base_src, new_src)
    # tamper checks: the proof must catch a changed constant inside a helper and a reordered call
    t1 = new_src.replace('"KiBreakBareMs", 200,', '"KiBreakBareMs", 201,', 1)
    assert t1 != new_src
    calls = "        WkGateKiIni(ini);\n        WkKiActIni(ini);"
    t2 = new_src.replace(calls, "        WkKiActIni(ini);\n        WkGateKiIni(ini);", 1)
    assert t2 != new_src
    print("tamper 1 (constant 200 -> 201 in WkGateKiIni):")
    tb1 = compare("  Worker", func_text(base_src, "Worker"), rebuild(t1))
    print("tamper 2 (WkGateKiIni / WkKiActIni swapped):")
    try:
        tb2 = compare("  Worker", func_text(base_src, "Worker"), rebuild(t2))
    except AssertionError as e:
        print(f"  call order check: DIFFER ({e})")
        tb2 = 1
    if not (tb1 and tb2):
        print("TAMPER NOT DETECTED")
        bad += 1
    print("PASS" if not bad else "FAIL")
    return 1 if bad else 0


if __name__ == "__main__":
    _os = __import__("os"); _t = _os.path.dirname(_os.path.abspath(__file__))  # binding gate (#162364)
    sys.path.insert(0, _os.path.join(_t, "..", "..", "shared"))
    from split_bind import gated_exit  # noqa: E402
    gated_exit(main(), next((a for a in sys.argv[1:] if not a.startswith("-")), BASE), ".", ["mod/Nioh3Training/src"], cwd=_os.path.join(_t, "..", "..", ".."))
