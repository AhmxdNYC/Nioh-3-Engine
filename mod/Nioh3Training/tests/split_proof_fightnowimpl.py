"""rw/tr-fightnowimpl-160763 proof: FightNowImpl (training_crossworld.h) split into 5 helpers.

Glue undone by the rebuild (nothing else):
- FightNowNative: `if (NativeFirst(nativeRow)) return FightNowNative(nativeRow);` <-> the if block body, verbatim.
- FightNowXworld: `int xw = FightNowXworld(mission); if (xw >= 0) return xw;` <-> the two cross-world ifs; the helper ends
  with `return -1;` (fall through), every other return inside is verbatim.
- FightNowFallback: `int fq = FightNowFallback(&r, &sequenceRow); if (fq >= 0) return fq;` <-> the `if (g_native_fallback)` block.
  r comes in as ArenaRow** pr (local copy `ArenaRow* r = *pr;`, written back with `*pr = r;` right after r is reassigned);
  sequenceRow is a pointer (`*sequenceRow = *r`, `sequenceRow->x`, `r = sequenceRow`) instead of the caller's struct.
- FightNowFell / FightNowAnchor: `if (cond) return H(args);` <-> `if (cond) { body }`.
Each call must pass exactly the helper's parameter names in order (checked; pr/sequenceRow as &r/&sequenceRow).
The rebuilt FightNowImpl must equal base token for token, and the rest of the file must be unchanged.
Usage: python3 tests/split_proof_fightnowimpl.py [base-rev, default BASE 0a6e72809]
"""
import re
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from split_proof_lib import TRAINING, base_text, compare, func_text, functions  # noqa: E402
BASE = "0a6e72809"

REL = "mod/Nioh3Training/src/training/training_crossworld.h"
HELPERS = ["FightNowNative", "FightNowXworld", "FightNowFallback", "FightNowFell", "FightNowAnchor"]
FN = "FightNowImpl"


def body(src, name):
    b = func_text(src, name).split("\n")[1:-1]
    if name in ("FightNowXworld", "FightNowFallback"):
        assert b[-1].strip() == "return -1;"
        b = b[:-1]
    if name == "FightNowFallback":
        assert b[0].strip() == "ArenaRow* r = *pr;"
        b = b[1:]
        b = [l.replace(" *pr = r;", "").replace("*sequenceRow = *r;", "sequenceRow = *r;").replace("sequenceRow->", "sequenceRow.")
              .replace("r = sequenceRow;", "r = &sequenceRow;") for l in b]
    return b


def rebuild(src):
    out = []
    for l in func_text(src, FN).split("\n"):
        m = re.search(r"\b(FightNow(?:Native|Xworld|Fallback|Fell|Anchor))\(", l)
        if not m:
            out.append(l)
            continue
        nm = m.group(1)
        if nm in ("FightNowXworld", "FightNowFallback"):
            out += body(src, nm)
        else:
            out += [l[:l.index(" return " + nm)] + " {"] + body(src, nm) + ["}"]
    return "\n".join(out)


def rest(src):
    lines = src.split("\n")
    drop = set()
    for nm, a, b in functions(src):
        if nm in HELPERS:
            drop.update(range(a - 1, b))
    return "\n".join(l for k, l in enumerate(lines) if k not in drop)


def binds(src, label):
    r = 0
    fn = func_text(src, FN)
    amp = {"pr": "&r", "sequenceRow": "&sequenceRow"}
    for nm in HELPERS:
        sig = func_text(src, nm).split("\n")[0]
        params = [p.split()[-1].lstrip("*") for p in sig[sig.index("(") + 1:sig.rindex(")")].split(",")]
        want = [amp.get(p, p) if nm == "FightNowFallback" else p for p in params]
        calls = re.findall(r"\b" + nm + r"\(([^;]*?)\)\s*;", fn)
        got = [[a.strip() for a in c.split(",")] for c in calls]
        if got != [want]:
            print(f"{label} {nm} call args {got} != params {want}"); r = 1
    for g in ("int xw = FightNowXworld(mission); if (xw >= 0) return xw;",
              "int fq = FightNowFallback(&r, &sequenceRow); if (fq >= 0) return fq;"):
        if fn.count(g) != 1:
            print(f"{label} glue line missing/changed: {g}"); r = 1
    if func_text(src, "FightNowFallback").count("r = sequenceRow; *pr = r;") != 1:
        print(f"{label} write-back of r missing"); r = 1
    return r


def check(src, base_src, label):
    r = binds(src, label)
    r |= compare(f"{label} {FN}", func_text(base_src, FN), rebuild(src))
    r |= compare(f"{label} rest of file", base_src.replace(func_text(base_src, FN), ""),
                 rest(src).replace(func_text(src, FN), ""))
    return r


rev = sys.argv[1] if len(sys.argv) > 1 else BASE
base_src = base_text(rev, REL)
new_src = (TRAINING / "src/training/training_crossworld.h").read_text(encoding="utf-8")
bad = check(new_src, base_src, "split")
for old, new in [("float pp[4]; memcpy(pp, g_en.safe, sizeof pp);", "float pp[4]; memcpy(pp, g_en.safe, sizeof pp - 4);"),
                 ("sd <= g_cfg_bossdist * 3.0f", "sd <= g_cfg_bossdist * 2.0f"),
                 ("float k = g_cfg_bossdist / d, pp[4]; pp[0] = b[0] - dx * k;", "float k = g_cfg_bossdist / d, pp[4]; pp[0] = b[0] - dz * k;"),
                 ("FightNowAnchor(r, b, dx, dz, d);", "FightNowAnchor(r, b, dz, dx, d);"),
                 ("FightNowFallback(&r, &sequenceRow); if (fq >= 0) return fq;", "FightNowFallback(&r, &sequenceRow); if (fq > 0) return fq;"),
                 ("r = sequenceRow; *pr = r;", "r = sequenceRow;"),
                 ("int xw = FightNowXworld(mission); if (xw >= 0) return xw;", "int xw = FightNowXworld(mission); if (xw > 0) return xw;"),
                 ("if (NativeFirst(nativeRow)) return FightNowNative(nativeRow);", "if (!NativeFirst(nativeRow)) return FightNowNative(nativeRow);"),
                 ("if (g_np.armed || FallbackMulti()) TrainStop", "if (g_np.armed && FallbackMulti()) TrainStop")]:
    assert new_src.count(old) == 1, old
    if not check(new_src.replace(old, new), base_src, f"tamper {old[:40]!r}"):
        print(f"tamper {old!r} NOT detected"); bad = 1
print("PASS" if not bad else "FAIL")
_os = __import__("os"); _t = _os.path.dirname(_os.path.abspath(__file__))  # binding gate (#162364)
sys.path.insert(0, _os.path.join(_t, "..", "..", "shared"))
from split_bind import gated_exit  # noqa: E402
gated_exit(1 if bad else 0, next((a for a in sys.argv[1:] if not a.startswith("-")), BASE), ".", ["mod/Nioh3Training/src"], cwd=_os.path.join(_t, "..", "..", ".."))
