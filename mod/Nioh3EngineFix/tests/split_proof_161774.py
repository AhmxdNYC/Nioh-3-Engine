r"""split_proof_161774.py - offline proof for the performance-pc2 #161774 splits (no game):
frameoverlap ReplayFault (70) -> FoUnwindToDispatcher/FoLogToken/FoLogStreams, loadstats SamplerTick (72) ->
LsOutTick/LsWindowTick, psojournal_prewarm RunPrewarm (68) -> PwRunAll.

    py -I tests/split_proof_161774.py [base-rev, default 4f386ced0 = rewrite/untangle before the splits]

Each helper body is put back in place of its call and the C token stream (comments/whitespace ignored) must be
IDENTICAL to the base function; each helper gets a tamper that must DIFFER; the three TUs compiled with build.bat's cl
flags must give equal warnings for base and split sources. Ends "ALL SPLIT PROOFS OK".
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
REV = sys.argv[1] if len(sys.argv) > 1 else "4f386ced0"
REPO = EF.parents[1]
OUT = EF / "build" / "split161774"
FLAGS = "/nologo /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE"
TUS = ["frameoverlap.cpp", "loadstats.cpp", "psojournal_prewarm.cpp"]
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
    """REV's mod/Nioh3EngineFix/src + mod/shared under build/split161774/base (headers resolve like the real build)"""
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
    ("frameoverlap.cpp", "LONG CALLBACK ReplayFault(PEXCEPTION_POINTERS ep) {", [
        ("FoUnwindToDispatcher(c, dispRbp, atCall);", "static void FoUnwindToDispatcher(", [], False),
        ("FoLogToken(dispRbp);", "static void FoLogToken(", [], False),
        ("FoLogStreams();", "static void FoLogStreams(", [], False),
    ], [
        ("if (u.Rip == g_base + Grva(0x1A7C467)) {", "if (u.Rip == g_base + Grva(0x1A7C463)) {"),
        ("pair == rbp - 0x18 ?", "pair == rbp - 0x10 ?"),
        ('k == 0 ? " >" : " "', 'k == 4 ? " >" : " "'),
        ("for (LONG i = n - 7; i <= n; ++i) {", "for (LONG i = n - 7; i < n; ++i) {"),
        ("F<void*>(g_subH[k].rec + 0x38)", "F<void*>(g_subH[k].rec + 0x30)"),
    ]),
    ("loadstats.cpp", "void SamplerTick(const loadwin::Sample& smp) {", [
        ("LsOutTick(gm, nowQ);", "static void LsOutTick(", [], False),
        ("LsWindowTick(gm, t, ss, acc);", "static void LsWindowTick(", [], False),
    ], [
        ("g_outFrames = fr;", "g_outFrames = fr + 1;"),
        ("secs > 0 ?", "secs >= 0 ?"),
        ("fr - g_outFrames", "g_outFrames - fr"),
        ("(double)acc);", "(double)ss);"),
        ("g_w.sLastTick = s;", "g_w.sLastTick = a;"),
    ]),
    ("psojournal_prewarm.cpp", "void RunPrewarm() {", [
        ("PwRunAll(pw);", "static void PwRunAll(", [], False),
    ], [
        ("while (!TitleIdle()) Sleep(100);", "while (!TitleIdle()) Sleep(10);"),
        ("++g_pwAlready;", "++g_pwMissing;"),
        ("if (ms > g_pwMaxMs) g_pwMaxMs = ms;", "if (ms >= g_pwMaxMs) g_pwMaxMs = ms;"),
        ("if (g_pwFailed++ < 8)", "if (g_pwFailed++ < 9)"),
        ('kind == 1 ? "graphics"', 'kind == 2 ? "graphics"'),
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


# #163151 recut: split b55fe5a55 changed /O2 code; once recut this proof is the recut check.
RECUT_SPLITS = ["b55fe5a55"]
RECUT_PATHS = ['mod/Nioh3EngineFix/src/frameoverlap.cpp', 'mod/Nioh3EngineFix/src/loadstats.cpp', 'mod/Nioh3EngineFix/src/psojournal_prewarm.cpp']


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
