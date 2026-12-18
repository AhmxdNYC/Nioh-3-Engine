r"""split_proof_164732.py - offline proof for the cx-ally #164732 Training re-cuts of two reverted 60-100 line functions (no game):
  style_meter_game.h  SmThread        77 -> 65  (SmComboSt: combo counter + milestone banner fields of the draw state)
  boss_insert_game.h  BossInsertTick  66 -> 54  (BiRearmTick: API re-arm of a new target; BiSpawnNow: CreateDynamic + log + probes)
AsScan (arena_scan.h, 65) is not cut: its id-table and mission-table structure searches change AsScan's code as helpers
(pointer and by-value forms, with and without nodebug); released row.
BiRearmTick is `always_inline, nodebug` (no parameters); SmComboSt / BiSpawnNow declare locals: `always_inline` with debug info.
Every cut was measured alone under tr_codegen first (14 variants); the 3 kept cuts are SAME alone and together.

    py -I tests/split_proof_164732.py [base-rev, default 3f4cbeed2 = rewrite/untangle under this branch]

Token proof as split_proof_164661, but each helper body is bound to its call's arguments (bound_body / split_bind: `&in` +
`in->f` gives `in.f`), so a swapped or wrong argument no longer rebuilds the base function. Rest of each file identical;
tampers DIFFER; zig cc -Wall warnings equal; binding_gate; tr_codegen: training.c with build.bat's flags, EVERY function
identical, no call to a helper. Ends "ALL SPLIT PROOFS OK".
"""
import re
import shutil
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from split_proof_lib import TRAINING, base_text, bound_body, compare, func_text, tokens, tr_warnings, binding_gate, tr_tree, tr_codegen  # noqa: E402

REV = sys.argv[1] if len(sys.argv) > 1 else "3f4cbeed2"
OUT = TRAINING / "build" / "split164732"
SPLITS = [  # (file, function, [(call text, helper, wrap the helper body in braces)])
    ("style_meter_game.h", "SmThread", [
        ("SmComboSt(&st, now);", "SmComboSt", True),
    ]),
    ("boss_insert_game.h", "BossInsertTick", [
        ("BiRearmTick();", "BiRearmTick", False),
        ("BiSpawnNow(&in, a);", "BiSpawnNow", False),
    ]),
]
HELPERS = [c[1] for _, _, calls in SPLITS for c in calls]
TAMPERS = [  # (file, old, new): each must make a rebuilt function DIFFER
    ("style_meter_game.h", "SmComboSt(&st, now);", "SmComboSt(&st, now + 1);"),
    ("style_meter_game.h", "if (cmb >= 2) { cmbShow = cmb;", "if (cmb >= 3) { cmbShow = cmb;"),
    ("style_meter_game.h", "st->mileMs = ma;", "st->mileMs = -ma;"),
    ("style_meter_game.h", "        SmComboSt(&st, now);\n", ""),
    ("boss_insert_game.h", "    BiRearmTick();\n", ""),
    ("boss_insert_game.h", "g_bi.epoch = e; g_bi_lastWhy = -1;", "g_bi.epoch = e; g_bi_lastWhy = -2;"),
    ("boss_insert_game.h", "BiSpawnNow(&in, a);", "BiSpawnNow(&in, BI_SPAWN);"),
    ("boss_insert_game.h", "BiGateProbeTick(a, in->now);", "BiGateProbeTick(a, in->now + 1);"),
    ("boss_insert_game.h", "in->ms28, in->ms14, g_bi.epoch, g_bi_cfg.chr, owner,", "in->ms14, in->ms28, g_bi.epoch, g_bi_cfg.chr, owner,"),
    ("boss_insert_game.h", "uint32_t owner = PickOwnerEx(1);", "uint32_t owner = PickOwnerEx(0);"),
]



FILES = list(dict.fromkeys(r[0] for r in SPLITS))


def rel(f):
    return "mod/Nioh3Training/src/" + f


def body(src, name):
    return "\n".join(func_text(src, name).split("\n")[1:-1])


def site(f, helper):
    """the helper's call statement as written in f (a tampered argument list included), or None"""
    k = f.find(helper + "(")
    if k < 0:
        return None
    d, j = 0, k + len(helper)
    while True:
        d += {"(": 1, ")": -1}.get(f[j], 0)
        j += 1
        if d == 0:
            break
    return f[k:j] + (";" if f[j:j + 1] == ";" else "")


def rebuild(src, fn, calls):
    f = func_text(src, fn)
    for _call, helper, wrap in calls:
        call = site(f, helper)
        if call is None:  # call removed (tamper): nothing to put back, so the function DIFFERs
            continue
        assert f.count(call) == 1, call
        b = bound_body(src, helper, call)  # parameters bound to this call's arguments (split_bind)
        if wrap:
            b = "{\n" + b + "\n}"
        f = f.replace(call, b)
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
    fails += tr_codegen(bt, TRAINING, OUT / "asm", helpers=HELPERS, show=("SmThread", "BossInsertTick"))[0]
    fails += binding_gate(REV)
    shutil.rmtree(OUT, ignore_errors=True)
    print("ALL SPLIT PROOFS OK" if not fails else f"FAILED ({fails})")
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
