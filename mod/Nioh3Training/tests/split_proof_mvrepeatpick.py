"""rw/tr-mvrepeatpick-160763 proof: MvRepeatPick (move_repeat.h) split into 4 helpers.

Glue undone by the rebuild (nothing else):
- MvRepDeath: the `if (g_rep_lastn[i] && ...) {Log; MvRepArm; return id;}` block; the helper returns 1 where the original returned id
  (caller: `if (MvRepDeath(...)) return id;`) and ends with a `return 0;` fall-through.
- MvRepRound / MvRepGate: the `if (g_rep_last[i] && !g_rep_end[i]) {...}` block and the refusal/gap-hold checks. Each original
  `return X;` became `{ *ret = X; return 1; }` (caller: `if (H(..., &ret)) return ret;`), final `return 0;` = fall through.
  MvRepRound writes chain_now through the pointer parameter chain_now (rebuild turns `*chain_now` back into `chain_now`).
- MvRepStep: the tail (rep = MvRepNext ... return rep) verbatim; rep is a same-name by-value parameter.
Each call must pass exactly the helper's parameter names in order (checked; chain_now/ret as &chain_now/&ret).
The rebuilt MvRepeatPick must equal base MvRepeatPick token for token, and the rest of the file must be unchanged.
Usage: python3 tests/split_proof_mvrepeatpick.py [base-rev, default BASE 0a6e72809]
"""
import re
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from split_proof_lib import TRAINING, base_text, compare, func_text, functions  # noqa: E402
BASE = "0a6e72809"

REL = "mod/Nioh3Training/src/moves/move_repeat.h"
FN = "MvRepeatPick"
HELPERS = ["MvRepDeath", "MvRepRound", "MvRepGate", "MvRepStep"]


def body(src, name):
    lines = func_text(src, name).split("\n")[1:-1]
    if name != "MvRepStep":
        assert lines[-1].strip() == "return 0;", name
        lines = lines[:-1]
    out = []
    for l in lines:
        if name == "MvRepDeath":
            l = l.replace("return 1;", "return id;")
        l = l.replace("*chain_now", "chain_now")
        l = re.sub(r"\{ \*ret = (.*?); return 1; \}", r"return \1;", l)
        out.append(l)
    return out


def rebuild(src):
    out = []
    for l in func_text(src, FN).split("\n"):
        m = re.search(r"\b(MvRep(?:Death|Round|Gate|Step))\(", l)
        if m:
            out += body(src, m.group(1))
        elif l.strip() == "uint32_t ret = 0;":
            pass
        else:
            out.append(l)
    return "\n".join(out)


def rest(src):
    lines = src.split("\n")
    drop = set()
    for nm, a, b in functions(src):
        if nm in HELPERS:
            drop.update(range(a - 1, b))
    return "\n".join(l for k, l in enumerate(lines) if k not in drop)


def binds(src, label):
    """Each call passes exactly the helper's parameter names, in order (chain_now / ret as pointers): no swapped argument."""
    r = 0
    fn = func_text(src, FN)
    for nm in HELPERS:
        sig = func_text(src, nm).split("\n")[0]
        params = [p.split()[-1].lstrip("*") for p in sig[sig.index("(") + 1:sig.rindex(")")].split(",")]
        want = [("&" + p if (nm == "MvRepRound" and p == "chain_now") or p == "ret" else p) for p in params]
        tail = {"MvRepDeath": r" return id;", "MvRepRound": r" return ret;", "MvRepGate": r" return ret;"}.get(nm, ";")
        pre = r"if \(" if nm != "MvRepStep" else "return "
        calls = re.findall(pre + nm + r"\(([^()]*)\)" + (r"\)" if nm != "MvRepStep" else "") + tail.replace(";", ";") if nm != "MvRepStep" else pre + nm + r"\(([^()]*)\);", fn)
        got = [[a.strip() for a in c.split(",")] for c in calls]
        if got != [want]:
            print(f"{label} {nm} call args {got} != params {want}"); r = 1
    return r


def check(src, base_src, label):
    r = binds(src, label)
    r |= compare(f"{label} {FN}", func_text(base_src, FN), rebuild(src))
    r |= compare(f"{label} rest of file", base_src.replace(func_text(base_src, FN), ""),
                 rest(src).replace(func_text(src, FN), ""))
    return r


rev = sys.argv[1] if len(sys.argv) > 1 else BASE
base_src = base_text(rev, REL)
new_src = (TRAINING / "src/moves/move_repeat.h").read_text(encoding="utf-8")
bad = check(new_src, base_src, "split")
for old, new in [("now - g_rep_last[i] < 30000 && (gap > 0 || !MvRest(chr, id)))", "now - g_rep_last[i] < 3000 && (gap > 0 || !MvRest(chr, id)))"),
                 ("{ *ret = MvIdleOr0(chr, id); return 1; }", "{ *ret = MvIdleOr0(chr, 0); return 1; }"),
                 ("{ *ret = 0; return 1; }", "{ *ret = 0; return 0; }"),
                 ("if (MvRepDeath(i, chr, id, st)) return id;", "if (MvRepDeath(i, chr, id, st)) return 0;"),
                 ("MvRepGate(i, chr, id, st, now, gap, chain_now, rep, act, attack, &ret)) return ret;", "MvRepGate(i, chr, id, st, now, gap, chain_now, rep, attack, act, &ret)) return ret;"),
                 ("*chain_now = 1;", "*chain_now = 0;"),
                 ("return MvRepStep(i, chr, id, st, now, gap, rep);", "return MvRepStep(i, chr, id, st, gap, now, rep);"),
                 ("MvRoundReset(i); }  // back in idle", "MvRoundReset(i + 1); }  // back in idle"),
                 ("uint32_t ret = 0;", "uint32_t ret = 0; int extra = 1;")]:
    assert new_src.count(old) == 1, old
    if not check(new_src.replace(old, new), base_src, f"tamper {old[:40]!r}"):
        print(f"tamper {old!r} NOT detected"); bad = 1
print("PASS" if not bad else "FAIL")
_os = __import__("os"); _t = _os.path.dirname(_os.path.abspath(__file__))  # binding gate (#162364)
sys.path.insert(0, _os.path.join(_t, "..", "..", "shared"))
from split_bind import gated_exit  # noqa: E402
gated_exit(1 if bad else 0, next((a for a in sys.argv[1:] if not a.startswith("-")), BASE), ".", ["mod/Nioh3Training/src"], cwd=_os.path.join(_t, "..", "..", ".."))
