r"""split_proof_loggp2.py - offline proof for the performance-pc2 #161619 split of gpuprof.cpp LogGp2 (129 lines) into
Gp2TopBuckets, Gp2SampledOverhead and Gp2HitchBuckets (bodies moved verbatim; no game).

    py -I tests/split_proof_loggp2.py [base-rev, default 3a261cd71 = rewrite/untangle before the split]

The rebuild puts each helper body back in place of its call and compares the C token stream (comments and whitespace
ignored) with the base revision's LogGp2: IDENTICAL. Each helper then gets a tamper that must DIFFER. Last, gpuprof.cpp is
compiled with build.bat's cl flags from base and split sources: warnings must be equal (line numbers masked).
Ends "ALL SPLIT PROOFS OK".
"""
import io
import os
import re
import shutil
import subprocess
import sys
import tarfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "Nioh3Training" / "tests"))
from split_proof_lib import base_text, tokens, run_dir  # noqa: E402

EF = Path(__file__).resolve().parents[1]
REV = sys.argv[1] if len(sys.argv) > 1 else "3a261cd71"
REPO = EF.parents[1]
OUT = run_dir(EF / "build", "split161619")  # own dir per run: parallel runs never share base/obj
FLAGS = "/nologo /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE"
TUS = ["gpuprof.cpp"]
_setup = Path(os.environ.get("N3_MSVC_SETUP") or REPO / "tools" / "msvc" / "setup_x64.bat")
if not _setup.exists():
    _setup = Path(r"tools\msvc\setup_x64.bat")
PRE = ('call "%s" >nul && ' % _setup) if _setup.exists() else ""


def warnings(src, tag):
    """warning lines of the TUs compiled from src (a mod/Nioh3EngineFix/src dir); line numbers masked"""
    o = OUT / ("obj_" + tag)
    o.mkdir(parents=True, exist_ok=True)
    res = {}
    for tu in TUS:
        r = subprocess.run('cmd /s /c "' + PRE + f'cl {FLAGS} /c /Fo"{o}\\\\" "{src / tu}""', cwd=src, capture_output=True,
                           text=True, errors="replace")
        out = r.stdout + r.stderr
        if r.returncode:
            sys.exit(f"compile failed ({tag}): {tu}\n{out[-3000:]}")
        res[tu] = sorted(re.sub(r"\(\d+\)", "(L)", re.sub(r"^.*?\\src\\", "", l)).strip() for l in out.splitlines() if "warning" in l)
    return res


def base_tree():
    """REV's mod/Nioh3EngineFix/src + mod/shared under this run's build/split161619-* dir (headers resolve like the real build)"""
    d = OUT / "base"
    if d.exists():
        shutil.rmtree(d)
    tar = subprocess.run(["git", "archive", REV, "mod/Nioh3EngineFix/src", "mod/shared"], cwd=REPO, check=True,
                         capture_output=True).stdout
    tarfile.open(fileobj=io.BytesIO(tar)).extractall(d)
    return d / "mod" / "Nioh3EngineFix" / "src"


def fn(text, sig):
    """Text of the function whose definition starts with sig (signature through matching closing brace)."""
    a = text.index(sig)
    i, depth = text.index("{", a), 0
    for j in range(i, len(text)):
        depth += {"{": 1, "}": -1}.get(text[j], 0)
        if depth == 0:
            return text[a:j + 1]
    raise ValueError(sig)


def body(text, sig):
    """Statements of a function (between its outer braces)."""
    f = fn(text, sig)
    return f[f.index("{") + 1:f.rindex("}")]


CALLS = [  # (call statement in LogGp2, helper signature start)
    ("Gp2TopBuckets(w, fr, ms);", "void Gp2TopBuckets("),
    ("Gp2SampledOverhead(qf, wtS, wfS, wtU, wfU, sf, stampsNow, calls, ticks, nsCall, hookMsFrame, w, fr);",
     "void Gp2SampledOverhead("),
    ("Gp2HitchBuckets(w, wh, fr, ms, maxSpan);", "void Gp2HitchBuckets("),
]


def rb_loggp2(s):
    """original LogGp2 from the split source"""
    f = fn(s, "void LogGp2() {")
    for call, sig in CALLS:
        f = f.replace(call, body(s, sig))  # a changed call (tamper) is left in place and so DIFFERs
    return f


CASES = [  # (file, original signature, rebuild, tampers: (old, new) on the split source)
    ("gpuprof.cpp", "void LogGp2() {", rb_loggp2, [
        ("return x.a.ticks > y.a.ticks;", "return x.a.ticks < y.a.ticks;"),
        ("const double d = (wfS && wfU) ? mS - mU : 0.0", "const double d = (wfS || wfU) ? mS - mU : 0.0"),
        ("return x.h - x.a > y.h - y.a;", "return x.h - x.a < y.h - y.a;"),
        ("Gp2HitchBuckets(w, wh, fr, ms, maxSpan);", "Gp2HitchBuckets(wh, w, fr, ms, maxSpan);"),
    ]),
]


def main():
    fails = 0
    for f, sig, rb, tampers in CASES:
        rel = "mod/Nioh3EngineFix/src/" + f
        base = tokens(fn(base_text(REV, rel).replace("\r\n", "\n"), sig))
        new_src = (EF / "src" / f).read_text(encoding="utf-8").replace("\r\n", "\n")
        got = tokens(rb(new_src))
        if got == base:
            print(f"{f} {sig[:-2]}: IDENTICAL ({len(base)} tokens) vs {REV}")
        else:
            i = next((k for k, (x, y) in enumerate(zip(base, got)) if x != y), min(len(base), len(got)))
            print(f"{f} {sig[:-2]}: DIFFER at token {i}\n  base: {' '.join(base[max(0, i - 8):i + 8])}\n  new : {' '.join(got[max(0, i - 8):i + 8])}")
            fails += 1
        for old, new in tampers:
            assert new_src.count(old) == 1, (f, old)
            caught = tokens(rb(new_src.replace(old, new))) != base
            print(f"  tamper {old[:50]!r}: {'CAUGHT' if caught else 'MISSED'}")
            fails += not caught
    wb, wn = warnings(base_tree(), "base"), warnings(EF / "src", "new")
    for tu in TUS:
        same = wb[tu] == wn[tu]
        print(f"warnings {tu}: base {len(wb[tu])}, split {len(wn[tu])}: {'EQUAL' if same else 'DIFFER'}")
        if not same:
            print("  base :", wb[tu], "\n  split:", wn[tu])
        fails += not same
    print("ALL SPLIT PROOFS OK" if not fails else f"FAILED ({fails})")
    return 1 if fails else 0


if __name__ == "__main__":
    _os = __import__("os"); _t = _os.path.dirname(_os.path.abspath(__file__))  # binding gate (#162364)
    sys.path.insert(0, _os.path.join(_t, "..", "..", "shared"))
    from split_bind import gated_exit  # noqa: E402
    gated_exit(main(), REV, ".", ["mod/Nioh3EngineFix/src"], cwd=_os.path.join(_t, "..", "..", ".."))
