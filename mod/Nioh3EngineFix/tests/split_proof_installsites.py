r"""split_proof_installsites.py - offline proof for the performance-pc2 #161619 split of extraperf_install.cpp
InstallSites (146 lines) into QualitySites, PrefixOk, SharedCallee, RdCharGroup, RdPropGroup (no game).

    py -I tests/split_proof_installsites.py [base-rev, default 3a261cd71 = rewrite/untangle before the split]

The rebuild puts every helper body back in place of its call and turns PrefixOk / SharedCallee back into the original
[&] lambdas, then compares the C token stream (comments and whitespace ignored) with the base revision's InstallSites:
IDENTICAL. Each helper then gets a tamper that must DIFFER. Last, extraperf_install.cpp is compiled with build.bat's cl
flags from base and split sources: warnings must be equal (line numbers masked). Ends "ALL SPLIT PROOFS OK".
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
TUS = ["extraperf_install.cpp"]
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


def rb_installsites(s):
    """original InstallSites from the split source"""
    f = fn(s, "void InstallSites(const InstallHost& h) {")
    f = f.replace("QualitySites(h);", body(s, "void QualitySites(const InstallHost& h) {"), 1)
    for part in ("QsGi", "QsLod", "QsFx", "QsRes"):  # cx-pc2 #162063 split QualitySites into these (split_proof_162063)
        f = f.replace(part + "(h);", body(s, "void %s(const InstallHost& h) {" % part), 1)
    for var, sig in (("rdChar", "bool RdCharGroup(const InstallHost& h) {"), ("rdProp", "bool RdPropGroup(const InstallHost& h) {")):
        b = body(s, sig).strip()
        assert b.startswith("return h.group("), sig
        call = "const bool %s = %s(h);" % (var, sig.split()[1].split("(")[0])
        f = f.replace(  # a swapped call (tamper) is left in place and so DIFFERs
call, "const bool %s = %s" % (var, b[len("return "):]))
    lam = ("auto prefixOk = [&](uintptr_t a, const uint8_t* sig, size_t n) -> bool {" +
           body(s, "bool PrefixOk(const InstallHost& h, uintptr_t a, const uint8_t* sig, size_t n) {") + "};\n" +
           "auto sharedCallee = [&](const char* tag, const char* const* ids, int n, uintptr_t& out) -> bool {" +
           body(s, "bool SharedCallee(const InstallHost& h, const char* tag, const char* const* ids, int n, uintptr_t& out) {") + "};\n")
    anchor = "static const char* kDrawIds[]"
    assert f.count(anchor) == 1
    f = f.replace(anchor, lam + anchor)
    return f.replace("SharedCallee(h, ", "sharedCallee(").replace("PrefixOk(h, ", "prefixOk(")


CASES = [  # (file, original signature, rebuild, tampers: (old, new) on the split source)
    ("extraperf_install.cpp", "void InstallSites(const InstallHost& h) {", rb_installsites, [
        ('h.log("XLOD: meshlet LOD scale NOT installed");', 'h.log("XLOD: meshlet LOD scale not installed");'),
        ("if (!h.inModule(a) || !sig || !n) return false;", "if (!h.inModule(a) || !sig) return false;"),
        ("if (!out) out = c;", "if (out) out = c;"),
        ("s[3] != 0xF0", "s[3] != 0xF1"),
        ("s[-18] != 0x06", "s[-18] != 0x07"),
        ("const bool rdChar = RdCharGroup(h);", "const bool rdChar = RdPropGroup(h);"),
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


# #163114 recut: both InstallSites splits (331814a9a, and cx-pc2 abb45c4aa's QualitySites -> QsGi/QsLod/QsFx/QsRes) changed
# /O2 code (lambdas moved out of InstallSites get new COMDATs; QualitySites called out of line), so the split is undone on
# the tip. With no QualitySites in the source this proof is the recut check: the tip == the tip with both splits undone.
RECUT_SPLITS = ["abb45c4aa", "331814a9a"]
RECUT_PATHS = ["mod/Nioh3EngineFix/src/extraperf_install.cpp"]


def recut():
    if "void QualitySites(" in (EF / "src" / "extraperf_install.cpp").read_text(encoding="utf-8"):
        return None
    from split_recut import recut_gate, recut_rev  # noqa: E402
    rev = recut_rev(Path(__file__).name, RECUT_PATHS, REPO)
    print(f"InstallSites split undone (recut #163114): recut check {rev[:9] if rev != '.' else 'working tree'}")
    return recut_gate("Nioh3EngineFix", RECUT_SPLITS, RECUT_PATHS, rev, REPO)


if __name__ == "__main__":
    _os = __import__("os"); _t = _os.path.dirname(_os.path.abspath(__file__))  # binding gate (#162364)
    sys.path.insert(0, _os.path.join(_t, "..", "..", "shared"))
    _rc = recut()
    if _rc is not None:
        sys.exit(_rc)
    from split_bind import gated_exit  # noqa: E402
    gated_exit(main(), REV, ".", ["mod/Nioh3EngineFix/src"], cwd=_os.path.join(_t, "..", "..", ".."))
