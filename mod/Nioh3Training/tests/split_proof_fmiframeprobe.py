"""rw/tr-fmiframeprobe-160754 proof: FmIFrameProbe (frame_meter_game.h) split into 2 helpers.

Glue undone by the rebuild (nothing else):
- FmiStDiff: the IFRAMEST `{ ... }` block (IFrameProbe 2 status / ctrl diff), its body verbatim.
- FmiObDiff: the IFRAMEOB v2 `{ ... }` block (IFrameProbe 2 hurtbox object diff), its body verbatim.
Each call line becomes `{ <helper body> }` again. The blocks have no return and their statics are block-scope, so they become the
helper's function-scope statics (one call site each: same storage, same lifetime). Each call must pass exactly the helper's
parameter names in order (checked). The rebuilt FmIFrameProbe must equal base token for token; the rest of the file is unchanged.
Usage: python3 tests/split_proof_fmiframeprobe.py [base-rev, default BASE 61f382796 (the claim commit 2fe42fa2)]
"""
import re
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from split_proof_lib import TRAINING, base_text, compare, func_text, functions  # noqa: E402
BASE = "61f382796"

REL = "mod/Nioh3Training/src/frame_meter/frame_meter_game.h"
MAIN = "FmIFrameProbe"
HELPERS = ["FmiStDiff", "FmiObDiff"]


def rebuild(src):
    out = []
    for l in func_text(src, MAIN).split("\n"):
        m = re.match(r"\s*(" + "|".join(HELPERS) + r")\(", l)
        out += ["{"] + func_text(src, m.group(1)).split("\n")[1:-1] + ["}"] if m else [l]
    return "\n".join(out)


def rest(src):
    lines = src.split("\n")
    drop = set()
    for nm, a, b in functions(src):
        if nm in HELPERS or nm == MAIN:
            drop.update(range(a - 1, b))
    return "\n".join(l for k, l in enumerate(lines) if k not in drop)


def binds(src, label):
    r = 0
    for nm in HELPERS:
        sig = func_text(src, nm).split("\n")[0]
        params = [p.split()[-1].lstrip("*") for p in sig[sig.index("(") + 1:sig.rindex(")")].split(",")]
        calls = re.findall(r"\b" + nm + r"\(([^;]*)\);", func_text(src, MAIN))
        got = [[a.strip() for a in c.split(",")] for c in calls]
        if got != [params]:
            print(f"{label} {nm} call args {got} != params {params}"); r = 1
    return r


def check(src, base_src, label):
    r = binds(src, label)
    r |= compare(f"{label} {MAIN}", func_text(base_src, MAIN), rebuild(src))
    r |= compare(f"{label} rest of file", rest(base_src), rest(src))
    return r


rev = sys.argv[1] if len(sys.argv) > 1 else BASE
base_src = base_text(rev, REL)
new_src = (TRAINING / "src/frame_meter/frame_meter_game.h").read_text(encoding="utf-8")


LATER = [("split_proof_162636", 1),  # FmThread -> FmThreadWant (merged after this proof's base)
         ("split_proof_162722", 2)]  # FmFlagInstall -> FmFlagStub/FmFlagPatch
# (proof module, index of the helper name in its SPLITS call tuples)


def fold(src, base):
    """Later splits in the same file: rebuild each with that proof's own rules, require it token-identical to the same function
    in this proof's base, then put the base text back and drop its helpers, so the rest-of-file check compares like with like
    (same approach as split_proof_nftick). A later split that does not rebuild to base is a FAIL, not skipped."""
    import importlib
    from split_proof_lib import tokens
    src = src.replace("\r\n", "\n")
    for mod, hi in LATER:
        later = importlib.import_module(mod)
        for f, fn, calls in later.SPLITS:
            if f != "frame_meter_game.h":
                continue
            if tokens(later.rebuild(src, fn, calls)) != tokens(func_text(base, fn)):
                raise SystemExit(f"fold {mod}: rebuilt {fn} differs from base {fn}: FAIL")
            src = src.replace(func_text(src, fn), func_text(base, fn))
            for c in calls:
                h = func_text(src, c[hi])
                assert src.count(h + "\n") == 1, c[hi]
                src = src.replace(h + "\n", "", 1)
    return src


new_src = fold(new_src, base_src.replace("\r\n", "\n"))
bad = check(new_src, base_src, "split")
for old, new in [("FmiStDiff(actor, ctrl, act, t);", "FmiStDiff(actor, ctrl, act, t);\n    FmiStDiff(actor, ctrl, act, t);"),
                 ("FmiStDiff(actor, ctrl, act, t);\n    FmiObDiff(actor, act, t);", "FmiObDiff(actor, act, t);\n    FmiStDiff(actor, ctrl, act, t);"),
                 ("FmiStDiff(actor, ctrl, act, t);", "FmiStDiff(ctrl, actor, act, t);"),
                 ("if (nch && perDodge < 150)", "if (nch && perDodge < 151)"),
                 ("if (g_cfg_ifp >= 2 && act >= 10000 && act < 10200 && stlines < 2500", "if (g_cfg_ifp >= 2 && act >= 10000 && act < 10200 && stlines < 2501"),
                 ("if (!ok) have = 0;", "if (!ok) have = 1;"),
                 ("if (lines >= 3000)", "if (lines >= 3001)")]:
    assert new_src.count(old) == 1, old
    if not check(new_src.replace(old, new), base_src, f"tamper {old[:40]!r}"):
        print(f"tamper {old!r} NOT detected"); bad = 1
print("PASS" if not bad else "FAIL")
_os = __import__("os"); _t = _os.path.dirname(_os.path.abspath(__file__))  # binding gate (#162364)
sys.path.insert(0, _os.path.join(_t, "..", "..", "shared"))
from split_bind import gated_exit  # noqa: E402
gated_exit(1 if bad else 0, next((a for a in sys.argv[1:] if not a.startswith("-")), BASE), ".", ["mod/Nioh3Training/src"], cwd=_os.path.join(_t, "..", "..", ".."))
