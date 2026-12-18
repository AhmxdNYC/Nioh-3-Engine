r"""split_proof_162481.py - offline proof for the performance-ally #162481 Training splits (41-60 tier, no game):
  boss_insert_gateprobe.h BiGateProbe  59 -> 40 (BiGpPos: per-gadget +0x120 position / +0x2C0 key block, counters by
                                                 pointer; BiGpNearLog: nearest-gadget log loop; BiGpSummary: positions +
                                                 class histogram summary logs)
  training_gold_ki.h      GoldQuad     56 -> 21 (GqDump: 'nofindump' block; GqTest: 'nofintest' body; GqGold: the
                                                 g_nf_gold / g_nf_goldw chain, return -> return 1, caller `if (GqGold(q)) return;`;
                                                 GqLearn: the learn tail, verbatim incl. its void returns)
  arena_tables.h          AsScriptTrig 55 -> 32 (AsScriptTrigWalk: the op-walker block, returns the updated nout)
Every helper is `static inline __attribute__((always_inline))` (Training is built by zig clang; mingw's __forceinline
macro cannot follow `static` in C): zig -O2 leaves 0 helper symbols.

    py -I tests/split_proof_162481.py [base-rev, default 462923152 = rewrite/untangle tip under the split + claims]

Each call is replaced by the helper body with its parameters BOUND to the call's arguments (split_bind.bind, so a
swapped argument no longer rebuilds), plus the listed reverse edits; the C token stream must be IDENTICAL to the base
function; the rest of each file (minus the split functions and their helpers) must be token-identical; tampers must
DIFFER; training.c compiled with build.bat's zig cc flags gives equal warnings; binding_gate aligns every call.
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
from split_proof_lib import TRAINING, REPO, base_text, compare, func_text, tokens, tr_warnings, binding_gate, bound_body  # noqa: E402

REV = sys.argv[1] if len(sys.argv) > 1 else "462923152"
OUT = TRAINING / "build" / "split162481"
# (file, function, [(call statement in the caller, call expression, helper, [(regex, repl) on the bound body], wrap in braces)])
SPLITS = [
    ("boss_insert_gateprobe.h", "BiGateProbe", [
        ("BiGpPos(id, g, door, c, nl, &nn, &keyOk, &posN, &inR, &partAgree);", None, "BiGpPos", [], True),
        ("BiGpNearLog(snap, nl, nn);", None, "BiGpNearLog", [], False),
        ("BiGpSummary(snap, posN, partAgree, keyOk, inR, total, place, rows, miss, mism, nearN, c, doors, moved, logged, cls, ok);", None, "BiGpSummary", [], False),
    ]),
    ("training_gold_ki.h", "GoldQuad", [
        ("GqDump(q);", None, "GqDump", [], True),
        ("GqTest(q);", None, "GqTest", [], False),
        ("if (GqGold(q)) return;", "GqGold(q)", "GqGold", [(r"\s*return 0 ;\s*$", ""), (r"\breturn 1 ;", "return ;")], False),
        ("GqLearn(el, w, ki, hp, rgba, y0, y1);", None, "GqLearn", [], False),
    ]),
    ("arena_tables.h", "AsScriptTrig", [
        ("nout = AsScriptTrigWalk(d, n, i, symOf, cnt, names, nlen, outv, nout);", "AsScriptTrigWalk(d, n, i, symOf, cnt, names, nlen, outv, nout)",
         "AsScriptTrigWalk", [(r"\s*return nout ;\s*$", "")], True),
    ]),
]
TAMPERS = [  # (file, old, new): each must make a rebuilt function DIFFER
    ("boss_insert_gateprobe.h", "&& k2 == id) ++*keyOk;", "&& k2 != id) ++*keyOk;"),
    ("boss_insert_gateprobe.h", "BiNearAdd(nl, nn, BI_GP_NEAREST", "BiNearAdd(nl, nn, BI_GP_NEAREST - 1"),
    ("boss_insert_gateprobe.h", "fabsf(pp[2] - q[2]) < 1.0f) ++*partAgree;", "fabsf(pp[2] - q[2]) < 1.0f) ++*inR;"),
    ("boss_insert_gateprobe.h", "&inR, &partAgree);", "&partAgree, &inR);"),
    ("boss_insert_gateprobe.h", "BiRdMem(g + 0x26D, &cull, 1);\n        if", "BiRdMem(g + 0x26C, &cull, 1);\n        if"),
    ("boss_insert_gateprobe.h", "if (cls[k] && hl < (int)sizeof hist - 16)", "if (cls[k] && hl < (int)sizeof hist - 8)"),
    ("boss_insert_gateprobe.h", "    BiGpNearLog(snap, nl, nn);\n", ""),
    ("training_gold_ki.h", "hh > 0.5f && (w < 0 ? -w : w) / hh > 20.0f", "hh > 0.5f && (w < 0 ? -w : w) / hh > 25.0f"),
    ("training_gold_ki.h", "int k = (int)(f[4] / 0.0625f + 0.5f) & 15;", "int k = (int)(f[4] / 0.0625f + 0.5f) & 7;"),
    ("training_gold_ki.h", "if (NfIsKiFill(q)) { if (g_nf_uv) NfGoldUv(q); GoldPaint(q); return 1; }", "if (NfIsKiFill(q)) { if (g_nf_uv) NfGoldUv(q); GoldPaint(q); }"),
    ("training_gold_ki.h", "c[3] = (uint8_t)(c[3] * (1.0f - w)); } return 1; }", "c[3] = (uint8_t)(c[3] * (1.0f - w)); } return 0; }"),
    ("training_gold_ki.h", "if (fabsf(r - ki) < 0.06f) {", "if (fabsf(r - ki) < 0.05f) {"),
    ("training_gold_ki.h", "if (sc >= 3 && g_ngold < 8) {", "if (sc >= 2 && g_ngold < 8) {"),
    ("training_gold_ki.h", "GqLearn(el, w, ki, hp, rgba, y0, y1);", "GqLearn(el, w, hp, ki, rgba, y0, y1);"),
    ("arena_tables.h", "if (ro[s] == 0x29 && !AsSetHas(*outv, nout, rv[s]))", "if (ro[s] == 0x29 && !AsSetHas(*outv, nr, rv[s]))"),
    ("arena_tables.h", "if (o > 0x5f || i + 2 + ln > n) break;", "if (o > 0x5f || i + 2 + ln >= n) break;"),
    ("arena_tables.h", "outv, nout);\ndone:", "outv, 0);\ndone:"),
]
FILES = list(dict.fromkeys(r[0] for r in SPLITS))


def rel(f):
    return "mod/Nioh3Training/src/" + f


def rebuild(src, fn, calls):
    f = " ".join(tokens(func_text(src, fn)))
    for stmt, expr, helper, subs, wrap in calls:
        b = bound_body(src, helper, expr or stmt)
        for a, r in subs:
            b = re.sub(a, r, b)
        if wrap:
            b = "{ " + b + " }"
        st = " ".join(tokens(stmt))
        assert f.count(st) <= 1, stmt
        f = f.replace(st, b)  # a changed call (tamper) stays in place and so DIFFERs
    return f


def rest(src, names):
    for n in names:
        src = src.replace(func_text(src, n), "")
    return tokens(src)


def check(srcs, quiet=False):
    bad = 0
    for f, fn, calls in SPLITS:
        base = base_text(REV, rel(f)).replace("\r\n", "\n")
        try:
            rb = rebuild(srcs[f], fn, calls)
        except Exception as e:  # a tamper that breaks binding / the call text
            if not quiet:
                print(f"{fn}: rebuild failed: {e}")
            bad += 1
            continue
        if quiet:
            bad += tokens(rb) != tokens(func_text(base, fn))
        else:
            bad += compare(f"{fn} rebuilt vs {REV}", func_text(base, fn), rb)
    for f in FILES:
        rows = [r for r in SPLITS if r[0] == f]
        base = base_text(REV, rel(f)).replace("\r\n", "\n")
        same = rest(srcs[f], [n for _, fn, calls in rows for n in [fn] + [c[2] for c in calls]]) == rest(base, [fn for _, fn, _ in rows])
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
    srcs = {f: (TRAINING / "src" / f).read_text(encoding="utf-8").replace("\r\n", "\n") for f in FILES}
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
