"""rw/tr-drilltick-160709 proof: DrillTick (drill.h) split into 2 helpers.

Glue undone by the rebuild (nothing else):
- DrTickIdle: the body of DrillTick's `if (g_dr.phase == 0) {...}` block, verbatim, minus its final `return;`, which stays in
  DrillTick right after the call (`if (g_dr.phase == 0) { DrTickIdle(...); return; }`). The block's inner `return;` now leaves
  the helper and then DrillTick through that return: same control flow.
- DrTickUnseen: the same for the `if (!g_dr.seen) {...}` block.
Each call passes exactly the helper's parameter names in order (checked), which are DrillTick locals of the same type
(chr/id/cur uint32_t, now DWORD, gap int). The rebuild puts each helper body in place of its call statement.
The rebuilt DrillTick must equal base DrillTick token for token, and the rest of the file must be unchanged.
Usage: python3 tests/split_proof_drilltick.py [base-rev, default BASE 10cbcebf4 (the claim commit 10cbcebf)]
"""
import re
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from split_proof_lib import TRAINING, base_text, compare, func_text, functions  # noqa: E402
BASE = "10cbcebf4"

REL = "mod/Nioh3Training/src/training/drill.h"
TOP = "DrillTick"
HELPERS = ["DrTickIdle", "DrTickUnseen"]


def params(src, nm):
    sig = func_text(src, nm).split("\n")[0]
    return [p.split()[-1] for p in sig[sig.index("(") + 1:sig.rindex(")")].split(",")]


def binds(src, label):
    r = 0
    for nm in HELPERS:
        got = [[a.strip() for a in c.split(",")] for c in re.findall(r"\b" + nm + r"\(([^;]*)\);", func_text(src, TOP))]
        if got != [params(src, nm)]:
            print(f"{label} {nm} call args {got} != params {params(src, nm)}"); r = 1
    return r


def rebuild(src):
    t = func_text(src, TOP)
    for nm in HELPERS:
        body = "\n".join(func_text(src, nm).split("\n")[1:-1])
        t = re.sub(r"\b" + nm + r"\([^;]*\);", lambda _m: body, t)
    return t


def rest(src):
    lines = src.split("\n")
    drop = set()
    for nm, a, b in functions(src):
        if nm in HELPERS:
            drop.update(range(a - 1, b))
    return "\n".join(l for k, l in enumerate(lines) if k not in drop)


def check(src, base_src, label):
    r = binds(src, label)
    r |= compare(f"{label} {TOP}", func_text(base_src, TOP), rebuild(src))
    r |= compare(f"{label} rest of file", base_src.replace(func_text(base_src, TOP), ""),
                 rest(src).replace(func_text(src, TOP), ""))
    return r


rev = sys.argv[1] if len(sys.argv) > 1 else BASE
base_src = base_text(rev, REL)
new_src = (TRAINING / "src" / "drill.h").read_text(encoding="utf-8")
bad = check(new_src, base_src, "split")
for old, new in [("DrTickIdle(chr, id, cur, now, gap); return; }", "DrTickIdle(chr, id, cur, now, gap); }"),
                 ("DrTickIdle(chr, id, cur, now, gap);", "DrTickIdle(chr, chr, cur, now, gap);"),
                 ("DrTickUnseen(chr, id, cur, now);", "DrTickUnseen(chr, id, cur, now - 1);"),
                 ("if (now - g_dr.tForce < 500) return;", "if (now - g_dr.tForce < 501) return;"),
                 ("g_dr.phase = 1; g_dr.tForce = now; g_dr.before = cur;", "g_dr.phase = 1; g_dr.before = cur; g_dr.tForce = now;"),
                 ("if (g_dr.fails >= 3) {", "if (g_dr.fails >= 2) {"),
                 ("    if (!g_dr.seen) { DrTickUnseen", "    if (g_dr.seen) { DrTickUnseen")]:
    assert new_src.count(old) == 1, old
    if not check(new_src.replace(old, new), base_src, f"tamper {old[:40]!r}"):
        print(f"tamper {old!r} NOT detected"); bad = 1
print("PASS" if not bad else "FAIL")
_os = __import__("os"); _t = _os.path.dirname(_os.path.abspath(__file__))  # binding gate (#162364)
sys.path.insert(0, _os.path.join(_t, "..", "..", "shared"))
from split_bind import gated_exit  # noqa: E402
gated_exit(1 if bad else 0, next((a for a in sys.argv[1:] if not a.startswith("-")), BASE), ".", ["mod/Nioh3Training/src"], cwd=_os.path.join(_t, "..", "..", ".."))
