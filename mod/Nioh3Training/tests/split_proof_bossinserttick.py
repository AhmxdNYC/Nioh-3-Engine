"""rw/tr-bossinserttick-160687 proof: BossInsertTick (boss_insert_game.h) split into 5 helpers.

Glue undone by the rebuild (nothing else):
- BiTickRearm(): the original braced `if (InterlockedExchange(...)) { ... }` is one statement; the helper holds it verbatim (void).
- BiTickGather(&in, &cell, &loaded, &blocking, &pending): the in-filling statements; `in` and the four scratch locals stay in BossInsertTick
  and are passed by pointer, so the rebuild turns `in->` into `in.`, `*cell/*loaded/*blocking` into the plain locals and
  `AreaObjPending(blocking, pending)` back into `AreaObjPending(&blocking, &pending)`.
- BiTickWait(&in, cell, loaded, blocking, pending): the body of the `if (a == BI_NONE) { ... return; }` block without its `return;`
  (the call site keeps `return;`); `in` passed const by pointer (`in->` -> `in.`), the rest by value.
- BiTickAct(a, &in): the whole `switch (a)`; its BI_SPAWN case calls BiTickSpawn(a, in), which holds the original case body
  (rebuild puts back `case BI_SPAWN: {` ... `break; }`).
Early returns stay in BossInsertTick. Rebuilt BossInsertTick must equal base token for token, and the rest of the file must be unchanged.
Usage: python3 tests/split_proof_bossinserttick.py [base-rev, default BASE 6b896a9cd]
       python3 tests/split_proof_bossinserttick.py --tamper   (self-check: one constant changed in two helpers must DIFFER)
"""
import re
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from split_proof_lib import TRAINING, base_text, compare, func_text, functions, tokens  # noqa: E402
BASE = "6b896a9cd"

REL = "mod/Nioh3Training/src/boss_insert/boss_insert_game.h"
args = [a for a in sys.argv[1:] if a != "--tamper"]
rev = args[0] if args else BASE
base_src = base_text(rev, REL)
new_src = (TRAINING / "src/boss_insert/boss_insert_game.h").read_text(encoding="utf-8")
HELPERS = ["BiTickRearm", "BiTickGather", "BiTickWait", "BiTickSpawn", "BiTickAct"]
CALLS = {
    "BiTickRearm();": "BiTickRearm",
    "BiTickGather(&in, &cell, &loaded, &blocking, &pending);": "BiTickGather",
    "BiTickWait(&in, cell, loaded, blocking, pending);": "BiTickWait",
    "BiTickAct(a, &in);": "BiTickAct",
    "case BI_SPAWN: BiTickSpawn(a, in); break;": "BiTickSpawn",
}


def deref(l):
    l = l.replace("in->", "in.")
    l = re.sub(r"\*(cell|loaded|blocking)\b", r"\1", l)
    return l.replace("AreaObjPending(blocking, pending)", "AreaObjPending(&blocking, &pending)")


def expand(src, name, used):
    lines = func_text(src, name).split("\n")[1:-1]
    out = []
    for l in lines:
        s = l.strip()
        if s in CALLS:
            h = CALLS[s]
            used.append(h)
            b = expand(src, h, used)
            out += (["    case BI_SPAWN: {"] + b + ["    break; }"]) if h == "BiTickSpawn" else b
        else:
            out.append(deref(l))
    return out


def rebuild(src):
    used = []
    head = func_text(src, "BossInsertTick").split("\n")
    body = expand(src, "BossInsertTick", used)
    assert sorted(used) == sorted(HELPERS), used
    return "\n".join([head[0]] + body + [head[-1]])


def without(src, names):
    for n in names:
        src = src.replace(func_text(src, n), "")
    return src


def check(src):
    rc = compare("BossInsertTick rebuilt vs " + rev, func_text(base_src, "BossInsertTick"), rebuild(src))
    rest_new = without(src, HELPERS + ["BossInsertTick"])
    rest_base = without(base_src, ["BossInsertTick"])
    same = tokens(rest_new) == tokens(rest_base)
    print("rest of boss_insert_game.h:", f"IDENTICAL ({len(tokens(rest_new))} tokens)" if same else "DIFFER")
    print("helpers:", len([n for n, _, _ in functions(src) if n in HELPERS]), "of", len(HELPERS))
    return rc or (0 if same else 1)


if "--tamper" in sys.argv:
    bad = 0
    for name, a, b in [("BiTickWait", ">= 1000", ">= 1001"), ("BiTickGather", "0x2c8", "0x2c9")]:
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
