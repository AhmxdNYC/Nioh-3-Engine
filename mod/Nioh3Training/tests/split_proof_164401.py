r"""split_proof_164401.py - offline proof for the cx-ally #164401 Training re-cuts of two reverted functions (no game):
  auto_moves.h        AmParse      109 -> 90  (AmParseFacts: the per-move fact flags after the spawn scan, nodebug: params only;
                                               AmParseKinds: the idle/attack/move kind and the sequence-link loops)
  style_meter_draw.h  SmRankUpDraw 102 -> 75  (SmRankUpB: the B rank-up katana draw-cut; SmRankUpA: the A rank-up lightning)
Third claimed function AsScriptArenaWalls (arena_walls.h) is NOT split: every cut measured changed AsScan (where it is inlined):
the event decode loop and the spawn loop (stack slots), the boss walk and the keep filter by pointer (+1 instr) or by value
(register swap), with and without nodebug. GateTick (tail stand-on-gate block) also changed GateTick (+2 instrs). Rules as
split_proof_164251 (nodebug only on param-only helpers, no moved statics or string literals).

    py -I tests/split_proof_164401.py [base-rev, default fc4ada95b = rewrite/untangle with the #164401 claims]

Token proof as split_proof_164251 (each helper body put back in place of its call gives the base function's C tokens; rest of each
file identical; tampers DIFFER; zig cc -Wall warnings equal; binding_gate) plus the shared codegen gate tr_codegen: training.c
compiled with build.bat's exact flags to assembly for base and split, EVERY function identical, no call to a helper.
Ends "ALL SPLIT PROOFS OK".
"""
import re
import shutil
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from split_proof_lib import TRAINING, base_text, compare, func_text, tokens, tr_warnings, binding_gate, tr_tree, tr_codegen  # noqa: E402

REV = sys.argv[1] if len(sys.argv) > 1 else "fc4ada95b"
OUT = TRAINING / "build" / "split164401"
SPLITS = [  # (file, function, [(call text, helper, wrap the helper body in braces)])
    ("auto_moves.h", "AmParse", [
        ("AmParseFacts(m, nonamb, dmg);", "AmParseFacts", False),
        ("AmParseKinds(t, na, top, incoming);", "AmParseKinds", False),
    ]),
    ("style_meter_draw.h", "SmRankUpDraw", [
        ("SmRankUpB(x, prev, r, dt, px, w, h, u, rc, ro);", "SmRankUpB", False),
        ("SmRankUpA(x, prev, r, dt, px, w, h, u, rc, ro, S);", "SmRankUpA", False),
    ]),
]
HELPERS = [c[1] for _, _, calls in SPLITS for c in calls]
TAMPERS = [  # (file, old, new): each must make a rebuilt function DIFFER
    ("auto_moves.h", "AmParseFacts(m, nonamb, dmg);", "AmParseFacts(m, dmg, nonamb);"),
    ("auto_moves.h", "m->proj = dmg > 0;", "m->proj = dmg > 1;"),
    ("auto_moves.h", "AmParseKinds(t, na, top, incoming);", "AmParseKinds(t, na - 1, top, incoming);"),
    ("auto_moves.h", "incoming[r] >= 5);", "incoming[r] >= 4);"),
    ("style_meter_draw.h", "SmRankUpB(x, prev, r, dt, px, w, h, u, rc, ro);", "SmRankUpB(x, prev, r, dt, px, w, h, u, ro, rc);"),
    ("style_meter_draw.h", "const float swing = 80.f, still = 260.f;", "const float swing = 80.f, still = 261.f;"),
    ("style_meter_draw.h", "SmRankUpA(x, prev, r, dt, px, w, h, u, rc, ro, S);", "SmRankUpA(x, prev, r, dt, px, h, w, u, rc, ro, S);"),
    ("style_meter_draw.h", "const float strike = 60.f, burn = 260.f;", "const float strike = 60.f, burn = 250.f;"),
    ("style_meter_draw.h", "        SmRankUpA(x, prev, r, dt, px, w, h, u, rc, ro, S);\n", ""),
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
    fails += tr_codegen(bt, TRAINING, OUT / "asm", helpers=HELPERS, show=("AmParse", "SmRankUpDraw"))[0]
    fails += binding_gate(REV)
    shutil.rmtree(OUT, ignore_errors=True)
    print("ALL SPLIT PROOFS OK" if not fails else f"FAILED ({fails})")
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
