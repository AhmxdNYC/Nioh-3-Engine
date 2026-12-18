"""rw/tr-bosstick-160624 proof: BossTick (training_boss_mode.h) split into 7 ordered phase helpers.

Glue undone by the rebuild (nothing else):
- BossTickFinLive() / BossTickHeartbeat(now): the original braced blocks, verbatim bodies; the rebuild puts the braces back.
- BossTickDeathBlow(now, v) / BossTickHp0Stable(now, v): the original braced blocks; early `return;` became `return 1;` (the call site is
  `if (...) return;`) with a trailing `return 0;`; the rebuild puts back braces, `return;` and drops the trailing `return 0;`.
  DeathBlow's block statics `sess, finAt, killSess, prevV` live at file scope (one declaration line) so its two sub-helpers
  BossTickFloorKill / BossTickKillConfirm (same `return 1;` / `return 0;` convention, fc / fm passed by value as scratch) share them;
  the rebuild moves that declaration line back to the top of the block. The statics killAt / reported / retries sit in KillConfirm
  (their only user).
- BossTickEnd(now, v, lastHc, lastHm): the body of the final `if (g_bm.since && ...)`; lastHc / lastHm stay statics in BossTick.
The rebuilt BossTick must equal base BossTick token for token, and the rest of the file must be unchanged.
Usage: python3 tests/split_proof_bosstick.py [base-rev, default BASE 5485ade9f = origin/rewrite/untangle]
       python3 tests/split_proof_bosstick.py --tamper   (self-check: one constant changed in two helpers must DIFFER)
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from split_proof_lib import TRAINING, base_text, compare, func_text, functions, tokens  # noqa: E402
BASE = "5485ade9f"

REL = "mod/Nioh3Training/src/training/training_boss_mode.h"
args = [a for a in sys.argv[1:] if a != "--tamper"]
rev = args[0] if args else BASE
base_src = base_text(rev, REL)
new_src = (TRAINING / "src/training/training_boss_mode.h").read_text(encoding="utf-8")
HELPERS = ["BossTickFinLive", "BossTickHeartbeat", "BossTickFloorKill", "BossTickKillConfirm", "BossTickDeathBlow", "BossTickHp0Stable", "BossTickEnd"]
STATICS = "static DWORD sess, finAt, killSess; static int prevV;"
# call line -> (helper, kind): braced = put the original `{ }` back; inline = statement(s) spliced as is; if_body = body of an `if (cond)`
CALLS = {
    "BossTickFinLive();": ("BossTickFinLive", "braced"),
    "BossTickHeartbeat(now);": ("BossTickHeartbeat", "braced"),
    "if (BossTickDeathBlow(now, v)) return;": ("BossTickDeathBlow", "braced"),
    "if (BossTickHp0Stable(now, v)) return;": ("BossTickHp0Stable", "braced"),
    "if (BossTickFloorKill(now, v, act, fc, fm)) return 1;": ("BossTickFloorKill", "inline"),
    "if (BossTickKillConfirm(now, act, fc, fm)) return 1;": ("BossTickKillConfirm", "inline"),
    "if (g_bm.since && now - g_bm.since >= 1500) BossTickEnd(now, v, lastHc, lastHm);": ("BossTickEnd", "if"),
}


def statics_line(src):
    ls = [l for l in src.split("\n") if l.strip().startswith(STATICS)]
    assert len(ls) == 1, ls
    return ls[0]


def expand(src, name, used):
    """Body of `name` with every call to a helper replaced by that helper's body (recursively)."""
    lines = func_text(src, name).split("\n")[1:-1]  # without signature and closing brace
    if lines and lines[-1].strip() == "return 0;":
        lines = lines[:-1]
    out = []
    if name == "BossTickDeathBlow":
        out.append(statics_line(src))  # the declaration moves back to the top of the original block
    for l in lines:
        s = l.strip()
        if s in CALLS:
            h, kind = CALLS[s]
            used.append(h)
            b = expand(src, h, used)
            if kind == "braced":
                out += ["    {"] + b + ["    }"]
            elif kind == "if":
                out += ["    if (g_bm.since && now - g_bm.since >= 1500) {"] + b + ["    }"]
            else:
                out += b
        else:
            out.append(l)
    return out


def rebuild(src):
    used = []
    head = func_text(src, "BossTick").split("\n")
    body = expand(src, "BossTick", used)
    assert sorted(used) == sorted(HELPERS), used
    text = "\n".join([head[0]] + body + [head[-1]])
    return text.replace("return 1;", "return;").replace("return 1; }", "return; }")


def without(src, names, extra=()):
    for n in names:
        src = src.replace(func_text(src, n), "")
    for e in extra:
        src = src.replace(e, "")
    return src


def check(src):
    rc = compare("BossTick rebuilt vs " + rev, func_text(base_src, "BossTick"), rebuild(src))
    rest_new = without(src, HELPERS + ["BossTick"], [statics_line(src)])
    rest_base = without(base_src, ["BossTick"])
    same = tokens(rest_new) == tokens(rest_base)
    print("rest of training_boss_mode.h:", f"IDENTICAL ({len(tokens(rest_new))} tokens)" if same else "DIFFER")
    print("helpers:", len([n for n, _, _ in functions(src) if n in HELPERS]), "of", len(HELPERS))
    return rc or (0 if same else 1)


if "--tamper" in sys.argv:
    bad = 0
    for name, a, b in [("BossTickHeartbeat", "now - hbAt >= 2000", "now - hbAt >= 2001"), ("BossTickKillConfirm", "retries < 6", "retries < 7")]:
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
