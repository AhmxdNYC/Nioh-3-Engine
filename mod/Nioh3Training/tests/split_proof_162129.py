r"""split_proof_162129.py - offline proof for the performance-pc2 #162129 Training splits (41-60 tier c, no game):
  style_result_draw.h SrLogoLoad   53 -> 36  (SrLogoRelease: the 5 WIC Release lines; SrLogoKeyCrop: key/crop/publish tail, verbatim)
  training_commands.h ExecProbeCmd 48 -> 36  (ProbeRegDump: the 'reg' branch body, verbatim)
  training_commands.h ExecTrainCmd 52 -> 38  (TrainRepeat / TrainPercNear / TrainBpoke / TrainDumpImg: branch bodies; the
                                              helpers' `return;` = the original `return 1;`, which the if-chain reaches anyway)

    py -I tests/split_proof_162129.py [base-rev, default 060533c21 = rewrite/untangle before the split]

Each helper body is put back in place of its call statement (`return;` back to `return 1;`) and the C token stream
(comments/whitespace ignored) must be IDENTICAL to the base function; the rest of each file (minus the split functions
and their helpers) must be token-identical too; tampers in every helper must DIFFER; training.c compiled with
build.bat's zig cc flags must give equal warnings for base and split sources. Ends "ALL SPLIT PROOFS OK".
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

REV = sys.argv[1] if len(sys.argv) > 1 else "060533c21"
OUT = TRAINING / "build" / "split162129"
R = [(r"return;", "return 1;")]
SPLITS = [  # (file, function, [(call statement, helper, substitutions in the helper body, added final line)])
    ("style_result_draw.h", "SrLogoLoad", [
        ("SrLogoRelease(f, st, dec, fr, cv);", "SrLogoRelease", [], None),
        ("SrLogoKeyCrop(buf, w, h, path);", "SrLogoKeyCrop", [], None),
    ]),
    ("training_commands.h", "ExecProbeCmd", [
        ("ProbeRegDump();", "ProbeRegDump", [], None),
    ]),
    ("training_commands.h", "ExecTrainCmd", [
        ("TrainRepeat(line);", "TrainRepeat", [], None),
        ("TrainPercNear(a, n);", "TrainPercNear", [], None),
        ("TrainBpoke(a);", "TrainBpoke", R, None),
        ("TrainDumpImg(line);", "TrainDumpImg", R, None),
    ]),
]
TAMPERS = [  # (file, old, new): each must make a rebuilt function DIFFER
    ("style_result_draw.h", "    if (st) IWICStream_Release(st);\n", ""),
    ("style_result_draw.h", "SrLogoRelease(f, st, dec, fr, cv);", "SrLogoRelease(f, st, dec, cv, fr);"),
    ("style_result_draw.h", "m = m <= 12 ? 0 : (m - 12) * 255 / 243;", "m = m <= 12 ? 0 : (m - 12) * 255 / 244;"),
    ("style_result_draw.h", "if ((*q >> 24) > 24)", "if ((*q >> 24) >= 24)"),
    ("style_result_draw.h", "    if (x1 < x0) { free(buf); return; }", "    if (x1 < x0) { return; }"),
    ("training_commands.h", "i < cnt && i < 400", "i < cnt && i < 40"),
    ("training_commands.h", "(arr + i * 16 + 8)", "(arr + i * 16 + 4)"),
    ("training_commands.h", "%15s %15s %d\", w, x, &on", "%15s %15s %d\", x, w, &on"),
    ("training_commands.h", ": 3000.0f; PlayerPos(pp);", ": 300.0f; PlayerPos(pp);"),
    ("training_commands.h", "Log(\"CMD bpoke: no boss\"); return; }", "Log(\"CMD bpoke: no boss\"); }"),
    ("training_commands.h", "Log(\"CMD dumpimg: no file\"); return; }", "Log(\"CMD dumpimg: no file\"); }"),
    ("training_commands.h", "memset(buf, 0, c);", "memset(buf, 0xCC, c);"),
    ("training_commands.h", "TrainPercNear(a, n);", "TrainPercNear(a, n - 1);"),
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
