"""rw/tr-smdispstep-160687 proof: SmDispStep (style_displace.h) split into 6 ordered phase helpers.

Glue undone by the rebuild (nothing else):
- SmDispUse(d, in, t); SmDispTrack(d, c, o, in);: void blocks of statements, spliced back verbatim.
- `{ const int e = SmDispEvade(...); if (e >= 0) return e; }` / `{ const int w = SmDispWindow(...); if (w >= 0) return w; }`: the helper
  holds the original statements (its early `return SmDispEnd(...)` / `return q` untouched) plus a trailing `return -1;` meaning "no early
  return" (SmDispEnd / SmDispJudge results are >= 0); the rebuild splices the body back and drops that trailing `return -1;`.
- `r = SmDispFollow(d, c, o, in, t, mv, r);`: the helper takes r by value (same name), runs the original if / else-if chain and ends
  `return r;`; the rebuild splices the body back and drops that trailing `return r;`.
- `return SmDispTail(d, c, o, in, t, r);`: the helper holds the original last statements incl. their returns; spliced back verbatim.
The rebuilt SmDispStep must equal base SmDispStep token for token, and the rest of the file must be unchanged.
Usage: python3 tests/split_proof_smdispstep.py [base-rev, default BASE 6b896a9cd]
       python3 tests/split_proof_smdispstep.py --tamper   (self-check: one constant changed in two helpers must DIFFER)
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from split_proof_lib import TRAINING, base_text, compare, func_text, functions, tokens  # noqa: E402
BASE = "6b896a9cd"

REL = "mod/Nioh3Training/src/style_meter/style_displace.h"
args = [a for a in sys.argv[1:] if a != "--tamper"]
rev = args[0] if args else BASE
base_src = base_text(rev, REL)
new_src = (TRAINING / "src/style_meter/style_displace.h").read_text(encoding="utf-8")
HELPERS = ["SmDispUse", "SmDispEvade", "SmDispFollow", "SmDispTrack", "SmDispWindow", "SmDispTail"]
# call line -> (helper, trailing line of the helper body to drop, or None)
CALLS = {
    "SmDispUse(d, in, t);": ("SmDispUse", None),
    "SmDispTrack(d, c, o, in);": ("SmDispTrack", None),
    "{ const int e = SmDispEvade(d, c, o, in, t, mv); if (e >= 0) return e; }": ("SmDispEvade", "return -1;"),
    "r = SmDispFollow(d, c, o, in, t, mv, r);": ("SmDispFollow", "return r;"),
    "{ const int w = SmDispWindow(d, c, o, in, t); if (w >= 0) return w; }": ("SmDispWindow", "return -1;"),
    "return SmDispTail(d, c, o, in, t, r);": ("SmDispTail", None),
}


def rebuild(src):
    used = []
    lines = func_text(src, "SmDispStep").split("\n")
    out = []
    for l in lines:
        s = l.strip()
        if s in CALLS:
            h, drop = CALLS[s]
            used.append(h)
            b = func_text(src, h).split("\n")[1:-1]  # without signature and closing brace
            if drop:
                assert b[-1].strip() == drop, (h, b[-1])
                b = b[:-1]
            out += b
        else:
            out.append(l)
    assert sorted(used) == sorted(HELPERS), used
    return "\n".join(out)


def without(src, names):
    for n in names:
        src = src.replace(func_text(src, n), "")
    return src


def check(src):
    rc = compare("SmDispStep rebuilt vs " + rev, func_text(base_src, "SmDispStep"), rebuild(src))
    rest_new = without(src, HELPERS + ["SmDispStep"])
    rest_base = without(base_src, ["SmDispStep"])
    # the one comment line introducing the helpers is not code (comments are ignored by tokens())
    same = tokens(rest_new) == tokens(rest_base)
    print("rest of style_displace.h:", f"IDENTICAL ({len(tokens(rest_new))} tokens)" if same else "DIFFER")
    print("helpers:", len([n for n, _, _ in functions(src) if n in HELPERS]), "of", len(HELPERS))
    return rc or (0 if same else 1)


if "--tamper" in sys.argv:
    bad = 0
    for name, a, b in [("SmDispEvade", "ev >= (d->sListed", "ev > (d->sListed"), ("SmDispTail", "t > d->tClose", "t >= d->tClose")]:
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
