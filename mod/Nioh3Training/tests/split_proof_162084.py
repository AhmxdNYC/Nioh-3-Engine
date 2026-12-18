r"""split_proof_162084.py - offline proof for the performance-pc2 #162084 Training splits (41-60 tier b, no game):
  auto_moves_game.h   AmLoadImg       59 -> 36  (AmStride returns stride; AmScanActions: hbArr/nhb/odd by pointer, its
                                                 `return 0` = the original `return -1` via `if (!...) return -1;`; AmLoadObjs: ob/n7/n8/obHash by pointer)
  player_log.h        PlClock         57 -> 38  (PlClkSpeed: the #128463 move-speed block, verbatim)
  native_slots_game.h NativeSlotsTick 56 -> 37  (NsMissionDiag / NsFormKeep / NsReleaseDead, verbatim)

    py -I tests/split_proof_162084.py [base-rev, default 367ab385a = rewrite/untangle before the split]

Each helper body is put back in place of its call statement (pointer glue `(*pX)` back to `X`, the added final
`return ...;` dropped) and the C token stream (comments/whitespace ignored) must be IDENTICAL to the base function; the
rest of each file (minus the split function and its helpers) must be token-identical too; tampers in every helper must
DIFFER; training.c compiled with build.bat's zig cc flags must give equal warnings for base and split sources.
Ends "ALL SPLIT PROOFS OK".
"""
import io
import re
import shutil
import subprocess
import sys
import tarfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from split_proof_lib import TRAINING, REPO, base_text, compare, func_text, tokens, tr_warnings, binding_gate  # noqa: E402

REV = sys.argv[1] if len(sys.argv) > 1 else "367ab385a"
OUT = TRAINING / "build" / "split162084"
P = lambda *names: [(r"\(\*p%s\)" % n, n) for n in names]  # noqa: E731
SPLITS = [  # (file, function, [(call statement, helper, substitutions in the helper body, added final line)])
    ("auto_moves_game.h", "AmLoadImg", [
        ("uint64_t stride = AmStride(A, rp, n);", "AmStride", [], "return stride;"),
        ("if (!AmScanActions(X, A, stride, n, rp, rows, first, cnt, &hbArr, &nhb, &odd)) return -1;", "AmScanActions",
         [(r"return 0;", "return -1;")] + P("hbArr", "nhb", "odd"), "return 1;"),
        ("AmLoadObjs(X, &ob, &n7, &n8, &obHash);", "AmLoadObjs", P("ob", "n7", "n8", "obHash"), None),
    ]),
    ("player_log.h", "PlClock", [
        ("PlClkSpeed(now, ctrl, anim, step, animOk, ok0, cnt0, st0, wall0);", "PlClkSpeed", [], None),
    ]),
    ("native_slots_game.h", "NativeSlotsTick", [
        ("NsMissionDiag(ready, gs);", "NsMissionDiag", [], None),
        ("NsFormKeep(ready);", "NsFormKeep", [], None),
        ("NsReleaseDead(gs);", "NsReleaseDead", [], None),
    ]),
]
TAMPERS = [  # (file, old, new): each must make a rebuilt function DIFFER
    ("auto_moves_game.h", "if (n == 1) stride = 0xF0;", "if (n == 1) stride = 0xF8;"),
    ("auto_moves_game.h", "return stride;", "return stride + 8;"),
    ("auto_moves_game.h", "cnt[k] > AM_MAXROWS", "cnt[k] >= AM_MAXROWS"),
    ("auto_moves_game.h", "    return 1;\n}\nstatic void AmLoadObjs", "    return 0;\n}\nstatic void AmLoadObjs"),
    ("auto_moves_game.h", "(*pn7) = c7; (*pn8) = c8;", "(*pn7) = c8; (*pn8) = c7;"),
    ("auto_moves_game.h", "AmLoadObjs(X, &ob, &n7, &n8, &obHash);", "AmLoadObjs(X, &ob, &n8, &n7, &obHash);"),
    ("player_log.h", "a == 0xFFFFFFFFu || k > PLCLK_MAX_STEP", "a == 0xFFFFFFFFu || k >= PLCLK_MAX_STEP"),
    ("player_log.h", "char wl[640];", "char wl[64];"),
    ("native_slots_game.h", "GetTickCount() - msT > 30000", "GetTickCount() - msT > 3000"),
    ("native_slots_game.h", "if (!live || live == g_slot_chr[s]) continue;", "if (!live) continue;"),
    ("native_slots_game.h", '? "dead" : "no max HP"', '? "no max HP" : "dead"'),
]


