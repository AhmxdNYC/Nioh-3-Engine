"""rw/tr-entertick-160394 proof: EnterTick (training_native_entry.h) split into 6 ordered helpers.

Glue undone by the rebuild (nothing else):
- EnterTickGate(st, r, now) / EnterFallSample(r, now) / EnterNativeLive(r, now): every `return 1;` was a `return;` of
  EnterTick, plus a trailing `return 0;`; called as `if (X(...)) return;`.
- EnterLateNativeWatch / EnterWaitOrFallback / EnterArenaWarp (void): the original statements verbatim; a `return;`
  inside them exits EnterTick in the original too (each call is the last statement before `return;` or the end).
- EnterTick's locals (st, r, now) are passed as parameters; none is written after the split point.
The rebuilt EnterTick must equal base EnterTick token for token, and the rest of the file must be unchanged.
Usage: python3 tests/split_proof_entertick.py [base-rev, default BASE c03ea13ef]
"""
import re
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from split_proof_lib import TRAINING, base_text, cached_text, compare, func_text, functions, tokens  # noqa: E402
# Pinned (#161198): BASE is the fixed pre-split revision. Later splits in the same file change the rest of it, so
# the rest-of-file check compares the file at this split's own commit SPLIT; the function check runs on the tip.
BASE = "c03ea13ef"
SPLIT = "83ceee6a"

REL = "mod/Nioh3Training/src/training/training_native_entry.h"
RET = ["EnterTickGate", "EnterFallSample", "EnterNativeLive"]
VOID = ["EnterLateNativeWatch", "EnterWaitOrFallback", "EnterArenaWarp"]
HELPERS = RET + VOID


def rebuild(src):
    def body(name):
        b = func_text(src, name).split("\n")[1:-1]
        if name in RET:
            assert b[-1].strip() == "return 0;", name
            b = [re.sub(r"\breturn 1;", "return;", l) for l in b[:-1]]
        return b

    out = []
    for l in func_text(src, "EnterTick").split("\n"):
        m = re.match(r"\s*(?:if \()?(Enter\w+)\([^()]*\)(?:\)( return;)|;)$", l)
        if m and m.group(1) in HELPERS:
            assert (m.group(1) in RET) == bool(m.group(2)), l
            out += body(m.group(1))
        else:
            out.append(l)
    return "\n".join(out)


def rest(src):
    """file text without EnterTick and its helpers"""
    lines = src.split("\n")
    drop = set()
    for nm, a, b in functions(src):
        if nm in HELPERS or nm == "EnterTick":
            drop.update(range(a - 1, b))
    return "\n".join(l for i, l in enumerate(lines) if i not in drop)


def check(new_src, base_src):
    r = compare("EnterTick rebuilt vs base", func_text(base_src, "EnterTick"), rebuild(new_src))
    r |= compare("rest of training_native_entry.h", rest(base_src), rest(cached_text(SPLIT, REL)))
    return r


def main():
    rev = sys.argv[1] if len(sys.argv) > 1 else BASE
    base_src = base_text(rev, REL)
    new_src = (TRAINING / "src/training/training_native_entry.h").read_text(encoding="utf-8")
    names = [nm for nm, _, _ in functions(new_src)]
    assert all(names.count(h) == 1 for h in HELPERS + ["EnterTick"]), "helper missing or duplicated"
    fail = check(new_src, base_src)
    # tamper checks: one constant changed in a helper must be caught
    for name, old, new in (("EnterNativeLive", "4000", "4001"), ("EnterWaitOrFallback", "15000u", "15001u"),
                           ("EnterTickGate", "300000", "300001")):
        f = func_text(new_src, name)
        assert old in f, (name, old)
        bad = new_src.replace(f, f.replace(old, new, 1))
        print(f"tamper {name} {old}->{new}: ", end="")
        if check(bad, base_src) == 0:
            print("NOT DETECTED")
            fail = 1
    print("PASS" if not fail else "FAIL")
    return fail


if __name__ == "__main__":
    _os = __import__("os"); _t = _os.path.dirname(_os.path.abspath(__file__))  # binding gate (#162364)
    sys.path.insert(0, _os.path.join(_t, "..", "..", "shared"))
    from split_bind import gated_exit  # noqa: E402
    gated_exit(main(), next((a for a in sys.argv[1:] if not a.startswith("-")), BASE), ".", ["mod/Nioh3Training/src"], cwd=_os.path.join(_t, "..", "..", ".."))
