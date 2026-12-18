"""rw/tr-amparse-160589 proof: AmParse (auto_moves.h) split into 4 ordered phase helpers.

Glue undone by the rebuild (nothing else):
- AmParseRows(d, t, na, p, sp, nsp, own, nown): the first per-row loop, verbatim. `p` is passed by value (AmParse never reads it after
  that loop); the statics sp / nsp / own / nown stay in AmParse and are passed as arrays (same objects).
- AmParseNamed(...): the original braced `{ static uint8_t named[...] ... }` block; the rebuild puts the braces back.
- AmParseSpawns(...): the memo statics + per-row spawn loop, verbatim. AmParseKinds(t, na): the idle / kind / link loops, verbatim.
The rebuilt AmParse must equal base AmParse token for token, and the rest of the file must be unchanged.
Usage: python3 tests/split_proof_amparse.py [base-rev, default BASE c2fd9c398 = rewrite/untangle ac7a632c]
       python3 tests/split_proof_amparse.py --tamper   (self-check: one constant changed in two helpers must DIFFER)
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from split_proof_lib import TRAINING, base_text, compare, func_text, functions, tokens  # noqa: E402
BASE = "c2fd9c398"

REL = "mod/Nioh3Training/src/moves/auto_moves.h"
args = [a for a in sys.argv[1:] if a != "--tamper"]
rev = args[0] if args else BASE
base_src = base_text(rev, REL)
new_src = (TRAINING / "src/moves/auto_moves.h").read_text(encoding="utf-8")
HELPERS = ["AmParseRows", "AmParseNamed", "AmParseSpawns", "AmParseKinds"]
CALLS = {
    "AmParseRows(d, t, na, p, sp, nsp, own, nown);": ("AmParseRows", False),
    "AmParseNamed(d, t, na, (const uint16_t (*)[AM_MAXROWS])own, nown);": ("AmParseNamed", True),
    "AmParseSpawns(d, t, na, (const uint16_t (*)[16])sp, nsp, (const uint16_t (*)[AM_MAXROWS])own, nown);": ("AmParseSpawns", False),
    "AmParseKinds(t, na);": ("AmParseKinds", False),
}


def rebuild(src):
    def body(name):
        return func_text(src, name).split("\n")[1:-1]  # without signature and closing brace
    out, used = [], []
    for l in func_text(src, "AmParse").split("\n"):
        s = l.strip()
        if s in CALLS:
            name, braced = CALLS[s]
            used.append(name)
            b = body(name)
            out += (["    {"] + ["    " + x if x.strip() else x for x in b] + ["    }"]) if braced else b
        else:
            out.append(l)
    assert used == HELPERS, used
    return "\n".join(out)


def without(src, names):
    for n in names:
        src = src.replace(func_text(src, n), "")
    return src


def check(src, quiet=False):
    rc = compare("AmParse rebuilt vs " + rev, func_text(base_src, "AmParse"), rebuild(src))
    rest_new, rest_base = without(src, HELPERS + ["AmParse"]), without(base_src, ["AmParse"])
    same = tokens(rest_new) == tokens(rest_base)
    print("rest of auto_moves.h:", f"IDENTICAL ({len(tokens(rest_new))} tokens)" if same else "DIFFER")
    print("helpers:", len([n for n, _, _ in functions(src) if n in HELPERS]), "of", len(HELPERS))
    return rc or (0 if same else 1)


if "--tamper" in sys.argv:
    bad = 0
    for name, a, b in [("AmParseRows", "o + 0x13C", "o + 0x13E"), ("AmParseSpawns", "c * 10 >= na * 8", "c * 10 >= na * 7")]:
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
