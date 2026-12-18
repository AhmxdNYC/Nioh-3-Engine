r"""split_proof_162403.py - offline proof for the performance-pc2 #162403 Training splits (41-60 tier f, no game):
  auto_moves_cmp.h   AmCompare   45 -> 8   (AmCmpMoves: hand-move id/kind loop; AmCmpFacts: fact loop + runtime-only facts;
                                            AmCmpNext: hand next-link loop + runtime-only links, verbatim)
  frame_meter_ring.h FmRingBuild 48 -> 14  (FmRingMeshCells: the GDI cell/edge/stripe mesh loop; FmRingCoverage: the
                                            per-pixel coverage loop, verbatim)
  style_meter.h      SmCfgClamp  45 -> 4   (SmCfgClampScore: score/penalty clamps; SmCfgClampTail: loop/slow/var/decay clamps,
                                            straight-line statements, verbatim)

    py -I tests/split_proof_162403.py [base-rev, default 978d0deb1 = rewrite/untangle tip under the split]

Each helper body is put back in place of its call statement and the C token stream (comments/whitespace ignored) must
be IDENTICAL to the base function; the rest of each file (minus the split functions and their helpers) must be
token-identical too; tampers in every helper must DIFFER; training.c compiled with build.bat's zig cc flags must give
equal warnings for base and split sources; binding_gate aligns every call's arguments. Ends "ALL SPLIT PROOFS OK".
"""
import io
import re
import shutil
import subprocess
import sys
import tarfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from split_proof_lib import TRAINING, REPO, base_text, compare, func_text, tokens, tr_warnings, binding_gate  # noqa: E402

REV = sys.argv[1] if len(sys.argv) > 1 else "978d0deb1"
OUT = TRAINING / "build" / "split162403"
SPLITS = [  # (file, function, [(call statement, helper, substitutions in the helper body, added final line)])
    ("auto_moves_cmp.h", "AmCompare", [
        ("AmCmpMoves(t, chr, c);", "AmCmpMoves", [], None),
        ("AmCmpFacts(t, chr, c);", "AmCmpFacts", [], None),
        ("AmCmpNext(t, chr, c);", "AmCmpNext", [], None),
    ]),
    ("frame_meter_ring.h", "FmRingBuild", [
        ("FmRingMeshCells(m,g,step);", "FmRingMeshCells", [], None),
        ("FmRingCoverage(m,g,step,half);", "FmRingCoverage", [], None),
    ]),
    ("style_meter.h", "SmCfgClamp", [
        ("SmCfgClampScore(c);", "SmCfgClampScore", [], None),
        ("SmCfgClampTail(c);", "SmCfgClampTail", [], None),
    ]),
]
TAMPERS = [  # (file, old, new): each must make a rebuilt function DIFFER
    ("auto_moves_cmp.h", "if (!hAtk && !hNon) ++c->kind_skip;", "if (!hAtk) ++c->kind_skip;"),
    ("auto_moves_cmp.h", "++c->ids_hand_only; AmCmpBad(c, \"id\", AMC_MOVES[i].id, 1, 0);", "++c->ids_hand_only; AmCmpBad(c, \"id\", AMC_MOVES[i].id, 0, 1);"),
    ("auto_moves_cmp.h", "if (m->hits == f->hits) ++c->hits_ok;", "if (m->hits >= f->hits) ++c->hits_ok;"),
    ("auto_moves_cmp.h", "++c->fact_rt_only;", "++c->fact_both;"),
    ("auto_moves_cmp.h", "    ++handNext;", "    handNext = 1;"),
    ("auto_moves_cmp.h", "if (!t->m[k].link) continue;", "if (!t->m[k].fact) continue;"),
    ("auto_moves_cmp.h", "AmCmpFacts(t, chr, c);\n    AmCmpNext(t, chr, c);", "AmCmpNext(t, chr, c);\n    AmCmpFacts(t, chr, c);"),
    ("frame_meter_ring.h", "const float inset=.45f/ri;", "const float inset=.46f/ri;"),
    ("frame_meter_ring.h", "m->mid[i]=FmPolar((ro+ri)/2,(a+b)/2);", "m->mid[i]=FmPolar((ro+ri)/2,(a+b)/3);"),
    ("frame_meter_ring.h", "if(r>=ri-1.5f && r<=ro+1.5f){lane=k;break;}", "if(r>=ri-1.5f && r<=ro+1.5f){lane=k;}"),
    ("frame_meter_ring.h", "p.edgeCell=(unsigned char)(phase<.5f?cell:(cell+1)%FM_DISPLAY_CELLS);", "p.edgeCell=(unsigned char)(phase<.5f?cell:cell%FM_DISPLAY_CELLS);"),
    ("frame_meter_ring.h", "FmRingCoverage(m,g,step,half);", "FmRingCoverage(m,g,step,half+1);"),
    ("style_meter.h", "if (c->defMs > 600000) c->defMs = 600000;", "if (c->defMs > 60000) c->defMs = 60000;"),
    ("style_meter.h", "    if (c->ma < 0) c->ma = 0;\n", ""),
    ("style_meter.h", "if (c->loopReps == 1) c->loopReps = 2;", "if (c->loopReps == 1) c->loopReps = 1;"),
    ("style_meter.h", "if (!(c->rankPts[i] >= 1.f)) c->rankPts[i] = 1.f;", "if (c->rankPts[i] < 1.f) c->rankPts[i] = 1.f;"),
    ("style_meter.h", "    SmCfgClampScore(c);\n    SmCfgClampTail(c);", "    SmCfgClampTail(c);\n    SmCfgClampScore(c);"),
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
