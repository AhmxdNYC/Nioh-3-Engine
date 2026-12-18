r"""split_proof_162636.py - offline proof for the performance-pc2 #162636 Training splits (41-60 tier h, no game):
  frame_meter_game.h    FmThread     47 -> 30  (FmThreadWant: the 'is the meter wanted' block + its logs, verbatim; returns want)
  soul_core_swap_game.h ScwApplyYang 46 -> 39  (ScwYangRestoreDpad: the d-pad shortcut put-back loop, verbatim)
  aggro.h               AggroTick    46 -> 15  (AgScanBosses: the per-boss scan block, verbatim; 'nc' passed and returned)
Helpers are static inline __attribute__((always_inline)). Cuts were picked so the -O2 code stays identical (cuts that
changed it were dropped: FmThread cuts passing 'have' or the place/pump lines, ScwApplyYang's slot put-back loop which
reorders stack slots of its address-taken locals).

    py -I tests/split_proof_162636.py [base-rev, default 0f9ea0517 = rewrite/untangle with the #162636 claims]

Token proof as split_proof_162528 (each helper body put back in place of its call must give the base function's C
tokens; rest of each file identical; tampers DIFFER; zig cc -Wall warnings equal; binding_gate), plus a codegen check:
training.c compiled with build.bat's zig flags to assembly (-S -O2 -g0) for base and split, EVERY function's
instruction stream (labels masked; a helper's function-static names mapped back to the split function's) must be
identical and the split assembly must contain no call to a helper. Ends "ALL SPLIT PROOFS OK".
"""
import io
import re
import shutil
import subprocess
import sys
import tarfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from split_proof_lib import TRAINING, REPO, TR_CFLAGS, zig_cc, base_text, compare, func_text, tokens, tr_warnings, binding_gate  # noqa: E402

