r"""split_proof_161909.py - offline proof for the reports-pc/1 #161909 gpuprof splits (no game):
OnListCallImpl (109) -> OlcInit/OlcRecord/OlcClose/OlcReset/OlcBind, GqProcess (108) -> GqListCov/GqGapAt/GqSubList/
GqSubVram, MlpProcess (106) -> MlpStatsRegion/MlpTimeOps/MlpDumpWrite.

    py -I tests/split_proof_161909.py [base-rev, default ac8f66de = rewrite/untangle before the splits]

Each helper body is put back in place of its call and the C token stream (comments/whitespace ignored) must be
IDENTICAL to the base function; every helper gets tampers that must DIFFER; gpuprof.cpp compiled with build.bat's
cl flags must give equal warnings for base and split sources. Ends "ALL SPLIT PROOFS OK".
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
REV = sys.argv[1] if len(sys.argv) > 1 else "ac8f66de"
REPO = EF.parents[1]
OUT = EF / "build" / "split161909"
FLAGS = "/nologo /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE"
TUS = ["gpuprof.cpp"]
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
    """REV's mod/Nioh3EngineFix/src + mod/shared under build/split161909/base (headers resolve like the real build)"""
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


CASES = [  # (file, original signature, calls (call, helper sig, prelude, wrap), tampers (old, new) on the split source)
    ("gpuprof.cpp", "void OnListCallImpl(void* list, int set, int slot, uintptr_t a1, uintptr_t a2, uintptr_t a3) {", [
        ("OlcInit(list, set);", "void OlcInit(", [], False),
        ("OlcRecord(o, e);", "void OlcRecord(", [], False),
        ("OlcClose(list, set);", "void OlcClose(", [], False),
        ("OlcReset(list, set);", "void OlcReset(", [], False),
        ("OlcBind(list, set, slot, a1, a2, a3);", "void OlcBind(", [], False),
    ], [
        ("InterlockedExchange(&g_inited, ok ? 1 : -1);", "InterlockedExchange(&g_inited, ok ? 1 : 0);"),
        ("t_tid = id < kMaxTid ? (int)id : kMaxTid - 1;", "t_tid = id <= kMaxTid ? (int)id : kMaxTid - 1;"),
        ("if (qe >= 0) GqFileLocked(*s, qe);", "if (qe > 0) GqFileLocked(*s, qe);"),
        ("if (s && s->ok && s->ctype == 0) {", "if (s && s->ok && s->ctype == 1) {"),
        ("if (ListState* ls = FindList(list, set, false)) pso = ls->ok ? ls->bound : 0;", "if (ListState* ls = FindList(list, set, true)) pso = ls->ok ? ls->bound : 0;"),
        ("OlcRecord(o, e);", "OlcRecord(o, e - 1);"),
    ]),
    ("gpuprof.cpp", "void GqProcess(Slot& S, double maxTicks) {", [
        ("GqListCov(W, x);", "void GqListCov(", [], False),
        ("GqGapAt(W, p, q, gt, owner, i, n, frameGap, frameUnk);", "void GqGapAt(", [], False),
        ("GqSubList(U, x, i, end);", "void GqSubList(", [], False),
        ("GqSubVram(U, r);", "void GqSubVram(", [], False),
    ], [
        ("if (x.c) W.tails += (double)(x.e - x.c);", "if (x.c) W.tails += (double)(x.c - x.h);"),
        ("const bool unk = p.sub && q.sub && q.sub != p.sub + 1;", "const bool unk = p.sub && q.sub && q.sub != p.sub;"),
        ("if (gt > ed.maxT) { ed.maxT = gt; ed.ra0 = q.eclRa0; ed.ra1 = q.eclRa1; }", "if (gt > ed.maxT) { ed.maxT = gt; ed.ra0 = p.eclRa0; ed.ra1 = q.eclRa1; }"),
        ("if (st > gt) st = gt;", "if (st >= gt) st = gt;"),
        ("if (vm.lu > vm.lb) U.overBudget++;", "if (vm.lu >= vm.lb) U.overBudget++;"),
        ("GqSubList(U, x, i, end);", "GqSubList(U, x, i + 1, end);"),
    ]),
    ("gpuprof.cpp", "void MlpProcess(Slot& S, int r, double maxTicks) {", [
        ("MlpStatsRegion(W, R, lo, hi, rk, r, doDump, dump);", "void MlpStatsRegion(", [], False),
        ("MlpTimeOps(W, A, R, lo, hi, rk, t0, doDump, dump);", "void MlpTimeOps(", [], False),
        ("MlpDumpWrite(dump);", "void MlpDumpWrite(", [], False),
    ], [
        ("if (inv <= 64) a.tiny++;", "if (inv < 64) a.tiny++;"),
        ("A.nbu += e->uav;", "A.nbs += e->uav;"),
        ("(double)(g_rbMap[e->q] - t0) / g_ticksPerMs * 1000.0", "(double)(g_rbMap[e->q] - t0) / g_ticksPerMs * 100.0"),
        ("if (g_mlpDumped == 0 && GetFileSize(f, nullptr) == 0) {", "if (g_mlpDumped == 1 && GetFileSize(f, nullptr) == 0) {"),
        ("MlpTimeOps(W, A, R, lo, hi, rk, t0, doDump, dump);", "MlpTimeOps(W, A, R, lo, hi, rk, prev, doDump, dump);"),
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


# #163151 recut: split efb8b4714 changed /O2 code; once recut this proof is the recut check.
RECUT_SPLITS = ["efb8b4714"]
RECUT_PATHS = ['mod/Nioh3EngineFix/src/gpuprof.cpp']


if __name__ == "__main__":
    _osr = __import__("os").path  # (#163151 recut)
    sys.path.insert(0, _osr.join(_osr.dirname(_osr.abspath(__file__)), "..", "..", "shared"))
    from split_recut import proof_recut  # noqa: E402
    _rc = proof_recut(__file__, "Nioh3EngineFix", RECUT_SPLITS, RECUT_PATHS)
    if _rc is not None:
        sys.exit(_rc)
    _os = __import__("os"); _t = _os.path.dirname(_os.path.abspath(__file__))  # binding gate (#162364)
    sys.path.insert(0, _os.path.join(_t, "..", "..", "shared"))
    from split_bind import gated_exit  # noqa: E402
    gated_exit(main(), REV, ".", ["mod/Nioh3EngineFix/src"], cwd=_os.path.join(_t, "..", "..", ".."))
