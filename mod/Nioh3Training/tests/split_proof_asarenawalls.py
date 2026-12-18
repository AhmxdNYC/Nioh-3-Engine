"""rw/tr-asarenawalls-160589 proof: AsScriptArenaWalls (arena_walls.h) split into 5 helpers.

Glue undone by the rebuild (nothing else):
- AsFindStrPool(d, q, cs, &soff, &slen, &nstr): the string-pool for-loop. The helper opens with
  `size_t* soff = 0; uint16_t* slen = 0; unsigned nstr = 0;` (the caller's values at that point: all three are still
  their zero initialisers) and ends with `*soffOut = soff; *slenOut = slen; *nstrOut = nstr;`.
- AsDecodeEvents(...): the braced decode block `{ int cur = -1, ... while (...) {...} }`, body verbatim.
- inside the second braced block: AsMarkHelpers(fn, ns) = the flag for-loop; `nout = AsBossWalls(..., nout, cap);` = the
  stack walk ending in `free(stack);` (helper adds `return nout;`); `nout = AsKeepSwitchedOff(..., nout);` = the keep
  loop (helper adds `return keep;`, the original's `nout = keep;` follows).
The rebuilt AsScriptArenaWalls must equal base token for token, and the rest of the file must be unchanged.
Usage: python3 tests/split_proof_asarenawalls.py [base-rev, default BASE 680b31d1e = rewrite/untangle ac7a632c]
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from split_proof_lib import TRAINING, base_text, compare, func_text, functions  # noqa: E402
BASE = "680b31d1e"

REL = "mod/Nioh3Training/src/arena/arena_walls.h"
HELPERS = ["AsFindStrPool", "AsDecodeEvents", "AsMarkHelpers", "AsBossWalls", "AsKeepSwitchedOff"]


def body(src, name):
    return func_text(src, name).split("\n")[1:-1]


def strip_sig(src, name):
    """body without a multi-line signature: drop leading lines until the one ending the signature with '{'."""
    lines = func_text(src, name).split("\n")
    k = next(i for i, l in enumerate(lines) if l.rstrip().endswith("{"))
    return lines[k + 1:-1]


def rebuild(src):
    out = []
    for l in func_text(src, "AsScriptArenaWalls").split("\n"):
        s = l.strip()
        if s == "AsFindStrPool(d, q, cs, &soff, &slen, &nstr);":
            b = strip_sig(src, "AsFindStrPool")
            assert b[0].strip() == "size_t* soff = 0; uint16_t* slen = 0; unsigned nstr = 0;"
            assert b[-1].strip() == "*soffOut = soff; *slenOut = slen; *nstrOut = nstr;"
            out += b[1:-1]
        elif s == "AsDecodeEvents(d, n, cs, ns, cnt, names, nlen, symOf, symA, nstr, fn);":
            out += ["    {"] + strip_sig(src, "AsDecodeEvents") + ["    }"]
        elif s == "AsMarkHelpers(fn, ns);":
            out += strip_sig(src, "AsMarkHelpers")
        elif s == "nout = AsBossWalls(d, ns, cnt, names, nlen, symA, soff, slen, fn, out, nout, cap);":
            b = strip_sig(src, "AsBossWalls")
            assert b[-1].strip() == "return nout;"
            out += b[:-1]
        elif s == "nout = AsKeepSwitchedOff(d, ns, fn, soff, slen, out, nout);":
            b = strip_sig(src, "AsKeepSwitchedOff")
            assert b[-1].strip() == "return keep;"
            out += b[:-1] + ["        nout = keep;"]
        else:
            out.append(l)
    rest = src.split("\n")
    for n in HELPERS:  # drop each helper from its `static ... Name(` line (signatures may span 2 lines) to its closing brace
        _, a, b = next(f for f in functions("\n".join(rest)) if f[0] == n)
        while not rest[a - 1].startswith("static "):
            a -= 1
        del rest[a - 1:b]
    return "\n".join(out), "\n".join(rest)


def run(new_src, base_src, label):
    fn_new, rest = rebuild(new_src)
    rc = compare(label + " AsScriptArenaWalls rebuilt", func_text(base_src, "AsScriptArenaWalls"), fn_new)
    whole_new = rest.replace(func_text(rest, "AsScriptArenaWalls"), fn_new)
    rc |= compare(label + " whole arena_walls.h rebuilt", base_src, whole_new)
    return rc


rev = sys.argv[1] if len(sys.argv) > 1 else BASE
base_src = base_text(rev, REL)
new_src = (TRAINING / "src/arena/arena_walls.h").read_text(encoding="utf-8")
assert all(n in [f for f, _, _ in functions(new_src)] for n in HELPERS)
rc = run(new_src, base_src, "real:")
# tamper checks: one constant changed inside a helper must be caught
bad = 0
for old, new in [("if (!N || N > 20000) continue;", "if (!N || N > 20001) continue;"),
                 ("e->str[0] > -33) { fn[f].helper = 1;", "e->str[0] > -32) { fn[f].helper = 1;"),
                 ("for (int pi = 0; pi < 4 && !off; ++pi)", "for (int pi = 0; pi < 3 && !off; ++pi)")]:
    assert new_src.count(old) == 1, old
    t = run(new_src.replace(old, new), base_src, "tamper:")
    bad += t == 0
print("tamper checks caught:", 3 - bad, "of 3")
print("PASS" if rc == 0 and bad == 0 else "FAIL")
_os = __import__("os"); _t = _os.path.dirname(_os.path.abspath(__file__))  # binding gate (#162364)
sys.path.insert(0, _os.path.join(_t, "..", "..", "shared"))
from split_bind import gated_exit  # noqa: E402
gated_exit(1 if rc or bad else 0, next((a for a in sys.argv[1:] if not a.startswith("-")), BASE), ".", ["mod/Nioh3Training/src"], cwd=_os.path.join(_t, "..", "..", ".."))
