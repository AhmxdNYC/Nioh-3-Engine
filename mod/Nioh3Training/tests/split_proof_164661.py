r"""split_proof_164661.py - offline proof for the cx-ally #164661 Training re-cuts of three reverted 60-100 line functions (no game):
  style_displace.h  SmDispStep    69 -> 62  (SmDispNewUse: a new use's start; SmDispTrack: span/candidate max distance + turn;
                                             SmDispWinOpen: boss window open tick)
  move_repeat.h     MvRepeatPick  73 -> 64  (MvLastStop: native death/reaction pick stops Last N; MvGapHold: gap hold -> idle;
                                             MvRepStep: step to the next captured move)
  training_arena.h  ArenaTick     64 -> 49  (ArenaLoadEnd: LoadingScreenEndMs fade-in; ArenaSpawn: CreateDynamic + boss start)
All helpers `static inline __attribute__((always_inline, nodebug))` except MvRepStep / ArenaSpawn (declare locals: keep debug).
Every cut was measured alone under tr_codegen first; all 8 SAME (SmDispTrack with debug changed SmFeed, so it is nodebug).

    py -I tests/split_proof_164661.py [base-rev, default 75004cefc = rewrite/untangle with the #164661 claims + #164560 merge]

Token proof as split_proof_164560 (each helper body put back in place of its call gives the base function's C tokens; rest of each
file identical; tampers DIFFER; zig cc -Wall warnings equal; binding_gate) plus tr_codegen: training.c with build.bat's flags, EVERY
function identical, no call to a helper. Ends "ALL SPLIT PROOFS OK".
"""
import re
import shutil
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from split_proof_lib import TRAINING, base_text, compare, func_text, tokens, tr_warnings, binding_gate, tr_tree, tr_codegen  # noqa: E402

REV = sys.argv[1] if len(sys.argv) > 1 else "75004cefc"
OUT = TRAINING / "build" / "split164661"
SPLITS = [  # (file, function, [(call text, helper, wrap the helper body in braces)])
    ("style_displace.h", "SmDispStep", [
        ("SmDispNewUse(d, in, t);", "SmDispNewUse", False),
        ("SmDispTrack(d, in);", "SmDispTrack", False),
        ("SmDispWinOpen(d, c, in);", "SmDispWinOpen", False),
    ]),
    ("move_repeat.h", "MvRepeatPick", [
        ("return MvLastStop(st, chr, id);", "MvLastStop", False),
        ("return MvGapHold(i, st, chr, id, now, gap);", "MvGapHold", False),
        ("return MvRepStep(i, st, chr, id, rep, now, gap);", "MvRepStep", False),
    ]),
    ("training_arena.h", "ArenaTick", [
        ("ArenaLoadEnd(now, dt);", "ArenaLoadEnd", False),
        ("ArenaSpawn(b, owner, now, dt);", "ArenaSpawn", False),
    ]),
]
HELPERS = [c[1] for _, _, calls in SPLITS for c in calls]
TAMPERS = [  # (file, old, new): each must make a rebuilt function DIFFER
    ("style_displace.h", "d->uOn = 1; d->use = in->use;", "d->uOn = 2; d->use = in->use;"),
    ("style_displace.h", "SmDispTrack(d, in);", "SmDispTrack(d, in + 1);"),
    ("style_displace.h", "SmDispWinOpen(d, c, in);", "SmDispWinOpen(d, c + 1, in);"),
    ("style_displace.h", "d->pre = 1; d->preP[0]", "d->pre = 2; d->preP[0]"),
    ("move_repeat.h", "return MvLastStop(st, chr, id);", "return MvLastStop(st, id, chr);"),
    ("move_repeat.h", "MvRepArm(chr, 0, 0, 0);", "MvRepArm(chr, 0, 0, 1);"),
    ("move_repeat.h", "return MvGapHold(i, st, chr, id, now, gap);", "return MvGapHold(i, st, chr, id, now, -gap);"),
    ("move_repeat.h", "return MvRepStep(i, st, chr, id, rep, now, gap);", "return MvRepStep(i, st, id, chr, rep, now, gap);"),
    ("move_repeat.h", "rep = MvRepNext(i);", "rep = MvRepNext(i + 1);"),
    ("training_arena.h", "ArenaLoadEnd(now, dt);", "ArenaLoadEnd(dt, now);"),
    ("training_arena.h", "FadeWant(0, \"lsend\");", "FadeWant(1, \"lsend\");"),
    ("training_arena.h", "ArenaSpawn(b, owner, now, dt);", "ArenaSpawn(b, owner, dt, now);"),
    ("training_arena.h", "g_ar.spawned = 1; g_ar.tSpawn = now;", "g_ar.spawned = 1; g_ar.tSpawn = now + 1;"),
    ("training_arena.h", "    ArenaSpawn(b, owner, now, dt);\n", ""),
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
    fails += tr_codegen(bt, TRAINING, OUT / "asm", helpers=HELPERS, show=("SmDispStep", "MvRepeatPick", "ArenaTick"))[0]
    fails += binding_gate(REV)
    shutil.rmtree(OUT, ignore_errors=True)
    print("ALL SPLIT PROOFS OK" if not fails else f"FAILED ({fails})")
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
