"""rw/tr-smcompose-160502 proof: SmCompose (style_meter_draw.h) split into 4 helpers.

Glue undone by the rebuild (nothing else):
- SmComposeSprites: the `if (g_sm_atlas_dc) {` block body; opens with `int y = *yIo, gaugeBottom, barX, barY, barW, barH;`
  and ends with the line writing those six back (`*yIo = y; ...`). Called as SmComposeSprites(..., &y, &gaugeBottom, ...).
- SmComposeText: the `} else {` block body; opens with `int gaugeBottom;`, ends with `return gaugeBottom;`, called as
  `gaugeBottom = SmComposeText(...);`.
- SmComposePops / SmComposeCombo: the pop-up and combo `if` block bodies, verbatim.
Helpers take the SmCompose locals they read (w, h, g, rank, unit, mid, right, y, gaugeBottom) as parameters of the same name.
The rebuilt SmCompose must equal base SmCompose token for token, and the rest of the file must be unchanged.
Usage: python3 tests/split_proof_smcompose.py [base-rev, default BASE c03ea13ef = c03ea13e (HEAD~1 is the empty claim commit)]
"""
import re
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from split_proof_lib import TRAINING, base_text, cached_text, compare, func_text, functions, tokens  # noqa: E402
# Pinned (#161198): BASE is the fixed pre-split revision. Later splits in the same file change the rest of it, so
# the rest-of-file check compares the file at this split's own commit SPLIT; the function check runs on the tip.
BASE = "c03ea13ef"
SPLIT = "f596d097"

REL = "mod/Nioh3Training/src/style_meter/style_meter_draw.h"
HELPERS = ["SmComposeSprites", "SmComposeText", "SmComposePops", "SmComposeCombo"]
PRO = {"SmComposeSprites": "    int y = *yIo, gaugeBottom, barX, barY, barW, barH;", "SmComposeText": "    int gaugeBottom;"}
EPI = {"SmComposeSprites": "    *yIo = y; *gaugeBottomOut = gaugeBottom; *barXOut = barX; *barYOut = barY; *barWOut = barW; *barHOut = barH;",
       "SmComposeText": "    return gaugeBottom;"}


def body(src, name):
    lines = func_text(src, name).split("\n")
    i = next(k for k, l in enumerate(lines) if l.rstrip().endswith("{"))  # signature may span lines
    b = lines[i + 1:-1]
    if name in PRO:
        assert b[0] == PRO[name] and b[-1] == EPI[name], name
        b = b[1:-1]
    return b


def rebuild(src):
    out = []
    for l in func_text(src, "SmCompose").split("\n"):
        m = re.match(r"\s*(?:gaugeBottom = )?(SmCompose\w+)\(", l)
        out += body(src, m.group(1)) if m else [l]
    return "\n".join(out)


def rest(src):
    lines = src.split("\n")
    drop = set()
    for nm, a, b in functions(src):
        if nm in HELPERS:
            a = next(k for k in range(a, a - 4, -1) if lines[k - 1].startswith("static "))  # multi-line signature
            drop.update(range(a - 1, b))
    return "\n".join(l for k, l in enumerate(lines) if k not in drop)


def check(src, base_src, label):
    r = compare(f"{label} SmCompose", func_text(base_src, "SmCompose"), rebuild(src))
    r |= compare(f"{label} rest of file", base_src.replace(func_text(base_src, "SmCompose"), ""),
                 rest(cached_text(SPLIT, REL)).replace(func_text(cached_text(SPLIT, REL), "SmCompose"), ""))
    return r


rev = sys.argv[1] if len(sys.argv) > 1 else BASE
base_src = base_text(rev, REL)
new_src = (TRAINING / "src/style_meter/style_meter_draw.h").read_text(encoding="utf-8")
bad = check(new_src, base_src, "split")
for old, new in [("0xFFD27Au, a);", "0xFFD27Bu, a);"), ("c->cp * 0.08f", "c->cp * 0.09f"), ("g->pad / 3;", "g->pad / 2;")]:
    assert new_src.count(old) == 1, old
    if not check(new_src.replace(old, new), base_src, f"tamper {old!r}"):
        print(f"tamper {old!r} NOT detected"); bad = 1
print("PASS" if not bad else "FAIL")
_os = __import__("os"); _t = _os.path.dirname(_os.path.abspath(__file__))  # binding gate (#162364)
sys.path.insert(0, _os.path.join(_t, "..", "..", "shared"))
from split_bind import gated_exit  # noqa: E402
gated_exit(1 if bad else 0, next((a for a in sys.argv[1:] if not a.startswith("-")), BASE), ".", ["mod/Nioh3Training/src"], cwd=_os.path.join(_t, "..", "..", ".."))
