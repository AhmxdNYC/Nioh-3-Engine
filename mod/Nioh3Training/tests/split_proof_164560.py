r"""split_proof_164560.py - offline proof for the cx-ally #164560 Training re-cuts of three reverted 60-100 line functions (no game):
  training_crossworld.h    FightNowImpl     97 -> 63  (FightNowNative: the native-first branch; FightNowFellPlace: floor-safe placement
                                                       after a fall; FightNowArenaAt: the anchored 'start' row's StartArena tail)
  style_result_draw.h      SrComposeBase    96 -> 52  (SrComposeHead: title + final points + Nioh rank; SrComposeStats: the two stat
                                                       columns. `#define SRX` moved from the body to just above SrComposeHead.)
  training_native_entry.h  NativeRosterTick 87 -> 75  (RosterAttachNext: the missing dynamic member attach, nodebug: params only)
Cuts measured and NOT taken (each changed the function's code under tr_codegen): FightNowImpl whole anchored-'start' block (branch
shape of the g_cfg_anchor test, debug and nodebug); NativeRosterTick bar re-ask block, kill-with-nothing-live block (debug and
nodebug), wake block (changed RosterWakeMember). Rules as split_proof_164401.

    py -I tests/split_proof_164560.py [base-rev, default f2a9d9bbe = rewrite/untangle with the #164560 claims]

Token proof as split_proof_164401 (each helper body put back in place of its call gives the base function's C tokens; rest of each
file identical, after dropping the first `#define SRX` line of style_result_draw.h on both sides; tampers DIFFER; zig cc -Wall
warnings equal; binding_gate) plus tr_codegen: training.c with build.bat's flags, EVERY function identical, no call to a helper.
Ends "ALL SPLIT PROOFS OK".
"""
import re
import shutil
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from split_proof_lib import TRAINING, base_text, compare, func_text, tokens, tr_warnings, binding_gate, tr_tree, tr_codegen  # noqa: E402

REV = sys.argv[1] if len(sys.argv) > 1 else "f2a9d9bbe"
OUT = TRAINING / "build" / "split164560"
SPLITS = [  # (file, function, [(call text, helper, wrap the helper body in braces)])
    ("training_crossworld.h", "FightNowImpl", [
        ("return FightNowNative(nativeRow);", "FightNowNative", False),
        ("return FightNowFellPlace(r, b);", "FightNowFellPlace", False),
        ("return FightNowArenaAt(r, pp, b);", "FightNowArenaAt", False),
    ]),
    ("style_result_draw.h", "SrComposeBase", [
        ("SrComposeHead(ref, px, W, H, k, r);", "SrComposeHead", False),
        ("SrComposeStats(ref, px, W, H, k, r);", "SrComposeStats", False),
    ]),
    ("training_native_entry.h", "NativeRosterTick", [
        ("RosterAttachNext(next, now);", "RosterAttachNext", False),
    ]),
]
HELPERS = [c[1] for _, _, calls in SPLITS for c in calls]
DEFINE = "#define SRX(v) ((int)((v) * k + 0.5f))\n"
TAMPERS = [  # (file, old, new): each must make a rebuilt function DIFFER
    ("training_crossworld.h", "return FightNowFellPlace(r, b);", "return FightNowFellPlace(r, r->b);"),
    ("training_crossworld.h", "g_en.t0 = GetTickCount(); g_en.active = 1; g_en.route = 1;", "g_en.t0 = GetTickCount(); g_en.active = 1; g_en.route = 2;"),
    ("training_crossworld.h", "fabsf(b[1] - pp[1]) < 300.0f;", "fabsf(b[1] - pp[1]) < 301.0f;"),
    ("training_crossworld.h", "return FightNowArenaAt(r, pp, b);", "return FightNowArenaAt(r, b, pp);"),
    ("style_result_draw.h", "SrComposeHead(ref, px, W, H, k, r);", "SrComposeHead(ref, px, H, W, k, r);"),
    ("style_result_draw.h", "SrComposeStats(ref, px, W, H, k, r);", "SrComposeStats(ref, px, W, H, k + 1, r);"),
    ("style_result_draw.h", 'lab[S_APM] = "APM";', 'lab[S_APM] = "APM ";'),
    ("style_result_draw.h", "    SrComposeStats(ref, px, W, H, k, r);\n", ""),
    ("training_native_entry.h", "g_tr.round = 1;", "g_tr.round = 2;"),
    ("training_native_entry.h", "RosterAttachNext(next, now);", "RosterAttachNext(next, now + 1);"),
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
    """style_result_draw.h: the split moves the first `#define SRX` from inside SrComposeBase to above SrComposeHead; drop it on both sides."""
    if f != "style_result_draw.h":
        return src
    assert DEFINE in src
    return src.replace(DEFINE, "", 1)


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
    fails += tr_codegen(bt, TRAINING, OUT / "asm", helpers=HELPERS, show=("FightNowImpl", "SrComposeBase", "NativeRosterTick"))[0]
    fails += binding_gate(REV)
    shutil.rmtree(OUT, ignore_errors=True)
    print("ALL SPLIT PROOFS OK" if not fails else f"FAILED ({fails})")
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
