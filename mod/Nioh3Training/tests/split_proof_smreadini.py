"""rw/tr-smreadini-160394 proof: SmReadIni (style_meter_game.h) split into 10 helpers.

Glue undone by the rebuild (nothing else):
- each `SmReadIniX(ini);` / `SmReadIniX(ini, &v);` / `SmReadIniLogSummary();` call line in SmReadIni is replaced by that
  helper's body, in place (the helpers hold consecutive runs of the original statements, in order).
- helpers that fill a local config take it as `T* v` (v = c / dc / jc / gc): in their body `v->` is undone to `v.`
  and a bare `v` (was `&v`, e.g. SmDispCfgClamp(&dc)) back to `&v`.
- the helper definitions and their one-line `// SmReadIni part:` comments are removed.
The rebuilt SmReadIni must equal base SmReadIni token for token, and the whole rebuilt file must equal the base file.
Tamper check: changing one constant in one helper must make the comparison DIFFER.
Usage: python3 tests/split_proof_smreadini.py [base-rev, default BASE c03ea13ef]
"""
import re
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from split_proof_lib import TRAINING, base_text, cached_text, compare, func_text, functions  # noqa: E402
# Pinned (#161198): BASE is the fixed pre-split revision. Later splits in the same file change the rest of it, so
# the rest-of-file check compares the file at this split's own commit SPLIT; the function check runs on the tip.
BASE = "c03ea13ef"
SPLIT = "fb2dcf69"

REL = "mod/Nioh3Training/src/style_meter/style_meter_game.h"
rev = sys.argv[1] if len(sys.argv) > 1 else BASE
base_src = base_text(rev, REL)
new_src = (TRAINING / "src/style_meter/style_meter_game.h").read_text(encoding="utf-8")
HELPERS = ["SmReadIniHud", "SmReadIniPoints", "SmReadIniDecay", "SmReadIniBonus", "SmReadIniSoul", "SmReadIniRanks",
           "SmReadIniDisplace", "SmReadIniJump", "SmReadIniGap", "SmReadIniLogSummary"]
CALL = re.compile(r"^    (SmReadIni\w+)\((?:ini(?:, &(\w+))?)?\);$")


def rebuild(src):
    tick = func_text(src, "SmReadIni").split("\n")
    out = []
    for l in tick:
        m = CALL.match(l)
        if not m:
            out.append(l)
            continue
        name, v = m.group(1), m.group(2)
        assert name in HELPERS, name
        body = func_text(src, name).split("\n")[1:-1]
        if v:
            body = [re.sub(r"\b" + v + r"\b(?!->)", "&" + v, re.sub(r"\b" + v + "->", v + ".", x)) for x in body]
            body = [x.replace("&" + v + ".", v + ".") for x in body]  # `v.` itself is not a bare v
        out += body
    func = "\n".join(out)
    # whole file: drop helper definitions (+ their comment line), put the rebuilt SmReadIni in place
    lines = src.split("\n")
    spans = {nm: (a, b) for nm, a, b in functions(src)}
    drop = set()
    for nm in HELPERS:
        a, b = spans[nm]
        drop.update(range(a - 1, b + 1))  # comment line above + definition (1-based a..b -> 0-based a-1..b-1, plus a-2)
        drop.add(a - 2)
    a, b = spans["SmReadIni"]
    whole = []
    for i, l in enumerate(lines):
        if i == a - 1:
            whole.append(func)
        elif a - 1 < i <= b - 1 or i in drop:
            continue
        else:
            whole.append(l)
    return func, "\n".join(whole)


func, whole = rebuild(new_src)
rc = compare("SmReadIni rebuilt vs base", func_text(base_src, "SmReadIni"), func)
rc |= compare("style_meter_game.h rebuilt vs base", base_src, rebuild(cached_text(SPLIT, REL))[1])
# tamper checks: one constant in two different helpers must be caught
for name, old, new in [("SmReadIniBonus", "SM_COMBO_MAX", "SM_COMBO_INC"), ("SmReadIniJump", "SM_JUMP_ACTS) k", "SM_TMTM_IDS) k")]:
    t = func_text(new_src, name)
    assert old in t, (name, old)
    tf, _ = rebuild(new_src.replace(t, t.replace(old, new, 1)))
    if compare(f"tamper {name}", func_text(base_src, "SmReadIni"), tf) == 0:
        print(f"tamper {name}: NOT CAUGHT")
        rc = 1
_os = __import__("os"); _t = _os.path.dirname(_os.path.abspath(__file__))  # binding gate (#162364)
sys.path.insert(0, _os.path.join(_t, "..", "..", "shared"))
from split_bind import gated_exit  # noqa: E402
gated_exit(rc, next((a for a in sys.argv[1:] if not a.startswith("-")), BASE), ".", ["mod/Nioh3Training/src"], cwd=_os.path.join(_t, "..", "..", ".."))
