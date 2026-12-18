"""rw/tr-srcardtick-160754 proof: SrCardTick (style_meter_game.h) split into 2 helpers.

Glue undone by the rebuild (nothing else), on the token stream:
- SrCardCompose: the D-pad page-flip block and the `if (!settled)` letter-motion block, verbatim.
- SrCardPresent: the tail from `const RECT want_r` to the end (its `return;` was SrCardTick's last statement path, so returning
  from the helper, called last, returns from SrCardTick), verbatim.
SrCardTick statics a helper WRITES (Compose: page, dirty, settled; Present: dirty, shown, last) come in as same-name pointers and every use is `( * x )`:
the rebuild turns `( * x )` back into `x`. r is passed as a pointer named r (the moved code only used `&r`): the rebuild turns `r`
back into `& r`. Everything else is passed by value under the same name and only read (checked: a by-value param assigned
in a helper fails). Checked too: each call passes exactly the helper's parameter names in order (`&x` for pointers), and no
helper body names a SrCardTick local/static that is not its own parameter (a same-name global would silently bind).
The rebuilt SrCardTick must equal base token for token; the rest of the file must be unchanged.
Usage: python3 tests/split_proof_srcardtick.py [base-rev, default BASE 321e65139 (the claim commit 2fe42fa2)]
"""
import re
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from split_proof_lib import TRAINING, base_text, compare, func_text, functions, tokens  # noqa: E402
BASE = "321e65139"

REL = "mod/Nioh3Training/src/style_meter/style_meter_game.h"
MAIN = "SrCardTick"
HELPERS = ["SrCardCompose", "SrCardPresent"]
OUTS = {"SrCardCompose": {"page", "dirty", "settled"}, "SrCardPresent": {"dirty", "shown", "last"}}
SCOPE = {"gen", "r", "t0", "closeT", "shown", "w", "h", "settled", "closed", "wasDown", "sawUp", "wasLay", "dirty", "page", "mem",
         "bmp", "px", "base", "last", "now", "age", "a", "cr", "o", "pct", "g", "ok", "lay", "scr"}


def params(src, nm):
    sig = func_text(src, nm).split("\n")[0]
    return [p.split()[-1].lstrip("*") for p in sig[sig.index("(") + 1:sig.rindex(")")].split(",")]


def unglue(toks, outs):
    out, i = [], 0
    while i < len(toks):
        if toks[i:i + 2] == ["(", "*"] and i + 3 < len(toks) and toks[i + 2] in outs and toks[i + 3] == ")":
            out.append(toks[i + 2]); i += 4
        elif toks[i] == "r" and (not out or out[-1] not in (".", "->")):
            out += ["&", "r"]; i += 1
        else:
            out.append(toks[i]); i += 1
    return out


def rebuild(src):
    out = []
    for l in func_text(src, MAIN).split("\n"):
        m = re.match(r"\s*(" + "|".join(HELPERS) + r")\(", l)
        out += unglue(tokens("\n".join(func_text(src, m.group(1)).split("\n")[1:-1])), OUTS[m.group(1)]) if m else tokens(l)
    return " ".join(out)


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
        ps = params(src, nm)
        outs = OUTS[nm]
        want = ["&" + p if p in outs or p == "r" else p for p in ps]
        calls = re.findall(r"\b" + nm + r"\(([^;]*)\);", func_text(src, MAIN))
        got = [[a.strip() for a in c.split(",")] for c in calls]
        if got != [want]:
            print(f"{label} {nm} call args {got} != {want}"); r = 1
        t = tokens("\n".join(func_text(src, nm).split("\n")[1:-1]))
        names = {x for k, x in enumerate(t) if not (k and t[k - 1] in (".", "->"))}
        stray = (names & SCOPE) - set(ps) - {"scr"}
        if stray:
            print(f"{label} {nm} names SrCardTick locals {sorted(stray)} that are not its params"); r = 1
        for k, x in enumerate(t):  # by-value params are read only
            if x in ps and x not in outs and k + 1 < len(t) and t[k + 1] in ("=", "+=", "-=", "^=", "|=", "&=", "++", "--") \
                    and not (k and t[k - 1] in (".", "->")):
                print(f"{label} {nm} assigns by-value param {x}"); r = 1
        for p in outs & set(ps):  # every use of an out pointer is (*p)
            n_all = sum(1 for x in t if x == p)
            n_glued = sum(1 for k in range(len(t) - 3) if t[k:k + 4] == ["(", "*", p, ")"])
            if n_all != n_glued:
                print(f"{label} {nm} uses {p} outside (*{p})"); r = 1
    return r


def check(src, base_src, label):
    r = binds(src, label)
    r |= compare(f"{label} {MAIN}", " ".join(tokens(func_text(base_src, MAIN))), rebuild(src))
    r |= compare(f"{label} rest of file", rest(base_src), rest(src))
    return r


rev = sys.argv[1] if len(sys.argv) > 1 else BASE
base_src = base_text(rev, REL)
new_src = (TRAINING / "src/style_meter/style_meter_game.h").read_text(encoding="utf-8")
bad = check(new_src, base_src, "split")
for old, new in [("SrCardCompose(ok, closed, shown, age,", "SrCardCompose(closed, ok, shown, age,"),
                 ("&page, &dirty, &settled);", "&page, &settled, &dirty);"),
                 ("SrCardPresent(lay, o, cr, g, a, mem, px, &dirty, &shown, &last);", "SrCardPresent(lay, o, cr, g, a, mem, px, &dirty, &shown, &last);\n    dirty = 0;"),
                 ("    SrCardCompose(ok,", "    SrCardPresent(lay, o, cr, g, a, mem, px, &dirty, &shown, &last);\n    SrCardCompose(ok,"),
                 ("(*shown) = 1; (*last) = want_r;\n        return;", "(*shown) = 1; (*last) = want_r; a = 0;\n        return;"),
                 ("if (age > SR_FADE_IN_MS + SM_UP_MS + 200) (*settled) = 1;", "if (age > SR_FADE_IN_MS + SM_UP_MS + 200) (*dirty) = 1;"),
                 ("(*page) ^= 1; (*dirty) = 1; (*settled) = 1;", "(*page) ^= 1; (*dirty) = 1; (*settled) = 0;"),
                 ("if (!(*shown) || want_r.left != (*last).left", "if (!shown || want_r.left != (*last).left")]:
    assert new_src.count(old) == 1, old
    if not check(new_src.replace(old, new), base_src, f"tamper {old[:40]!r}"):
        print(f"tamper {old!r} NOT detected"); bad = 1
print("PASS" if not bad else "FAIL")
_os = __import__("os"); _t = _os.path.dirname(_os.path.abspath(__file__))  # binding gate (#162364)
sys.path.insert(0, _os.path.join(_t, "..", "..", "shared"))
from split_bind import gated_exit  # noqa: E402
gated_exit(1 if bad else 0, next((a for a in sys.argv[1:] if not a.startswith("-")), BASE), ".", ["mod/Nioh3Training/src"], cwd=_os.path.join(_t, "..", "..", ".."))
