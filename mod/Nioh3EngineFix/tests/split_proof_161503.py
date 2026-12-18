r"""split_proof_161503.py - offline proof for the cx-pc #161503 EngineFix splits (no game):
gpuprof.cpp OnFrame, memstats.cpp EnsureAdapter, mpccheck.cpp NewJob.

    py -I tests/split_proof_161503.py [base-rev, default 64965921 = rewrite/untangle before the splits]

Each check puts the helper bodies back in place of their calls (undoing only the call / parameter / return glue) and
compares the C token stream (comments and whitespace ignored) with the base revision's original function: IDENTICAL.
Then every helper gets one tamper (a changed constant or branch) and the same rebuild must DIFFER, so the check is real.
Last, the three real TUs are compiled with build.bat's cl flags from base and split sources: warnings must be equal
(line numbers masked). Ends "ALL SPLIT PROOFS OK". MSVC: cl on PATH or the main checkout's tools\msvc\setup_x64.bat.
"""
import io
import re
import shutil
import subprocess
import sys
import tarfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "Nioh3Training" / "tests"))
from split_proof_lib import base_text, tokens, run_dir  # noqa: E402

EF = Path(__file__).resolve().parents[1]
REV = sys.argv[1] if len(sys.argv) > 1 else "64965921"
REPO = EF.parents[1]
OUT = run_dir(EF / "build", "split161503")  # own dir per run: parallel runs never share base/obj
FLAGS = "/nologo /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE"
TUS = ["gpuprof.cpp", "memstats.cpp", "mpccheck.cpp"]
_setup = REPO / "tools" / "msvc" / "setup_x64.bat"
if not _setup.exists():
    _setup = Path(r"tools\msvc\setup_x64.bat")
PRE = ('call "%s" >nul && ' % _setup) if _setup.exists() else ""


def warnings(src, tag):
    """warning lines of the 3 TUs compiled from src (a mod/Nioh3EngineFix/src dir); line numbers masked"""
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
    """REV's mod/Nioh3EngineFix/src + mod/shared under this run's build/split161503-* dir (headers resolve like the real build)"""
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


def rb_gpuprof(s):
    on = fn(s, "void OnFrame() {")
    on = re.sub(r"if \(g_cfg\.prof >= 2\) ProfWallTick\(f\);", "if (g_cfg.prof >= 2) {" + body(s, "static void ProfWallTick(LONG64 f) {") + "}", on)
    on = on.replace("if (g_cfg.gqSub) GqVramSample(f);", "if (g_cfg.gqSub) {" + body(s, "static void GqVramSample(LONG64 f) {") + "}")
    return on


def rb_memstats(s):
    pick = body(s, "static IDXGIAdapter1* PickHwAdapter(").rsplit("return pick;", 1)[0]
    fb = body(s, "static void AdapterFallback(").replace("IDXGIAdapter1* pick = PickHwAdapter(f1, haveLuid, luid);", pick)
    en = fn(s, "void EnsureAdapter() {")
    en = en.replace("if (haveLuid) AdapterByLuid(create, luid);", "if (haveLuid) {" + body(s, "static void AdapterByLuid(") + "}")
    return en.replace("if (!g_adapter) AdapterFallback(create, haveLuid, luid);", "if (!g_adapter) {" + fb + "}")


def rb_mpccheck(s):
    take = body(s, "static Job* TakeFreeJob(size_t need) {").rsplit("return j;", 1)[0]
    cr = body(s, "static Job* CreateJob(void* list, int set, size_t need) {").rsplit("return j;", 1)[0]
    cr = cr.replace("Job* j = new Job();", "j = new Job();")
    nj = fn(s, "Job* NewJob(void* list, int set) {")
    glue = "Job* j = TakeFreeJob(need);\n    if (!j) j = CreateJob(list, set, need);\n    if (!j) return nullptr;"
    assert nj.count(glue) == 1
    return nj.replace(glue, take + "if (!j) {" + cr + "}")


CASES = [  # (file, original signature, rebuild, tampers: (old, new) on the split source)
    ("gpuprof.cpp", "void OnFrame() {", rb_gpuprof, [
        ("InterlockedIncrement64(g_stampOn ? &g_wallFramesS : &g_wallFramesU);", "InterlockedIncrement64(g_stampOn ? &g_wallFramesU : &g_wallFramesS);"),
        ("(float)(nl.Budget / 1048576.0)", "(float)(nl.Budget / 1048575.0)"),
    ]),
    ("memstats.cpp", "void EnsureAdapter() {", rb_memstats, [
        ("if (ok && (match || !haveLuid)) pick = a1;", "if (ok && (match || haveLuid)) pick = a1;"),
        ("g_adapterByLuid = true;\n", "g_adapterByLuid = false;\n"),
        ("if (SUCCEEDED(pick->QueryInterface(", "if (FAILED(pick->QueryInterface("),
    ]),
    ("mpccheck.cpp", "Job* NewJob(void* list, int set) {", rb_mpccheck, [
        ("if (g_free[i]->cap >= need) {", "if (g_free[i]->cap > need) {"),
        ("rd.MipLevels = 1;", "rd.MipLevels = 2;"),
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


# #163151 recut: split c16ceb8df changed /O2 code; once recut this proof is the recut check.
RECUT_SPLITS = ["c16ceb8df"]
RECUT_PATHS = ['mod/Nioh3EngineFix/src/gpuprof.cpp', 'mod/Nioh3EngineFix/src/memstats.cpp', 'mod/Nioh3EngineFix/src/mpccheck.cpp']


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
