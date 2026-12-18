"""rw/tr-nfinstallhooks-160589 proof: NfInstallHooks (training_nofinisher.h) split into 5 helpers.

Glue undone by the rebuild (nothing else):
- each helper holds a consecutive run of NfInstallHooks's original statements, verbatim, in the original order.
- helpers that set `ok` bits (NfHookGrapple / NfHookBoxLethal / NfHookRows) open with `int ok = 0;`, end with
  `return ok;` and are called as `ok |= X();` (the bits they set are disjoint, so OR-ing them in is the same value).
- the others (NfHookPlainGrab / NfHookDetours) are `static void X(void)` and called as `X();`.
- block-scope statics (pro / org / mp tables) stay inside their block. No __try/__except in NfInstallHooks.
The rebuilt NfInstallHooks must equal base token for token, and the rest of the file must be unchanged.
Usage: python3 tests/split_proof_nfinstallhooks.py [base-rev, default BASE 2c9f97a80 = ac7a632c on the split branch]
fold(src) is also used by split_proof_nftick.py so its rest-of-file check still compares like with like.
"""
import re
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from split_proof_lib import TRAINING, base_text, compare, func_text, functions, tokens  # noqa: E402
BASE = "2c9f97a80"

REL = "mod/Nioh3Training/src/training/training_nofinisher.h"
OK_HELPERS = ["NfHookGrapple", "NfHookBoxLethal", "NfHookRows"]
VOID_HELPERS = ["NfHookPlainGrab", "NfHookDetours"]
HELPERS = OK_HELPERS + VOID_HELPERS


def body(src, name):
    return func_text(src, name).split("\n")[1:-1]


def rebuild(src):
    out = []
    for l in func_text(src, "NfInstallHooks").split("\n"):
        m = re.fullmatch(r"    (ok \|= )?(NfHook\w+)\(\);", l)
        if not m:
            out.append(l)
            continue
        name, b = m.group(2), body(src, m.group(2))
        if m.group(1):
            assert name in OK_HELPERS and b[0] == "    int ok = 0;" and b[-1] == "    return ok;", name
            b = b[1:-1]
        else:
            assert name in VOID_HELPERS, name
        assert "return" not in tokens("\n".join(b)), name  # no early exit moved out of the caller (code only, not comments)
        out += b
    return "\n".join(out)


def fold(src):
    """src with the split undone: helpers removed, NfInstallHooks rebuilt. Unsplit src is returned as is."""
    if not any(n == "NfHookGrapple" for n, _, _ in functions(src)):
        return src
    new_fn = rebuild(src)
    src = src.replace(func_text(src, "NfInstallHooks"), new_fn)
    for n in HELPERS:
        src = src.replace(func_text(src, n), "")
    return src


if __name__ == "__main__":
    rev = sys.argv[1] if len(sys.argv) > 1 else BASE
    base_src = base_text(rev, REL)
    new_src = (TRAINING / "src/training/training_nofinisher.h").read_text(encoding="utf-8")
    rc = compare("NfInstallHooks rebuilt vs " + rev, func_text(base_src, "NfInstallHooks"), rebuild(new_src))
    same = tokens(fold(new_src)) == tokens(base_src)
    print("whole training_nofinisher.h folded:", "IDENTICAL" if same else "DIFFER", f"({len(tokens(base_src))} tokens)")
    print("helpers:", len([n for n, _, _ in functions(new_src) if n in HELPERS]), "of", len(HELPERS))
    # tamper checks: one changed constant in a helper must be caught
    bad = 0
    for name, old, new in [("NfHookRows", "0x1D220E3", "0x1D220E4"), ("NfHookPlainGrab", "0x117A9B7", "0x117A9B8")]:
        f = func_text(new_src, name)
        assert old in f, (name, old)
        t = new_src.replace(f, f.replace(old, new, 1))
        if tokens(rebuild(t)) == tokens(func_text(base_src, "NfInstallHooks")):
            bad = 1
            print("tamper", name, old, "-> NOT caught")
        else:
            print("tamper", name, old, "-> DIFFER (caught)")
    ok = not rc and same and not bad
    print("PASS" if ok else "FAIL")
    _os = __import__("os"); _t = _os.path.dirname(_os.path.abspath(__file__))  # binding gate (#162364)
    sys.path.insert(0, _os.path.join(_t, "..", "..", "shared"))
    from split_bind import gated_exit  # noqa: E402
    gated_exit(0 if ok else 1, next((a for a in sys.argv[1:] if not a.startswith("-")), BASE), ".", ["mod/Nioh3Training/src"], cwd=_os.path.join(_t, "..", "..", ".."))
