"""rw/tr-fmpaint-160652 proof: FmPaint (frame_meter_draw.h) split into 2 helpers.

Glue undone by the rebuild (nothing else):
- FmPaintReadout: the `if(oy) {` block body after its first line (`const FmSum* q=...`, which stays in FmPaint), verbatim;
  opens with `int panelW=*panelWIo,panelLeft=*panelLeftIo;`, ends writing both back.
- FmPaintRows: the row-style `else {` block body, verbatim except that FmPaint's static snapshots m / mp / ki come in as
  pointers of the same name, so each `&m` / `&mp` / `&ki` reads `m` / `mp` / `ki` (the rebuild puts the & back on every use;
  any other use would not match). Ends with `return oy;`, called as `oy=FmPaintRows(...);`.
Helpers take the FmPaint locals they read as parameters of the same name.
The rebuilt FmPaint must equal base FmPaint token for token, and the rest of the file must be unchanged.
Usage: python3 tests/split_proof_fmpaint.py [base-rev, default BASE 03df89b3c (the claim commit 03df89b3)]
"""
import re
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from split_proof_lib import TRAINING, base_text, cached_text, compare, func_text, functions  # noqa: E402
# Pinned (#161198): BASE is the fixed pre-split revision. Later splits in the same file change the rest of it, so
# the rest-of-file check compares the file at this split's own commit SPLIT; the function check runs on the tip.
BASE = "03df89b3c"
SPLIT = "456a4930"

REL = "mod/Nioh3Training/src/frame_meter/frame_meter_draw.h"
HELPERS = ["FmPaintReadout", "FmPaintRows"]
PRO = {"FmPaintReadout": ["    int panelW=*panelWIo,panelLeft=*panelLeftIo;"]}
EPI = {"FmPaintReadout": ["    *panelWIo=panelW; *panelLeftIo=panelLeft;"], "FmPaintRows": ["    return oy;"]}


def body(src, name):
    lines = func_text(src, name).split("\n")
    b = lines[1:-1]
    p, e = PRO.get(name, []), EPI.get(name, [])
    assert b[:len(p)] == p and b[len(b) - len(e):] == e, name
    b = b[len(p):len(b) - len(e)]
    if name == "FmPaintRows":
        b = [re.sub(r"\b(mp|m|ki)\b", r"&\1", l) for l in b]
    return b


def rebuild(src):
    out = []
    for l in func_text(src, "FmPaint").split("\n"):
        m = re.match(r"\s*(?:oy=)?(FmPaint\w+)\(", l)
        out += body(src, m.group(1)) if m else [l]
    return "\n".join(out)


def rest(src):
    lines = src.split("\n")
    drop = set()
    for nm, a, b in functions(src):
        if nm in HELPERS:
            drop.update(range(a - 1, b))
    return "\n".join(l for k, l in enumerate(lines) if k not in drop)


def check(src, base_src, label):
    r = compare(f"{label} FmPaint", func_text(base_src, "FmPaint"), rebuild(src))
    r |= compare(f"{label} rest of file", base_src.replace(func_text(base_src, "FmPaint"), ""),
                 rest(cached_text(SPLIT, REL)).replace(func_text(cached_text(SPLIT, REL), "FmPaint"), ""))
    return r


rev = sys.argv[1] if len(sys.argv) > 1 else BASE
base_src = base_text(rev, REL)
new_src = (TRAINING / "src/frame_meter/frame_meter_draw.h").read_text(encoding="utf-8")
bad = check(new_src, base_src, "split")
for old, new in [("int need=textW+pad*4;", "int need=textW+pad*5;"), ("\"I-FR\",RGB(240,243,249)", "\"I-FR\",RGB(240,243,248)"),
                 ("?RGB(138,92,255):FmColor(FM_EMPTY)", "?RGB(138,92,254):FmColor(FM_EMPTY)"), ("g_fm_fontPx=barH-2>9?barH-2:9;", "g_fm_fontPx=barH-2>9?barH-3:9;"),
                 ("FmPanel(dc,w,h,H,oy,m,who,", "FmPanel(dc,w,h,H,oy,mp,who,")]:
    assert new_src.count(old) == 1, old
    if not check(new_src.replace(old, new), base_src, f"tamper {old!r}"):
        print(f"tamper {old!r} NOT detected"); bad = 1
print("PASS" if not bad else "FAIL")
_os = __import__("os"); _t = _os.path.dirname(_os.path.abspath(__file__))  # binding gate (#162364)
sys.path.insert(0, _os.path.join(_t, "..", "..", "shared"))
from split_bind import gated_exit  # noqa: E402
gated_exit(1 if bad else 0, next((a for a in sys.argv[1:] if not a.startswith("-")), BASE), ".", ["mod/Nioh3Training/src"], cwd=_os.path.join(_t, "..", "..", ".."))
