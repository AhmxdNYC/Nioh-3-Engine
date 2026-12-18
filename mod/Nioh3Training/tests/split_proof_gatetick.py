"""rw/tr-gatetick-160624 proof: GateTick (training_gate.h) split into 6 ordered phase helpers.

Glue undone by the rebuild (nothing else):
- GateTickSpawn(now, &tBossSeen): the idle / alive / early computation and the GateSpawn retry block, verbatim. The static tBossSeen
  stays in GateTick and is passed by pointer, so the helper writes `*tBossSeen`; the rebuild turns `*tBossSeen` back into `tBossSeen`.
- GateTickResolve / GateTickZone / GateTickLegacy / GateTickOpenAlive / GateTickTouch (now): the EngineFix MaskGameButtons re-resolve,
  the one-zone mask block, the old mask block, the boss-alive pad-A block and the stand-on touch block, verbatim. `now` is passed by value
  (never written). The touch block is last, so its `return`s end GateTick exactly as before; every other early return stays in GateTick.
The rebuilt GateTick must equal base GateTick token for token, and the rest of the file must be unchanged.
Usage: python3 tests/split_proof_gatetick.py [base-rev, default BASE 10c2f2055 = rewrite/untangle 5485ade9]
       python3 tests/split_proof_gatetick.py --tamper   (self-check: one constant changed in two helpers must DIFFER)
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from split_proof_lib import TRAINING, base_text, compare, func_text, functions, tokens  # noqa: E402
BASE = "10c2f2055"

REL = "mod/Nioh3Training/src/training/training_gate.h"
args = [a for a in sys.argv[1:] if a != "--tamper"]
rev = args[0] if args else BASE
base_src = base_text(rev, REL)
new_src = (TRAINING / "src/training/training_gate.h").read_text(encoding="utf-8")
HELPERS = ["GateTickSpawn", "GateTickResolve", "GateTickZone", "GateTickLegacy", "GateTickOpenAlive", "GateTickTouch"]
CALLS = {
    "GateTickSpawn(now, &tBossSeen);": "GateTickSpawn",
    "GateTickResolve(now);": "GateTickResolve",
    "GateTickZone(now);": "GateTickZone",
    "GateTickLegacy(now);": "GateTickLegacy",
    "GateTickOpenAlive(now);": "GateTickOpenAlive",
    "GateTickTouch(now);": "GateTickTouch",
}


def rebuild(src):
    def body(name):
        b = func_text(src, name).split("\n")[1:-1]  # without signature and closing brace
        return [x.replace("*tBossSeen", "tBossSeen") for x in b] if name == "GateTickSpawn" else b
    out, used = [], []
    for l in func_text(src, "GateTick").split("\n"):
        s = l.strip()
        if s in CALLS:
            used.append(CALLS[s])
            out += body(CALLS[s])
        else:
            out.append(l)
    assert used == HELPERS, used
    return "\n".join(out)


def without(src, names):
    for n in names:
        src = src.replace(func_text(src, n), "")
    return src


def check(src):
    rc = compare("GateTick rebuilt vs " + rev, func_text(base_src, "GateTick"), rebuild(src))
    rest_new, rest_base = without(src, HELPERS + ["GateTick"]), without(base_src, ["GateTick"])
    same = tokens(rest_new) == tokens(rest_base)
    print("rest of training_gate.h:", f"IDENTICAL ({len(tokens(rest_new))} tokens)" if same else "DIFFER")
    print("helpers:", len([n for n, _, _ in functions(src) if n in HELPERS]), "of", len(HELPERS))
    return rc or (0 if same else 1)


if "--tamper" in sys.argv:
    bad = 0
    for name, a, b in [("GateTickSpawn", "3000", "3001"), ("GateTickZone", "400.0f", "401.0f")]:
        fn = func_text(new_src, name)
        assert a in fn, (name, a)
        print(f"tamper {name}: {a} -> {b}")
        bad += check(new_src.replace(fn, fn.replace(a, b, 1))) == 0
    print("tamper:", "FAIL (a change was not caught)" if bad else "PASS (every change reported DIFFER)")
    sys.exit(1 if bad else 0)
rc = check(new_src)
print("PASS" if rc == 0 else "FAIL")
_os = __import__("os"); _t = _os.path.dirname(_os.path.abspath(__file__))  # binding gate (#162364)
sys.path.insert(0, _os.path.join(_t, "..", "..", "shared"))
from split_bind import gated_exit  # noqa: E402
gated_exit(rc, next((a for a in sys.argv[1:] if not a.startswith("-")), BASE), ".", ["mod/Nioh3Training/src"], cwd=_os.path.join(_t, "..", "..", ".."))
