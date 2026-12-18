"""rw/tr-fmpanel-160709 proof: FmPanel (frame_meter_draw.h) split into 2 helpers.

Glue undone by the rebuild (nothing else):
- FmPanelCells: the bar-cell `for(int i=0;i<FM_DISPLAY_CELLS;++i) {...}` loop, verbatim.
- FmPanelCounts: the run-count loop (from its `// Count each visible colour run` comment) plus the `if(kiStripe)` Ki pulse
  block, verbatim.
Each call must pass exactly the helper's parameter names in order (checked). Both get FmPanel's snapshot m as a pointer of the same name, so each `&m` reads `m` (the rebuild puts the & back on every
use; any other use of m would not match). They take the FmPanel locals they read as parameters of the same name.
The rebuilt FmPanel must equal base FmPanel token for token, and the rest of the file must be unchanged.
Usage: python3 tests/split_proof_fmpanel.py [base-rev, default BASE 10cbcebf4 (the claim commit 10cbcebf)]
"""
import re
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from split_proof_lib import TRAINING, base_text, cached_text, compare, func_text, functions  # noqa: E402
# Pinned (#161198): BASE is the fixed pre-split revision. Later splits in the same file change the rest of it, so
# the rest-of-file check compares the file at this split's own commit SPLIT; the function check runs on the tip.
BASE = "10cbcebf4"
SPLIT = "061737a0"

REL = "mod/Nioh3Training/src/frame_meter/frame_meter_draw.h"
HELPERS = ["FmPanelCells", "FmPanelCounts"]


def body(src, name):
    return [re.sub(r"\bm\b", "&m", l) for l in func_text(src, name).split("\n")[1:-1]]


def rebuild(src):
    out = []
    for l in func_text(src, "FmPanel").split("\n"):
        m = re.match(r"\s*(FmPanel\w+)\(", l)
        out += body(src, m.group(1)) if m else [l]
    return "\n".join(out)


def rest(src):
    lines = src.split("\n")
    drop = set()
    for nm, a, b in functions(src):
        if nm in HELPERS:
            drop.update(range(a - 1, b))
    return "\n".join(l for k, l in enumerate(lines) if k not in drop)


def binds(src, label):
    """Each call passes exactly the helper's parameter names, in order (m as &m): no swapped or substituted argument."""
    r = 0
    for nm in HELPERS:
        sig = func_text(src, nm).split("\n")[0]
        params = [p.split()[-1].lstrip("*") for p in sig[sig.index("(") + 1:sig.rindex(")")].split(",")]
        want = ["&m" if p == "m" else p for p in params]
        calls = re.findall(r"\b" + nm + r"\(([^;]*)\);", func_text(src, "FmPanel"))
        got = [[a.strip() for a in c.split(",")] for c in calls]
        if got != [want]:
            print(f"{label} {nm} call args {got} != params {want}"); r = 1
    return r


def check(src, base_src, label):
    r = binds(src, label)
    r |= compare(f"{label} FmPanel", func_text(base_src, "FmPanel"), rebuild(src))
    r |= compare(f"{label} rest of file", base_src.replace(func_text(base_src, "FmPanel"), ""),
                 rest(cached_text(SPLIT, REL)).replace(func_text(cached_text(SPLIT, REL), "FmPanel"), ""))
    return r


rev = sys.argv[1] if len(sys.argv) > 1 else BASE
base_src = base_text(rev, REL)
new_src = (TRAINING / "src/frame_meter/frame_meter_draw.h").read_text(encoding="utf-8")
bad = check(new_src, base_src, "split")
for old, new in [("if(c&FM_EDGE) FmFill(dc,x0+i*cw,by-2,1,barH+4", "if(c&FM_EDGE) FmFill(dc,x0+i*cw,by-2,1,barH+3"),
                 ("const int right=x0+(end-viewStart)*cw;", "const int right=x0+(end-viewStart)*cw+1;"),
                 ("FmCheck(dc,x0+i*cw,by,cw>3?cw-2:cw,barH);", "FmCheck(dc,x0+i*cw,by,cw>3?cw-1:cw,barH);"),
                 ("FmPanelCells(dc,&m,viewStart,kiStripe,noDmg,x0,by,cw,barH);", "FmPanelCells(dc,&m,viewStart,kiStripe,noDmg,x0,by,cw,barH);\n    int used2=used;"),
                 ("FmPanelCounts(dc,&m,viewStart,kiStripe,x0,by,", "FmPanelCounts(dc,&m,viewStart,kiStripe,by,x0,"),
                 ("const int nwin=kiStripe ? FmShowKiWin(m,end) : 0;", "const int nwin=kiStripe ? FmShowKiWin(m,first) : 0;"),
                 ("const int viewStart=used>FM_DISPLAY_CELLS?used-FM_DISPLAY_CELLS:0;", "const int viewStart=used>FM_DISPLAY_CELLS?used-FM_DISPLAY_CELLS:1;")]:
    assert new_src.count(old) == 1, old
    if not check(new_src.replace(old, new), base_src, f"tamper {old[:40]!r}"):
        print(f"tamper {old!r} NOT detected"); bad = 1
print("PASS" if not bad else "FAIL")
_os = __import__("os"); _t = _os.path.dirname(_os.path.abspath(__file__))  # binding gate (#162364)
sys.path.insert(0, _os.path.join(_t, "..", "..", "shared"))
from split_bind import gated_exit  # noqa: E402
gated_exit(1 if bad else 0, next((a for a in sys.argv[1:] if not a.startswith("-")), BASE), ".", ["mod/Nioh3Training/src"], cwd=_os.path.join(_t, "..", "..", ".."))
