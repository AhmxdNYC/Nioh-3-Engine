"""rw/tr-srcomposebase-160652 proof: SrComposeBase (style_result_draw.h) split into 4 helpers.

Glue undone by the rebuild (nothing else):
- `#define SRX(v) ...` moved from SrComposeBase's second body line to just above SrBasePanel (the helpers use it);
  the `#undef SRX` stays at the end of SrComposeBase.
- SrBasePanel / SrBaseScore / SrBaseBars / SrBaseStats: four consecutive slices of the body, verbatim and in order.
  SrBaseBars opens with `char b[160];` (SrBaseScore declares its own b, as the original did at that line).
- Every helper takes (ref, px, W, H, k, r): the SrComposeBase locals and parameters of the same name.
The rebuilt SrComposeBase must equal base SrComposeBase token for token, and the rest of the file must be unchanged.
Usage: python3 tests/split_proof_srcomposebase.py [base-rev, default BASE 03df89b3c (the claim commit 03df89b3)]
"""
import re
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from split_proof_lib import TRAINING, base_text, compare, func_text  # noqa: E402
BASE = "03df89b3c"

REL = "mod/Nioh3Training/src/style_meter/style_result_draw.h"
HELPERS = ["SrBasePanel", "SrBaseScore", "SrBaseBars", "SrBaseStats"]
DEFINE = "#define SRX(v) ((int)((v) * k + 0.5f))"
PRO = {"SrBaseBars": "    char b[160];"}


def body(src, name):
    lines = func_text(src, name).split("\n")
    b = lines[1:-1]
    if name in PRO:
        assert b[0] == PRO[name], name
        b = b[1:]
    return b


def rebuild(src):
    lines = func_text(src, "SrComposeBase").split("\n")
    out = lines[:2] + [DEFINE]
    for l in lines[2:]:
        m = re.match(r"\s*(SrBase\w+)\(ref, px, W, H, k, r\);$", l)
        out += body(src, m.group(1)) if m else [l]
    return "\n".join(out)


def rest(src):
    a = src.index(DEFINE + "\n")
    assert src.index(DEFINE) == a and src[a:].split("\n")[2].startswith("static void SrBasePanel(")
    end = src.index("\n}\n", src.index("static void SrBaseStats(")) + 3
    return src[:a] + src[end:]


def check(src, base_src, label):
    r = compare(f"{label} SrComposeBase", func_text(base_src, "SrComposeBase"), rebuild(src))
    r |= compare(f"{label} rest of file", base_src.replace(func_text(base_src, "SrComposeBase"), ""),
                 rest(src).replace(func_text(src, "SrComposeBase"), ""))
    return r


rev = sys.argv[1] if len(sys.argv) > 1 else BASE
base_src = base_text(rev, REL)
new_src = (TRAINING / "src/style_meter/style_result_draw.h").read_text(encoding="utf-8")
bad = check(new_src, base_src, "split")
for old, new in [("SRX(17) + (SRX(23) - fp)", "SRX(18) + (SRX(23) - fp)"), ("r->score >= 6.995f", "r->score >= 6.996f"),
                 ("bh / 3, 0xFFFFFFu, 40)", "bh / 3, 0xFFFFFFu, 41)"), ("SRX(422 + row * 28)", "SRX(423 + row * 28)")]:
    assert new_src.count(old) == 1, old
    if not check(new_src.replace(old, new), base_src, f"tamper {old!r}"):
        print(f"tamper {old!r} NOT detected"); bad = 1
print("PASS" if not bad else "FAIL")
_os = __import__("os"); _t = _os.path.dirname(_os.path.abspath(__file__))  # binding gate (#162364)
sys.path.insert(0, _os.path.join(_t, "..", "..", "shared"))
from split_bind import gated_exit  # noqa: E402
gated_exit(1 if bad else 0, next((a for a in sys.argv[1:] if not a.startswith("-")), BASE), ".", ["mod/Nioh3Training/src"], cwd=_os.path.join(_t, "..", "..", ".."))
