r"""split_proof_162028.py - offline proof for the performance-pc2 #162028 Training splits (41-60 tier, no game):
  training_ki_break.h   KiBreakTick  60 -> 35  (KbInstallHooks / KbBreakStart / KbFinState / KbHitLog / KbBreakEnd)
  practice_stats_game.h PstHoldBreak 60 -> 26  (PstHbHold: the v2/v1 hold + AI-off tail, verbatim; its returns end the caller too)
  training_gate.h       SpPruneTick  59 -> 34  (SpPruneFindForm: neu/nchr by pointer; SpPruneRetarget)

    py -I tests/split_proof_162028.py [base-rev, default f2e9ea8d0 = rewrite/untangle before the split]

Each helper body is put back in place of its call statement (SpPruneFindForm's `*pneu`/`*pnchr` back to `neu`/`nchr`) and
the C token stream (comments/whitespace ignored) must be IDENTICAL to the base function; the rest of each file (minus the
split function and its helpers) must be token-identical too; tampers in every helper must DIFFER; training.c (the one TU)
compiled with build.bat's zig cc flags must give equal warnings for base and split sources. Ends "ALL SPLIT PROOFS OK".
"""
import io
import re
import shutil
import subprocess
import sys
import tarfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from split_proof_lib import TRAINING, REPO, base_text, bound_body, compare, func_text, tokens, tr_warnings, binding_gate  # noqa: E402

REV = sys.argv[1] if len(sys.argv) > 1 else "f2e9ea8d0"
OUT = TRAINING / "build" / "split162028"
SPLITS = [  # (file, function, [(call statement, helper, substitutions in the helper body)])
    ("training_ki_break.h", "KiBreakTick", [
        ("KbInstallHooks();", "KbInstallHooks", []),
        ("KbBreakStart(s, a, ai, ctrl, now, broken, kc, km, hc, hm, s23, exh, x5c, x74, x7c, x83, w0, w1, wA8);", "KbBreakStart", []),
        ("KbFinState(s, a, now, broken, fin, hc, hm, kc, km, s35, sB0, s2C, w0, w1);", "KbFinState", []),
        ("KbHitLog(s, a, now, broken, fin, hc, hm, kc, km, s23, s35, sB0, s2C, w0, w1);", "KbHitLog", []),
        ("KbBreakEnd(s, a, now, broken, hm, kc, km);", "KbBreakEnd", []),
    ]),
    ("practice_stats_game.h", "PstHoldBreak", [
        ("PstHbHold(s, a, st, ctrl, kc, now);", "PstHbHold", []),
    ]),
    ("training_gate.h", "SpPruneTick", [
        ("SpPruneFindForm(i, cur, n, &neu, &nchr);", "SpPruneFindForm", [(r"\*pneu\b", "neu"), (r"\*pnchr\b", "nchr")]),
        ("SpPruneRetarget(i, a, neu, nchr);", "SpPruneRetarget", []),
    ]),
]
TAMPERS = [  # (file, old, new): each must make a rebuilt function DIFFER
    ("training_ki_break.h", '"KIBRK SET hook A4F098: on"', '"KIBRK SET hook A4F098: ON"'),
    ("training_ki_break.h", "g_kb[s].tBreak = now; g_kb[s].dmgBreak = 0;", "g_kb[s].tBreak = now; g_kb[s].dmgBreak = 1;"),
    ("training_ki_break.h", "now - g_kb[s].tLastWin < 1500", "now - g_kb[s].tLastWin < 1501"),
    ("training_ki_break.h", "d * 10 >= hm", "d * 11 >= hm"),
    ("training_ki_break.h", "g_kb[s].finInBreak ? \"yes\" : \"no\"", "g_kb[s].finInBreak ? \"no\" : \"yes\""),
    ("practice_stats_game.h", "if (m & 4) *(volatile float*)(K + 0x58) = 0.0f;", "if (m & 4) *(volatile float*)(K + 0x58) = 1.0f;"),
    ("practice_stats_game.h", "now - g_pst_hb[s].tAi >= 100", "now - g_pst_hb[s].tAi >= 101"),
    ("practice_stats_game.h", "PstHbHold(s, a, st, ctrl, kc, now);", "PstHbHold(s, a, st, ctrl, 0, now);"),
    ("training_gate.h", "__try { nh = *(uint32_t*)(c + 4); }", "__try { nh = *(uint32_t*)(c + 8); }"),
    ("training_gate.h", "if (g_gg.actor == a) g_gg.actor = neu;", "if (g_gg.actor == a) g_gg.actor = 0;"),
    ("training_gate.h", "SpPruneFindForm(i, cur, n, &neu, &nchr);", "SpPruneFindForm(i, cur, n, &nchr, &neu);"),
    # arg binding (#162119): same body text, swapped parameter order / swapped call arguments must DIFFER
    ("training_ki_break.h", "uint64_t hm, float kc, float km) {", "uint64_t hm, float km, float kc) {"),
    ("training_ki_break.h", "KbBreakEnd(s, a, now, broken, hm, kc, km);", "KbBreakEnd(s, a, now, broken, hm, km, kc);"),
    ("practice_stats_game.h", "PstHbHold(s, a, st, ctrl, kc, now);", "PstHbHold(s, a, ctrl, st, kc, now);"),
]


def rel(f):
    return "mod/Nioh3Training/src/" + f


def body(src, name):
    return "\n".join(func_text(src, name).split("\n")[1:-1])


def rebuild(src, fn, calls):
    f = func_text(src, fn)
    for call, helper, subs in calls:
        b = bound_body(src, helper, call)  # parameters bound to this call's arguments (split_bind)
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
        same = rest(new, [fn] + [h for _, h, _ in calls]) == rest(base, [fn])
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
