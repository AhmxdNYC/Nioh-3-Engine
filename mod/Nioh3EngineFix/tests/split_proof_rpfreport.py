r"""split_proof_rpfreport.py - offline proof for the performance-pc2 #161661 split of replayprof.cpp detail::Report
(143 lines) into RpfTokenRows, RpfGroupsRow, RpfPsoRow, RpfApiRows, RpfOtherThreadsRow (no game).

    py -I tests/split_proof_rpfreport.py [base-rev, default 853250feb = rewrite/untangle before the split]

The rebuild puts each helper body back in place of its call (minus the D / M / isWait lambda lines that repeat
Report's, each must be present once; the four former { } blocks get their braces back) and compares the C token
stream (comments and whitespace ignored) with the base revision's Report: IDENTICAL. Each helper then gets a tamper
that must DIFFER. Last, replayprof.cpp is compiled with build.bat's cl flags from base and split sources: warnings
must be equal (line numbers masked). Ends "ALL SPLIT PROOFS OK".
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
from split_proof_lib import base_text, tokens  # noqa: E402

EF = Path(__file__).resolve().parents[1]
REV = sys.argv[1] if len(sys.argv) > 1 else "853250feb"
REPO = EF.parents[1]
OUT = EF / "build" / "split161661"
FLAGS = "/nologo /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE"
TUS = ["replayprof.cpp"]
_setup = Path(os.environ.get("N3_MSVC_SETUP") or REPO / "tools" / "msvc" / "setup_x64.bat")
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
    """REV's mod/Nioh3EngineFix/src + mod/shared under build/split161661/base (headers resolve like the real build)"""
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


def rebuild(s, sig, calls):
    """the original function from the split source: each call -> its helper's body minus the prelude lines that repeat
    the caller's locals (each must be there exactly once), wrapped in { } where the original was a block"""
    f = fn(s, sig)
    for call, hsig, prelude, wrap in calls:
        b = body(s, hsig)
        for p in prelude:
            assert b.count(p) == 1, (hsig, p)
            b = b.replace(p, "", 1)
        f = f.replace(call, "{" + b + "}" if wrap else b)  # a changed call (tamper) is left in place and so DIFFERs
    return f


LD = "auto D = [](uint64_t x, uint64_t y) { return (double)(y - x); };"
LM = "auto M = [&](const Counters& c, int op, int g, int w) { return c.mat[((size_t)op * kGroups + g) * 2 + w]; };"
LW = "auto isWait = [](int g) { return g == kGWait || g == kGSleep; };"
CALLS = [  # (call statement in Report, helper signature start, prelude lines, was a { } block)
    ("RpfTokenRows(a, b, k, F, msPerTick, top, log, lines);", "static void RpfTokenRows(", [LD, LM, LW], False),
    ("RpfGroupsRow(gT, gN, k, F, log, lines);", "static void RpfGroupsRow(", [], True),
    ("RpfPsoRow(a, b, k, F, log, lines);", "static void RpfPsoRow(", [LD], True),
    ("RpfApiRows(a, b, k, F, msPerTick, topApi, log, lines);", "static void RpfApiRows(", [LD], True),
    ("RpfOtherThreadsRow(a, b, F, log, lines);", "static void RpfOtherThreadsRow(", [LD], True),
]
CASES = [  # (file, original signature, calls, tampers: (old, new) on the split source)
    ("replayprof.cpp", "int Report(const Counters& a, const Counters& b, double msPerTick, double sec, double pairTicks, int top, int topApi,",
     CALLS, [
        ("std::sort(ord, ord + kTokens, [&](int x, int y) { return self[x] > self[y]; });",
         "std::sort(ord, ord + kTokens, [&](int x, int y) { return self[x] < self[y]; });"),
        ("if (gN[g] <= 0) continue;", "if (gN[g] < 0) continue;"),
        ("if (rp_pk[s * kSlots + i] == 1) {", "if (rp_pk[s * kSlots + i] == 2) {"),
        ("for (int r = 0; r < topApi; ++r) {", "for (int r = 0; r <= topApi; ++r) {"),
        ("if (n > bn) bn = n, best = i;", "if (n >= bn) bn = n, best = i;"),
        ("RpfPsoRow(a, b, k, F, log, lines);", "RpfPsoRow(b, a, k, F, log, lines);"),
    ]),
]


def main():
    fails = 0
    for f, sig, calls, tampers in CASES:
        rel = "mod/Nioh3EngineFix/src/" + f
        base = tokens(fn(base_text(REV, rel).replace("\r\n", "\n"), sig))
        new_src = (EF / "src" / f).read_text(encoding="utf-8").replace("\r\n", "\n")
        got = tokens(rebuild(new_src, sig, calls))
        if got == base:
            print(f"{f} {sig.split('(')[0]}: IDENTICAL ({len(base)} tokens) vs {REV}")
        else:
            i = next((k for k, (x, y) in enumerate(zip(base, got)) if x != y), min(len(base), len(got)))
            print(f"{f} {sig.split('(')[0]}: DIFFER at token {i}\n  base: {' '.join(base[max(0, i - 8):i + 8])}\n  new : {' '.join(got[max(0, i - 8):i + 8])}")
            fails += 1
        for old, new in tampers:
            assert new_src.count(old) == 1, (f, old)
            caught = tokens(rebuild(new_src.replace(old, new), sig, calls)) != base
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
