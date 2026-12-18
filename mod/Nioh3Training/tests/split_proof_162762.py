r"""split_proof_162762.py - offline proof for the performance-pc2 #162762 Training splits (36-41 tier j, no game):
  arena_scan.h           AsMission      41 -> 24  (AsMissionStarts: the start-point loop; AsMissionBoxes: the trigger/boss box loop;
                                                   both verbatim, the loop inputs passed by value)
  training_entry_cover.h EntryCoverTick 40 -> 31  (EntryCoverGiveup: the recovery-exhausted block, 'return;' -> 'return 1;' + 'return 0;';
                                                   EntryCoverShow: the hide/show/cover lines after EcStep, verbatim)
  training_session.h     TrainTick      39 -> 23  (TrainNoDeathTick: NoDeath re-apply; TrainBeatenTick: the beaten retry block with its
                                                   comments; TrainBodyFadeTick: the dead body fade block with its comments; all verbatim)
Helpers are static inline __attribute__((always_inline)). AsMission and EntryCoverTick are inlined into their callers at -O2,
so the codegen check covers them through every function of training.c.

    py -I tests/split_proof_162762.py [base-rev, default 9822d4e32 = rewrite/untangle with the #162762 claims]

Token proof as split_proof_162682 (each helper body put back in place of its call must give the base function's C
tokens; rest of each file identical; tampers DIFFER; zig cc -Wall warnings equal; binding_gate), plus the shared codegen
gate split_proof_lib.tr_codegen: training.c compiled with build.bat's exact flags (read from build.bat, debug info kept)
to assembly for base and split, EVERY function's instruction stream identical and no call to a helper. Ends
"ALL SPLIT PROOFS OK".
"""
import re
import shutil
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from split_proof_lib import TRAINING, base_text, compare, func_text, tokens, tr_warnings, binding_gate, tr_tree, tr_codegen  # noqa: E402

REV = sys.argv[1] if len(sys.argv) > 1 else "9822d4e32"
OUT = TRAINING / "build" / "split162762"
SPLITS = [  # (file, function, [(call statement, helper, substitutions in the helper body, dropped final line)])
    ("arena_scan.h", "AsMission", [
        ("AsMissionStarts(m, d, n);", "AsMissionStarts", [], None),
        ("AsMissionBoxes(m, d, n, c, pool, trig, ntrig);", "AsMissionBoxes", [], None),
    ]),
    ("training_entry_cover.h", "EntryCoverTick", [
        ("if (EntryCoverGiveup()) return;", "EntryCoverGiveup", [(r"return 1;", "return;")], "return 0;"),
        ("EntryCoverShow(action);", "EntryCoverShow", [], None),
    ]),
    ("training_session.h", "TrainTick", [
        ("TrainNoDeathTick(now);", "TrainNoDeathTick", [], None),
        ("TrainBeatenTick(now);", "TrainBeatenTick", [], None),
        ("TrainBodyFadeTick(now);", "TrainBodyFadeTick", [], None),
    ]),
]
HELPERS = [c[1] for _, _, calls in SPLITS for c in calls]
TAMPERS = [  # (file, old, new): each must make a rebuilt function DIFFER
    ("arena_scan.h", "p->yaw = AsR1(AsF32(s + 0x4C));", "p->yaw = AsR1(AsF32(s + 0x48));"),
    ("arena_scan.h", "AsMissionStarts(m, d, n);", "AsMissionStarts(m, d, n - 1);"),
    ("arena_scan.h", "if (pool + no >= n) break;", "if (pool + no > n) break;"),
    ("arena_scan.h", "{\"BGM\", \"JUKE\", \"ITEM\", 0}", "{\"BGM\", \"JUKE\", \"ITEMS\", 0}"),
    ("arena_scan.h", "AsMissionBoxes(m, d, n, c, pool, trig, ntrig);", "AsMissionBoxes(m, d, n, c, pool, trig, ntrig - 1);"),
    ("training_entry_cover.h", "EntryCoverEnd(\"recovery exhausted\");", "EntryCoverEnd(\"recovery exhausted.\");"),
    ("training_entry_cover.h", "            return 1;", "            return 0;"),
    ("training_entry_cover.h", "if(action==EC_SHOW) EntryLs(1,", "if(action==EC_HIDE) EntryLs(1,"),
    ("training_entry_cover.h", "covered) { g_entryProtectUntil=GetTickCount()+500;", "covered) { g_entryProtectUntil=GetTickCount()+600;"),
    ("training_session.h", "now - g_nd_try >= 1000", "now - g_nd_try > 1000"),
    ("training_session.h", "TrainRetry(\"player beaten (Practice: retry in place)\");", "TrainRetry(\"player beaten\");"),
    ("training_session.h", "else TrainLost(); }", "else TrainRetry(\"x\"); }"),
    ("training_session.h", "if (FadeOutActor(g_nsp - 1, 30.0f))", "if (FadeOutActor(g_nsp - 1, 31.0f))"),
    ("training_session.h", "    TrainNoDeathTick(now);\n", ""),
]


FILES = list(dict.fromkeys(r[0] for r in SPLITS))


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
    for f in FILES:  # rest of each file: minus every split function (base) / split function + helpers (new)
        rows = [r for r in SPLITS if r[0] == f]
        base = base_text(REV, rel(f)).replace("\r\n", "\n")
        same = rest(srcs[f], [n for _, fn, calls in rows for n in [fn] + [c[1] for c in calls]]) == rest(base, [fn for _, fn, _ in rows])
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
    fails += tr_codegen(bt, TRAINING, OUT / "asm", helpers=HELPERS, show=("TrainTick",))[0]
    fails += binding_gate(REV)
    shutil.rmtree(OUT, ignore_errors=True)
    print("ALL SPLIT PROOFS OK" if not fails else f"FAILED ({fails})")
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
