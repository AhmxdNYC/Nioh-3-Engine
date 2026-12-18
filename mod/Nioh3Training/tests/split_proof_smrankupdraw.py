"""rw/tr-smrankupdraw-160624 proof: SmRankUpDraw (style_meter_draw.h) split into 6 per-rank helpers (one per switch case).

Glue undone by the rebuild (nothing else):
- the switch's `case N: SmUpXxx(args); break;` lines become `case N: { <helper body> break; }` again (default likewise); inside a helper
  body `return;` (the old `break;` out of the switch) goes back to `break;`.
- each helper's prologue lines (`uint32_t* px = x->px;`, `const int w = x->w, h = x->h;`, `const float u = x->unit;`, `int rc[4] = {0, 0, 0, 0};`,
  `int ro[4];`) are dropped and the original single declaration line `uint32_t* px = ...; int rc[4] = {0, 0, 0, 0}, ro[4];` is put back
  in SmRankUpDraw before the `const float T` line.
The rebuilt SmRankUpDraw must equal base's token for token, and the rest of the file must be unchanged.
Usage: python3 tests/split_proof_smrankupdraw.py [base-rev, default BASE 0ba5f26a5 = rewrite/untangle 5485ade9]
       python3 tests/split_proof_smrankupdraw.py --tamper   (self-check: one constant changed in two helpers must DIFFER)
"""
import re
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from split_proof_lib import TRAINING, base_text, compare, func_text, functions, tokens  # noqa: E402
BASE = "0ba5f26a5"

REL = "mod/Nioh3Training/src/style_meter/style_meter_draw.h"
args = [a for a in sys.argv[1:] if a != "--tamper"]
rev = args[0] if args else BASE
base_src = base_text(rev, REL)
new_src = (TRAINING / "src/style_meter/style_meter_draw.h").read_text(encoding="utf-8")
HELPERS = ["SmUpClang", "SmUpDrawCut", "SmUpLightning", "SmUpKiBurst", "SmUpDash", "SmUpShatter"]
PROLOGUE = {"uint32_t* px = x->px;", "const int w = x->w, h = x->h;", "const float u = x->unit;", "int rc[4] = {0, 0, 0, 0};", "int ro[4];"}
DECL = "    uint32_t* px = x->px; const int w = x->w, h = x->h; const float u = x->unit; int rc[4] = {0, 0, 0, 0}, ro[4];"
CALL = re.compile(r"^(case \d+|default): (\w+)\(.*\); break;$")


def rebuild(src):
    def body(name):
        b = func_text(src, name).split("\n")[1:-1]  # without signature and closing brace
        return [re.sub(r"\breturn\s*;", "break;", l) for l in b if l.strip() not in PROLOGUE]
    out, used = [], []
    for l in func_text(src, "SmRankUpDraw").split("\n"):
        s = l.strip()
        m = CALL.match(s)
        if m:
            used.append(m.group(2))
            out += [f"    {m.group(1)}: {{"] + body(m.group(2)) + ["        break; }"]
        else:
            if s.startswith("const float T = "):
                out.append(DECL)
            out.append(l)
    assert used == HELPERS, used
    return "\n".join(out)


def without(src, names):
    for n in names:
        src = src.replace(func_text(src, n), "")
    return src


def check(src):
    rc = compare("SmRankUpDraw rebuilt vs " + rev, func_text(base_src, "SmRankUpDraw"), rebuild(src))
    rest_new, rest_base = without(src, HELPERS + ["SmRankUpDraw"]), without(base_src, ["SmRankUpDraw"])
    same = tokens(rest_new) == tokens(rest_base)
    print("rest of style_meter_draw.h:", f"IDENTICAL ({len(tokens(rest_new))} tokens)" if same else "DIFFER")
    print("helpers:", len([n for n, _, _ in functions(src) if n in HELPERS]), "of", len(HELPERS))
    return rc or (0 if same else 1)


if "--tamper" in sys.argv:
    bad = 0
    for name, a, b in [("SmUpDrawCut", "0.185f", "0.186f"), ("SmUpShatter", "e, 30, 0xE3BE25u", "e, 31, 0xE3BE25u")]:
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
