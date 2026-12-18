r"""split_proof_164067.py - offline proof for the cx-ally #164067 Training re-cuts of three #162913-reverted functions (no game):
  style_meter_game.h      SmFeed    697 -> 693  (SmFeedRankLog: the STYLE METER rank-change log block, condition kept in the caller;
                                                 SmFeedPulseClear: the closing pulse-reset loop)
  training_nofinisher.h   NfTick    222 -> 222  (NfTickGoldSet: the gold Ki bar on/off statement; same line count, one statement)
  training_native_entry.h EnterTick 146 -> 136  (EnterTickFallback: the in-mission arena fallback block; EnterTickBoxLog: the entry-box line)
Exec (306) was not split: its whole body sits in __try, and clang does not inline always_inline helpers into an SEH try body
(the helpers stayed out-of-line calls, measured).

Why #162913 found that "every cut changed code" and what these cuts avoid (measured on training.c, build.bat flags, async EH + debug info):
  1. A helper's PARAMETERS get DBG_VALUEs at the inline entry. When that entry follows an EH_LABEL, LLVM's async-EH rule "emit a nop
     if the instruction after an EH_LABEL loads/stores" sees the DBG_VALUE instead and drops the nop. Helpers that take parameters and
     declare no locals are therefore __attribute__((nodebug)) (no debug values; the instructions are unchanged).
  2. The reverse holds for a helper whose moved code declares locals: the base function already had debug values for them there, so
     it keeps debug info (SmFeedPulseClear, EnterTickFallback).
  3. A moved block that declares an ADDRESS-TAKEN local changes the async-EH state numbering (state stores / nops): none is moved.
  4. A moved string literal shifts the module's name-uniquing counter, renaming a later same-name function static (SmFeed.bl.3707,
     NfTick.nk.3994): every moved string sits after the last such static of its function.
Cuts that still changed code were dropped (NfTick hit / window / gold-over logs: register scheduling changed with or without nodebug).

    py -I tests/split_proof_164067.py [base-rev, default 2037a9263 = rewrite/untangle with the #164067 claims]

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

REV = sys.argv[1] if len(sys.argv) > 1 else "2037a9263"
OUT = TRAINING / "build" / "split164067"
SPLITS = [  # (file, function, [(call text, helper, wrap the helper body in braces)])
    ("style_meter_game.h", "SmFeed", [
        ("SmFeedRankLog(r0, a0, r1, a1, nh, nd, nk, nt, fight, act);", "SmFeedRankLog", True),
        ("SmFeedPulseClear();", "SmFeedPulseClear", False),
    ]),
    ("training_nofinisher.h", "NfTick", [
        ("NfTickGoldSet(gold);", "NfTickGoldSet", False),
    ]),
    ("training_native_entry.h", "EnterTick", [
        ("EnterTickFallback(now, r);", "EnterTickFallback", False),
        ("EnterTickBoxLog(box, r);", "EnterTickBoxLog", True),
    ]),
]
HELPERS = [c[1] for _, _, calls in SPLITS for c in calls]
TAMPERS = [  # (file, old, new): each must make a rebuilt function DIFFER
    ("style_meter_game.h", "SmFeedRankLog(r0, a0, r1, a1, nh, nd, nk, nt, fight, act);", "SmFeedRankLog(r0, a0, r1, a1, nh, nk, nd, nt, fight, act);"),
    ("style_meter_game.h", "if (lines++ < 400) Log(\"STYLE METER", "if (lines++ < 401) Log(\"STYLE METER"),
    ("style_meter_game.h", "for (int s = 0; s <= N3T_SLOTS; ++s) g_fp[s].pulse", "for (int s = 0; s < N3T_SLOTS; ++s) g_fp[s].pulse"),
    ("style_meter_game.h", "    SmFeedPulseClear();\n", ""),
    ("training_nofinisher.h", "if (gold && g_nf_dumpN <= 0) g_nf_dumpN = 48;", "if (gold && g_nf_dumpN <= 0) g_nf_dumpN = 24;"),
    ("training_native_entry.h", "int ok = FightNowImpl(r->mission);", "int ok = FightNowImpl(r->placement);"),
    ("training_native_entry.h", "EnterTickFallback(now, r);", "EnterTickFallback(now - 1, r);"),
    ("training_native_entry.h", "g_en.nudged = 1; Log(\"ENTER %s: script entry box", "g_en.moved = 1; Log(\"ENTER %s: script entry box"),
    ("training_native_entry.h", "if (box) EnterTickBoxLog(box, r);", "EnterTickBoxLog(box, r);"),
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
    fails += tr_codegen(bt, TRAINING, OUT / "asm", helpers=HELPERS, show=("SmFeed", "NfTick", "EnterTick"))[0]
    fails += binding_gate(REV)
    shutil.rmtree(OUT, ignore_errors=True)
    print("ALL SPLIT PROOFS OK" if not fails else f"FAILED ({fails})")
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
