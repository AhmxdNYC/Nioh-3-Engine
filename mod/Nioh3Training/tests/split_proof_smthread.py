"""rw/tr-smthread-160652 proof: SmThread (style_meter_game.h) split into 3 helpers.

Glue undone by the rebuild (nothing else):
- SmThreadPlace(cr, o, g, cv): the meter-placement lines (default place comment .. `RECT want_r = {...}`), verbatim, ends
  with `return want_r;`; called as `RECT want_r = SmThreadPlace(cr, o, g, cv);`.
- SmThreadFrame: `SmDrawSt st; memset(...)` .. the combo/milestone block, verbatim (its static locals move with it); opens
  with `float eased = *easedIo;`, ends with `*stOut = st; *easedIo = eased;`; called as `SmDrawSt st; SmThreadFrame(&st, ...);`.
- SmThreadDraw: `const int anim = ...` .. the redraw / keep-alive branch, verbatim (its static locals move with it); opens
  with `int shown = *shownIo, ...; RECT last = *lastIo;`, ends writing those four back.
Helpers take the SmThread locals they read as parameters of the same name; bodies are one indent level shallower.
The rebuilt SmThread must equal base SmThread token for token, and the rest of the file must be unchanged.
Usage: python3 tests/split_proof_smthread.py [base-rev, default BASE 03df89b3c (the claim commit 03df89b3)]
"""
import re
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from split_proof_lib import TRAINING, base_text, cached_text, compare, func_text, functions  # noqa: E402
# Pinned (#161198): BASE is the fixed pre-split revision. Later splits in the same file change the rest of it, so
# the rest-of-file check compares the file at this split's own commit SPLIT; the function check runs on the tip.
BASE = "03df89b3c"
SPLIT = "cc394e96"

REL = "mod/Nioh3Training/src/style_meter/style_meter_game.h"
HELPERS = ["SmThreadPlace", "SmThreadFrame", "SmThreadDraw"]
PRO = {"SmThreadFrame": ["    float eased = *easedIo;"],
       "SmThreadDraw": ["    int shown = *shownIo, lastRank = *lastRankIo, lastGauge = *lastGaugeIo; RECT last = *lastIo;"]}
EPI = {"SmThreadPlace": ["    return want_r;"], "SmThreadFrame": ["    *stOut = st; *easedIo = eased;"],
       "SmThreadDraw": ["    *shownIo = shown; *lastIo = last; *lastRankIo = lastRank; *lastGaugeIo = lastGauge;"]}


def body(src, name):
    lines = func_text(src, name).split("\n")
    i = next(k for k, l in enumerate(lines) if l.rstrip().endswith("{"))  # signature may span lines
    b = lines[i + 1:-1]
    p, e = PRO.get(name, []), EPI.get(name, [])
    assert b[:len(p)] == p and b[len(b) - len(e):] == e, name
    return b[len(p):len(b) - len(e)]


def rebuild(src):
    out = []
    for l in func_text(src, "SmThread").split("\n"):
        m = re.match(r"\s*(?:RECT want_r = |SmDrawSt st; )?(SmThread\w+)\(", l)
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
    r = compare(f"{label} SmThread", func_text(base_src, "SmThread"), rebuild(src))
    r |= compare(f"{label} rest of file", base_src.replace(func_text(base_src, "SmThread"), ""),
                 rest(cached_text(SPLIT, REL)).replace(func_text(cached_text(SPLIT, REL), "SmThread"), ""))
    return r


rev = sys.argv[1] if len(sys.argv) > 1 else BASE
base_src = base_text(rev, REL)
new_src = (TRAINING / "src/style_meter/style_meter_game.h").read_text(encoding="utf-8")
bad = check(new_src, base_src, "split")
for old, new in [("cr.right * SM_DEF_X / 1000", "cr.right * SM_DEF_X / 999"), ("ma < 2200 ? 1.f", "ma < 2201 ? 1.f"),
                 ("st.mileMs < 2300", "st.mileMs < 2301"), ("Sleep(33);", "Sleep(34);")]:
    assert new_src.count(old) == 1, old
    if not check(new_src.replace(old, new), base_src, f"tamper {old!r}"):
        print(f"tamper {old!r} NOT detected"); bad = 1
print("PASS" if not bad else "FAIL")
_os = __import__("os"); _t = _os.path.dirname(_os.path.abspath(__file__))  # binding gate (#162364)
sys.path.insert(0, _os.path.join(_t, "..", "..", "shared"))
from split_bind import gated_exit  # noqa: E402
gated_exit(1 if bad else 0, next((a for a in sys.argv[1:] if not a.startswith("-")), BASE), ".", ["mod/Nioh3Training/src"], cwd=_os.path.join(_t, "..", "..", ".."))
