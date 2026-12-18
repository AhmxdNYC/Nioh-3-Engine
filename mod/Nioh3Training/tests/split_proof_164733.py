r"""split_proof_164733.py - offline proof for the cx-pc2 #164733 Training re-cut of the reverted RhTick (no game):
  training_pipes.h  RhTick  64 -> 43  (RhStart: the Return request body = arm the return, drop freezes/older trips, cancel a swap,
                                       fade to black; RhWorldTrip: phase 2 tail = WarpOtherWorld trip to the home world)
RhStart `static inline __attribute__((always_inline, nodebug))` (no locals); RhWorldTrip always_inline with debug (declares locals).
The original `g_rh.phase = 3; return;` is `g_rh.phase = 3;` in RhWorldTrip plus the caller's `return;`.
Each cut measured alone under tr_codegen first: both SAME. SrCardTick (61) released: its blocks write the function's 18 statics,
the only static-free cut (SrCardBlend, 4 lines) changed SmThread code.

    py -I tests/split_proof_164733.py [base-rev, default 20ca6d944 = rewrite/untangle with the #164733 claims]

Token proof as split_proof_164661 (helper body put back in place of its call gives the base function's C tokens; rest of the
file identical; tampers DIFFER; zig cc -Wall warnings equal; binding_gate) plus tr_codegen: training.c with build.bat's flags,
EVERY function identical, no call to a helper. Ends "ALL SPLIT PROOFS OK".
"""
import re
import shutil
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from split_proof_lib import TRAINING, base_text, compare, func_text, tokens, tr_warnings, binding_gate, tr_tree, tr_codegen  # noqa: E402

REV = sys.argv[1] if len(sys.argv) > 1 else "20ca6d944"
OUT = TRAINING / "build" / "split164733"
SPLITS = [  # (file, function, [(call text, helper, wrap the helper body in braces)])
    ("training_pipes.h", "RhTick", [
        ("RhStart(now);", "RhStart", False),
        ("RhWorldTrip(now);", "RhWorldTrip", False),
    ]),
]
HELPERS = [c[1] for _, _, calls in SPLITS for c in calls]
TAMPERS = [  # (file, old, new): each must make a rebuilt function DIFFER
    ("training_pipes.h", "        RhStart(now);", "        RhStart(now + 1);"),
    ("training_pipes.h", "RhWorldTrip(now); return;", "RhWorldTrip(now);"),
    ("training_pipes.h", "RhWorldTrip(now); return;", "RhWorldTrip(g_rh.tPh); return;"),
    ("training_pipes.h", "    g_rh.active = 1; g_rh.phase = 1;", "    g_rh.active = 1; g_rh.phase = 2;"),
    ("training_pipes.h", "    if (g_home.valid) { FadeWant(1, \"return to where I was\"); RhLoadScreen(1); }", "    if (g_home.valid) { FadeWant(1, \"return to where I was\"); }"),
    ("training_pipes.h", "g_xr.t0 = now; memcpy(g_xr.pos", "g_xr.t0 = now + 1; memcpy(g_xr.pos"),
    ("training_pipes.h", "    g_rh.phase = 3;\n}", "    g_rh.phase = 4;\n}"),
    ("training_pipes.h", "RhDone(\"mission state unreadable\"); return; }", "RhDone(\"mission state unreadable\"); }"),
    ("training_pipes.h", "        RhStart(now);\n", ""),
]



FILES = list(dict.fromkeys(r[0] for r in SPLITS))


def rel(f):
    return "mod/Nioh3Training/src/" + f


def body(src, name):
    return "\n".join(func_text(src, name).split("\n")[1:-1])


def rebuild(src, fn, calls):
    f = func_text(src, fn)
    for call, helper, wrap in calls:
        b = body(src, helper)
        if wrap:
            b = "{\n" + b + "\n}"
        assert f.count(call) <= 1, call
        f = f.replace(call, b)  # a changed call (tamper) stays in place and so DIFFERs
    return f


def rest(src, names):
    for n in names:
        src = src.replace(func_text(src, n), "")
    return tokens(src)


def undef(f, src):
    return src


def check(srcs, quiet=False):
    bad = 0
    for f, fn, calls in SPLITS:
        base, new = undef(f, base_text(REV, rel(f)).replace("\r\n", "\n")), undef(f, srcs[f])
        if quiet:
            bad += tokens(rebuild(new, fn, calls)) != tokens(func_text(base, fn))
        else:
            bad += compare(f"{fn} rebuilt vs {REV}", func_text(base, fn), rebuild(new, fn, calls))
    for f in FILES:  # rest of each file: minus every split function (base) / split function + helpers (new)
        rows = [r for r in SPLITS if r[0] == f]
        base = undef(f, base_text(REV, rel(f)).replace("\r\n", "\n"))
        same = rest(undef(f, srcs[f]), [n for _, fn, calls in rows for n in [fn] + [c[1] for c in calls]]) == rest(base, [fn for _, fn, _ in rows])
        bad += not same
        if not quiet:
            print(f"  rest of {f}: {'IDENTICAL' if same else 'DIFFER'}")
    return bad


def warnings(tree, tag):
    return tr_warnings(tree, OUT / f"{tag}.o", tag)


def main():
    OUT.mkdir(parents=True, exist_ok=True)
    srcs = {f: (TRAINING / "src" / f).read_text(encoding="utf-8").replace("\r\n", "\n") for f in FILES}
    fails = check(srcs)
    for f, old, new in TAMPERS:
        assert srcs[f].count(old) == 1, old
        caught = check(dict(srcs, **{f: srcs[f].replace(old, new)}), quiet=True) > 0
        print(f"  tamper {f} {old[:50]!r}: {'CAUGHT' if caught else 'MISSED'}")
        fails += not caught
    bt = tr_tree(REV, OUT / "base")
    wb, wn = warnings(bt, "base"), warnings(TRAINING, "new")
    same = wb == wn
    print(f"warnings training.c: base {len(wb)}, split {len(wn)}: {'EQUAL' if same else 'DIFFER'}")
    if not same:
        print("  base only :", sorted(set(wb) - set(wn)), "\n  split only:", sorted(set(wn) - set(wb)))
    fails += not same
    fails += tr_codegen(bt, TRAINING, OUT / "asm", helpers=HELPERS, show=("RhTick",))[0]
    fails += binding_gate(REV)
    shutil.rmtree(OUT, ignore_errors=True)
    print("ALL SPLIT PROOFS OK" if not fails else f"FAILED ({fails})")
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
