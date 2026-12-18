"""rw/tr-arenatick-160798 proof: ArenaTick (training_arena.h) split into 3 helpers.

Glue undone by the rebuild (nothing else):
- ArenaLsend: the `if (g_cfg_lsend >= 0 ...) {...}` block verbatim (no returns); call `ArenaLsend(now, dt);`.
- ArenaCrossHold / ArenaSpawn: the `if (!g_ar.spawned && g_ar.cross ...) {...}` and `if (!g_ar.spawned) {...}` blocks. Each original
  `goto owner_wait;` became `return 1;` (caller: `if (H(...)) goto owner_wait;`), final `return 0;` = fall through to owner_wait:.
  Their function-local statics (`once`, `tDet`) moved with the block: each is the only instance (one definition, ArenaTick is
  the single caller), so once-per-process semantics are unchanged.
Each call must pass exactly the helper's parameter names in order (checked; no swapped argument).
The rebuilt ArenaTick must equal base ArenaTick token for token, and the rest of the file must be unchanged.
Usage: python3 tests/split_proof_arenatick.py [base-rev, default BASE 1ab353d76]
"""
import re
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from split_proof_lib import TRAINING, base_text, compare, func_text, functions  # noqa: E402
BASE = "1ab353d76"

REL = "mod/Nioh3Training/src/training/training_arena.h"
FN = "ArenaTick"
HELPERS = ["ArenaLsend", "ArenaCrossHold", "ArenaSpawn"]


def body(src, name):
    lines = func_text(src, name).split("\n")[1:-1]
    if name != "ArenaLsend":
        assert lines[-1].strip() == "return 0;", name
        lines = lines[:-1]
    return [l.replace("return 1;", "goto owner_wait;") for l in lines]


def rebuild(src):
    out = []
    for l in func_text(src, FN).split("\n"):
        m = re.search(r"\b(Arena(?:Lsend|CrossHold|Spawn))\(", l)
        if m:
            out += body(src, m.group(1))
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
    r = 0
    fn = func_text(src, FN)
    for nm in HELPERS:
        sig = func_text(src, nm).split("\n")[0]
        params = [p.split()[-1] for p in sig[sig.index("(") + 1:sig.rindex(")")].split(",")]
        pre = r"if \(" if nm != "ArenaLsend" else r"^\s*"
        calls = re.findall(pre + nm + r"\(([^()]*)\)", fn, re.M)
        got = [[a.strip() for a in c.split(",")] for c in calls]
        if got != [params]:
            print(f"{label} {nm} call args {got} != params {params}"); r = 1
    return r


def check(src, base_src, label):
    r = binds(src, label)
    r |= compare(f"{label} {FN}", func_text(base_src, FN), rebuild(src))
    r |= compare(f"{label} rest of file", base_src.replace(func_text(base_src, FN), ""),
                 rest(src).replace(func_text(src, FN), ""))
    return r


rev = sys.argv[1] if len(sys.argv) > 1 else BASE
base_src = base_text(rev, REL)
new_src = (TRAINING / "src/training/training_arena.h").read_text(encoding="utf-8")
bad = check(new_src, base_src, "split")
for old, new in [("ArenaLsend(now, dt);", "ArenaLsend(dt, now);"),
                 ("ArenaSpawn(now, dt, duplicate)) goto owner_wait;", "ArenaSpawn(dt, now, duplicate)) goto owner_wait;"),
                 ("if (duplicate) return 1;", "if (duplicate) return 0;"),
                 ("if (now - g_ar.tOwn < wait) return 1;", "if (now - g_ar.tOwn < wait) return 0;"),
                 ("if (ArenaCrossHold(now, dt)) goto owner_wait;", "if (!ArenaCrossHold(now, dt)) goto owner_wait;"),
                 ("g_ar.xHeld = 1; Log(", "g_ar.xHeld = 2; Log("),
                 ("g_ar.lsend = 1;", "g_ar.lsend = 0;"),
                 ("if (r) BhStart(r);", "if (!r) BhStart(r);"),
                 ("static int once; if (once++ < 3)", "static int once; if (once++ < 4)")]:
    assert new_src.count(old) == 1, old
    if not check(new_src.replace(old, new), base_src, f"tamper {old[:40]!r}"):
        print(f"tamper {old!r} NOT detected"); bad = 1
print("PASS" if not bad else "FAIL")
_os = __import__("os"); _t = _os.path.dirname(_os.path.abspath(__file__))  # binding gate (#162364)
sys.path.insert(0, _os.path.join(_t, "..", "..", "shared"))
from split_bind import gated_exit  # noqa: E402
gated_exit(1 if bad else 0, next((a for a in sys.argv[1:] if not a.startswith("-")), BASE), ".", ["mod/Nioh3Training/src"], cwd=_os.path.join(_t, "..", "..", ".."))
