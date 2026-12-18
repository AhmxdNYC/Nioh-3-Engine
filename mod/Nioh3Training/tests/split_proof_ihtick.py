"""rw/tr-ihtick-160687 proof: IhTick (idle_hold.h) split into 5 ordered phase helpers.

Glue undone by the rebuild (nothing else):
- IhTickDefault(): body of `if (InterlockedCompareExchange(&g_ih_default_pending, 0, 0))`; the rebuild puts the braces back.
- IhTickAcquire(epoch, now) / IhTickGuard(epoch, now): early `return;` became `return 1;` with a trailing `return 0;`; the call sites are
  `if (!g_ih.phase && IhTickAcquire(...)) return;` / `if (IhTickGuard(...)) return;`. The rebuild puts back `if (!g_ih.phase) { ... }`,
  turns `return 1;` into `return;` and drops the trailing `return 0;`.
- IhTickPending(now) / IhTickRecheck(now): the bodies of the final `if (g_ih.phase == 1) { } else if (now - g_ih.recheck >= 100) { }`;
  their `return;` statements are the original ones (they end the function either way); the rebuild puts the braces back.
IhTick has no statics. The rebuilt IhTick must equal base IhTick token for token, and the rest of the file must be unchanged.
Usage: python3 tests/split_proof_ihtick.py [base-rev, default BASE 6b896a9cd]
       python3 tests/split_proof_ihtick.py --tamper   (self-check: one constant changed in two helpers must DIFFER)
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from split_proof_lib import TRAINING, base_text, compare, func_text, functions, tokens  # noqa: E402
BASE = "6b896a9cd"

REL = "mod/Nioh3Training/src/training/idle_hold.h"
args = [a for a in sys.argv[1:] if a != "--tamper"]
rev = args[0] if args else BASE
base_src = base_text(rev, REL)
new_src = (TRAINING / "src/training/idle_hold.h").read_text(encoding="utf-8")
HELPERS = ["IhTickDefault", "IhTickAcquire", "IhTickGuard", "IhTickPending", "IhTickRecheck"]
# call line -> (helper, opening line or None for splice, closing line or None, int-helper)
CALLS = {
    "if (InterlockedCompareExchange(&g_ih_default_pending, 0, 0)) IhTickDefault();":
        ("IhTickDefault", "    if (InterlockedCompareExchange(&g_ih_default_pending, 0, 0)) {", "    }", False),
    "if (!g_ih.phase && IhTickAcquire(epoch, now)) return;": ("IhTickAcquire", "    if (!g_ih.phase) {", "    }", True),
    "if (IhTickGuard(epoch, now)) return;": ("IhTickGuard", None, None, True),
    "if (g_ih.phase == 1) IhTickPending(now);": ("IhTickPending", "    if (g_ih.phase == 1) {", None, False),
    "else if (now - g_ih.recheck >= 100) IhTickRecheck(now);": ("IhTickRecheck", "    } else if (now - g_ih.recheck >= 100) {", "    }", False),
}


def rebuild(src):
    used = []
    fl = func_text(src, "IhTick").split("\n")
    out = [fl[0]]
    for l in fl[1:-1]:
        c = CALLS.get(l.strip())
        if not c:
            out.append(l)
            continue
        h, op, cl, is_int = c
        used.append(h)
        b = func_text(src, h).split("\n")[1:-1]
        if is_int:
            if b and b[-1].strip() == "return 0;":
                b = b[:-1]
            b = [x.replace("return 1;", "return;") for x in b]
        out += ([op] if op else []) + b + ([cl] if cl else [])
    out.append(fl[-1])
    assert sorted(used) == sorted(HELPERS), used
    return "\n".join(out)


def without(src, names):
    for n in names:
        src = src.replace(func_text(src, n), "")
    return src


def check(src):
    rc = compare("IhTick rebuilt vs " + rev, func_text(base_src, "IhTick"), rebuild(src))
    rest_new = without(src, HELPERS + ["IhTick"])
    rest_base = without(base_src, ["IhTick"])
    same = tokens(rest_new) == tokens(rest_base)
    print("rest of idle_hold.h:", f"IDENTICAL ({len(tokens(rest_new))} tokens)" if same else "DIFFER")
    print("helpers:", len([n for n, _, _ in functions(src) if n in HELPERS]), "of", len(HELPERS))
    return rc or (0 if same else 1)


if "--tamper" in sys.argv:
    bad = 0
    for name, a, b in [("IhTickPending", "now - g_ih.started >= 20000", "now - g_ih.started >= 20001"), ("IhTickRecheck", "BhAiOn(g_ih.actor);", "BhAiOn(g_ih.actor) + 1;")]:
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
