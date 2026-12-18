r"""split_proof_164251.py - offline proof for the cx-ally #164251 Training re-cuts of three reverted functions (no game):
  style_meter_draw.h  SmCompose     137 -> 100  (SmComposePlain: the no-sprite plain-text fallback; SmComposePops: the pop-up lines block)
  frame_meter_game.h  FmFeed        115 -> 110  (FmFeedBusy: the valid/busy slot loop; FmFeedFollow: the "following a new boss" reset)
  frame_meter_game.h  FmKiPressTick 130 -> 123  (FmKiPressInstall: the hook install calls)
Rules from #164067 (see split_proof_164067): nodebug only on helpers that take parameters and declare no locals (FmFeedBusy's loop
counters are measured fine with nodebug); helpers that declare locals keep debug info; no moved address-taken local under __try;
string literals moved only after the function's last named static (FmFeed: after the KI PULSE statics; FmKiPressTick: none moved).
Dropped, measured: SmCompose milestone line (SmRender changed), FmKiPressTick KIR1/KIPICK log (FmFeed, where it is inlined, changed
with and without nodebug).
Gate owner note (not part of this gate): asm_funcs could canonicalize the module-uniquing suffix of function statics (name.N) so a
moved string literal that only renumbers later statics stops counting as a code change.

    py -I tests/split_proof_164251.py [base-rev, default 240480850 = rewrite/untangle with the #164251 claims]

Token proof as split_proof_162762 (each helper body put back in place of its call gives the base function's C tokens; rest of each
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

REV = sys.argv[1] if len(sys.argv) > 1 else "240480850"
OUT = TRAINING / "build" / "split164251"
SPLITS = [  # (file, function, [(call text, helper, wrap the helper body in braces)])
    ("style_meter_draw.h", "SmCompose", [
        ("SmComposePlain(mem, px, c, st, g, w, h, rank, y, right);", "SmComposePlain", False),
        ("SmComposePops(mem, px, c, st, w, h, mid, gaugeBottom);", "SmComposePops", False),
    ]),
    ("frame_meter_game.h", "FmFeed", [
        ("FmFeedBusy(valid, busy);", "FmFeedBusy", False),
        ("FmFeedFollow(s);", "FmFeedFollow", False),
    ]),
    ("frame_meter_game.h", "FmKiPressTick", [
        ("FmKiPressInstall();", "FmKiPressInstall", False),
    ]),
]
HELPERS = [c[1] for _, _, calls in SPLITS for c in calls]
TAMPERS = [  # (file, old, new): each must make a rebuilt function DIFFER
    ("style_meter_draw.h", "SmComposePlain(mem, px, c, st, g, w, h, rank, y, right);", "SmComposePlain(mem, px, c, st, g, h, w, rank, y, right);"),
    ("style_meter_draw.h", "RGB(230, 60, 40)", "RGB(230, 60, 41)"),
    ("style_meter_draw.h", "SmComposePops(mem, px, c, st, w, h, mid, gaugeBottom);", "SmComposePops(mem, px, c, st, w, h, mid, gaugeBottom + 1);"),
    ("style_meter_draw.h", "SmMaskOver(px, w, h, tpx, TW, TH, ox + 2, oy + 2, 0x000000, a * 0.75f);", "SmMaskOver(px, w, h, tpx, TW, TH, ox + 2, oy + 2, 0x000000, a * 0.7f);"),
    ("frame_meter_game.h", "for (int w = 0; w < FP_WIN && valid[i] && !busy[i]; ++w)", "for (int w = 0; w < FP_WIN && valid[i]; ++w)"),
    ("frame_meter_game.h", "    FmFeedBusy(valid, busy);\n", ""),
    ("frame_meter_game.h", "Log(\"FRAME METER: following %s (chr %u)\"", "Log(\"FRAME METER: following %s (chr %d)\""),
    ("frame_meter_game.h", "    if (!g_kp_pick_hooked) FmPickInstall();\n", ""),
    ("frame_meter_game.h", "    FmKiPressInstall();\n", ""),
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
    fails += tr_codegen(bt, TRAINING, OUT / "asm", helpers=HELPERS, show=("SmCompose", "FmFeed", "FmKiPressTick"))[0]
    fails += binding_gate(REV)
    shutil.rmtree(OUT, ignore_errors=True)
    print("ALL SPLIT PROOFS OK" if not fails else f"FAILED ({fails})")
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