def rel(f):
    return "mod/Nioh3Training/src/" + f


def body(src, name):
    return "\n".join(func_text(src, name).split("\n")[1:-1])


def rebuild(src, fn, calls):
    f = func_text(src, fn)
    for call, helper, subs, tail in calls:
        b = body(src, helper)
        if tail:
            lines = b.rstrip("\n").split("\n")
            if lines[-1].strip() == tail:  # a tampered final line stays and so DIFFERs
                lines = lines[:-1]
            b = "\n".join(lines)
        for a, r in subs:
            b = re.sub(a, r, b)
        assert f.count(call) <= 1, call
        f = f.replace(call, b)  # a changed call (tamper) stays in place and so DIFFERs
    return f


def rest(src, names):
    for n in names:
        src = src.replace(func_text(src, n), "")
    return tokens(src)


def check(srcs, quiet=False):
    bad = 0
    for f, fn, calls in SPLITS:
        base = base_text(REV, rel(f)).replace("\r\n", "\n")
        new = srcs[f]
        if quiet:
            bad += tokens(rebuild(new, fn, calls)) != tokens(func_text(base, fn))
        else:
            bad += compare(f"{fn} rebuilt vs {REV}", func_text(base, fn), rebuild(new, fn, calls))
        same = rest(new, [fn] + [c[1] for c in calls]) == rest(base, [fn])
        bad += not same
        if not quiet:
            print(f"  rest of {f}: {'IDENTICAL' if same else 'DIFFER'}")
    return bad


def warnings(tree, tag):
    return tr_warnings(tree, OUT / f"{tag}.o", tag)


def base_tree():
    d = OUT / "base"
    if d.exists():
        shutil.rmtree(d)
    tops = subprocess.run(["git", "ls-tree", "--name-only", REV, "mod/"], cwd=REPO, check=True, capture_output=True, text=True).stdout.split()
    paths = ["mod/Nioh3Training/src", "mod/Nioh3Training/style", "mod/Nioh3BossRematch/src", "mod/shared", "mod/settings"] + [p for p in tops if p.endswith(".h")]
    paths = [p for p in paths if subprocess.run(["git", "cat-file", "-e", f"{REV}:{p}"], cwd=REPO).returncode == 0]
    tar = subprocess.run(["git", "archive", REV] + paths, cwd=REPO, check=True, capture_output=True).stdout
    tarfile.open(fileobj=io.BytesIO(tar)).extractall(d, filter="data")
    return d / "mod" / "Nioh3Training"


def main():
    OUT.mkdir(parents=True, exist_ok=True)
    srcs = {f: (TRAINING / "src" / f).read_text(encoding="utf-8").replace("\r\n", "\n") for f, _, _ in SPLITS}
    fails = check(srcs)
    for f, old, new in TAMPERS:
        assert srcs[f].count(old) == 1, old
        caught = check(dict(srcs, **{f: srcs[f].replace(old, new)}), quiet=True) > 0
        print(f"  tamper {f} {old[:50]!r}: {'CAUGHT' if caught else 'MISSED'}")
        fails += not caught
    wb, wn = warnings(base_tree(), "base"), warnings(TRAINING, "new")
    same = wb == wn
    print(f"warnings training.c: base {len(wb)}, split {len(wn)}: {'EQUAL' if same else 'DIFFER'}")
    if not same:
        print("  base only :", sorted(set(wb) - set(wn)), "\n  split only:", sorted(set(wn) - set(wb)))
    fails += not same
    fails += binding_gate(REV)
    shutil.rmtree(OUT, ignore_errors=True)
    print("ALL SPLIT PROOFS OK" if not fails else f"FAILED ({fails})")
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