REV = sys.argv[1] if len(sys.argv) > 1 else "0f9ea0517"
OUT = TRAINING / "build" / "split162636"
SPLITS = [  # (file, function, [(call statement, helper, substitutions in the helper body, dropped final line)])
    ("frame_meter_game.h", "FmThread", [
        ("const int want = FmThreadWant();", "FmThreadWant", [], "return want;"),
    ]),
    ("soul_core_swap_game.h", "ScwApplyYang", [
        ("ScwYangRestoreDpad(scb);", "ScwYangRestoreDpad", [], None),
    ]),
    ("aggro.h", "AggroTick", [
        ("nc = AgScanBosses(chase, nc, vis, now);", "AgScanBosses", [], "return nc;"),
    ]),
]
HELPERS = [c[1] for _, _, calls in SPLITS for c in calls]
STATIC_OWNER = {"FmThreadWant": "FmThread", "AgScanBosses": "AggroTick", "ScwYangRestoreDpad": "ScwApplyYang"}
TAMPERS = [  # (file, old, new): each must make a rebuilt function DIFFER
    ("frame_meter_game.h", "const int have = g_fm_show || g_fmp_show;", "const int have = g_fm_show && g_fmp_show;"),
    ("frame_meter_game.h", "if (have && gameMenu != lastGm && gmLogs < 60)", "if (have && gameMenu != lastGm && gmLogs < 61)"),
    ("frame_meter_game.h", "if (want && !toldOn) { toldOn = 1;", "if (want && !toldOn) { toldOn = 2;"),
    ("frame_meter_game.h", "const int want = FmThreadWant();", "const int want = !FmThreadWant();"),
    ("soul_core_swap_game.h", "if (scb[o] < 0 || now == scb[o]) continue;", "if (scb[o] <= 0 || now == scb[o]) continue;"),
    ("soul_core_swap_game.h", "if (ok) { g_scw_sc[o] = scb[o]; g_scw_sc_known[o] = 1; }", "if (ok) { g_scw_sc[o] = scb[o]; g_scw_sc_known[o] = 0; }"),
    ("soul_core_swap_game.h", "    ScwYangRestoreDpad(scb);\n    return SCW_REFUSED;", "    return SCW_REFUSED;\n    ScwYangRestoreDpad(scb);"),
    ("aggro.h", "if (d > (float)g_cfg_aggro_range && nc < MV_CHASE_MAX) chase[nc++] = st;", "if (d >= (float)g_cfg_aggro_range && nc < MV_CHASE_MAX) chase[nc++] = st;"),
    ("aggro.h", "if (cs && nc < MV_CHASE_MAX) { chase[nc++] = cs; vis[sl] = 1; }", "if (cs && nc < MV_CHASE_MAX) { chase[nc++] = cs; vis[sl] = 0; }"),
    ("aggro.h", "nc = AgScanBosses(chase, nc, vis, now);", "nc = AgScanBosses(chase, 0, vis, now);"),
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


def asm_funcs(path):
    """function label -> instruction lines (local labels, string/const pool names masked; directives dropped)"""
    F, cur = {}, None
    for line in path.read_text(errors="replace").splitlines():
        m = re.match(r"^([A-Za-z_][\w.$]*):", line)
        if m:
            cur = m.group(1)
            for h, o in STATIC_OWNER.items():
                cur = re.sub(r"^" + h + r"\.", o + ".", cur)
            F[cur] = []
            continue
        x = re.sub(r"#.*", "", line).strip()
        if cur is None or not x or x.startswith("."):
            continue
        for h, o in STATIC_OWNER.items():
            x = re.sub(r"\b" + h + r"\.", o + ".", x)
        x = re.sub(r"\.(LBB|Ltmp|LJTI|LCPI)\d+(_\d+)?", ".L", x)
        x = re.sub(r"(\.L\.str|__unnamed_|\.Lswitch\.table\.)[\w.]*", "STR", x)
        F[cur].append(x)
    return F


def codegen(base, new):
    outs = []
    for tree, tag in ((base, "base"), (new, "new")):
        s = OUT / f"{tag}.s"
        r = zig_cc(TR_CFLAGS + ["-g0", "-S", "src/training.c", "-o", str(s)], tree)
        if r.returncode:
            sys.exit(f"asm compile failed ({tag})\n{(r.stdout + r.stderr)[-3000:]}")
        outs.append(s)
    fb, fn = asm_funcs(outs[0]), asm_funcs(outs[1])
    diff = sorted(k for k in fb if k in fn and fb[k] != fn[k])
    gone, new_ = sorted(set(fb) - set(fn)), sorted(set(fn) - set(fb))
    calls = re.findall(r"call\w*\s+\*?(?:" + "|".join(HELPERS) + r")\b", outs[1].read_text(errors="replace"))
    for k in ("FmThread", "ScwApplyYang", "AggroTick"):
        print(f"  asm {k}: base {len(fb.get(k, []))} split {len(fn.get(k, []))} instrs: {'IDENTICAL' if fb.get(k) == fn.get(k) else 'DIFFER'}")
    print(f"  asm training.c: {len(fb)} fns base, {len(fn)} split, differ {diff[:8]}, gone {gone[:8]}, new {new_[:8]}, helper calls {len(calls)}")
    ok = not diff and not gone and not new_ and not calls
    print("SAME CODE, NO HELPER CALLS" if ok else "CODEGEN DIFFERS")
    return 0 if ok else 1


def main():
    OUT.mkdir(parents=True, exist_ok=True)
    srcs = {f: (TRAINING / "src" / f).read_text(encoding="utf-8").replace("\r\n", "\n") for f in FILES}
    fails = check(srcs)
    for f, old, new in TAMPERS:
        assert srcs[f].count(old) == 1, old
        caught = check(dict(srcs, **{f: srcs[f].replace(old, new)}), quiet=True) > 0
        print(f"  tamper {f} {old[:50]!r}: {'CAUGHT' if caught else 'MISSED'}")
        fails += not caught
    bt = base_tree()
    wb, wn = warnings(bt, "base"), warnings(TRAINING, "new")
    same = wb == wn
    print(f"warnings training.c: base {len(wb)}, split {len(wn)}: {'EQUAL' if same else 'DIFFER'}")
    if not same:
        print("  base only :", sorted(set(wb) - set(wn)), "\n  split only:", sorted(set(wn) - set(wb)))
    fails += not same
    fails += codegen(bt, TRAINING)
    fails += binding_gate(REV)
    shutil.rmtree(OUT, ignore_errors=True)
    print("ALL SPLIT PROOFS OK" if not fails else f"FAILED ({fails})")
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
