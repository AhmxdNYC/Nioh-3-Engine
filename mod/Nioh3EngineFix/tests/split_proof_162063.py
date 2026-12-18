r"""split_proof_162063.py - offline proof for the cx-pc2 #162063 EF splits (41-60 tier, no game):
perfsnap.cpp RefreshMod (60) -> RmKeys, crashreport.cpp TrainingState (55) -> TsTraining/TsRematch,
extraperf_install.cpp QualitySites (56) -> QsGi/QsLod/QsFx/QsRes.

    py -I tests/split_proof_162063.py [base-rev, default fc637741f = rewrite/untangle before the splits]

Each helper body is put back in place of its call and the C token stream (comments/whitespace ignored) must be
IDENTICAL to the base function; each call's arguments must be the helper's parameter names in order (args bound);
every helper gets tampers that must DIFFER; the TUs compiled with build.bat's cl flags must give equal warnings for
base and split sources. Ends "ALL SPLIT PROOFS OK".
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
REV = sys.argv[1] if len(sys.argv) > 1 else "fc637741f"
REPO = EF.parents[1]
OUT = EF / "build" / "split162063"
FLAGS = "/nologo /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE"
TUS = ["perfsnap.cpp", "crashreport.cpp", "extraperf_install.cpp"]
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
    """REV's mod/Nioh3EngineFix/src + mod/shared under build/split162063/base (headers resolve like the real build)"""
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


def bound(s, calls):
    """each call's argument names == its helper's parameter names, in order"""
    bad = []
    for call, hsig, _p, _w in calls:
        args = [a.strip() for a in call[call.index("(") + 1:call.rindex(")")].split(",")]
        h = s[s.index(hsig):]
        params = [re.findall(r"\w+", p)[-1] for p in h[h.index("(") + 1:h.index(")")].split(",")]
        if args != params:
            bad.append((call, params))
    return bad


CASES = [  # (file, original signature, calls (call, helper sig, prelude, wrap), tampers (old, new) on the split source)
    ("perfsnap.cpp", "void RefreshMod() {", [
        ("RmKeys(bj, bt, patches, sec, wk);", "void RmKeys(", [], False),
    ], [
        ("if (wk >= 40) continue;", "if (wk >= 41) continue;"),
        ("if (!*k || *k == L';' || *k == L'#') continue;", "if (!*k || *k == L';') continue;"),
        ("bj.str(va, 90);", "bj.str(va, 91);"),
        ("bt.f(\" %s\", ka);", "bt.f(\"%s\", ka);"),
        ("RmKeys(bj, bt, patches, sec, wk);", "RmKeys(bt, bj, patches, sec, wk);"),
    ]),
    ("crashreport.cpp", "void TrainingState(char* out, size_t cap) {", [
        ("TsTraining(tr, add);", "void TsTraining(", [], False),
        ("TsRematch(br, add);", "void TsRematch(", [], False),
    ], [
        ("for (int s = 0; s < n && s < 8; ++s) {", "for (int s = 0; s < n && s < 9; ++s) {"),
        ("int cfg[4] = {0, 0, 100, 100};", "int cfg[4] = {0, 0, 100, 0};"),
        ("m == 1 ? \"Boss Match\" : m == 2 ? \"Practice\"", "m == 2 ? \"Boss Match\" : m == 1 ? \"Practice\""),
        ("const char* v = ver ? ver() : nullptr;", "const char* v = nullptr;"),
        ("TsRematch(br, add);", "TsRematch(tr, add);"),
    ]),
    ("extraperf_install.cpp", "void QualitySites(const InstallHost& h) {", [
        ("QsGi(h);", "void QsGi(", [], False),
        ("QsLod(h);", "void QsLod(", [], False),
        ("QsFx(h);", "void QsFx(", [], False),
        ("QsRes(h);", "void QsRes(", [], False),
    ], [
        ("const char* ids[4] = {\"GIS1\", \"GIS2\", \"GIS3\", \"GIS4\"};", "const char* ids[4] = {\"GIS1\", \"GIS2\", \"GIS3\", \"GIS3\"};"),
        ("extraperf::SetLodInstalled(t);", "extraperf::SetLodInstalled(0);"),
        ("void* draw = b + 8 + *(int32_t*)(b + 4);", "void* draw = b + 8 + *(int32_t*)(a + 4);"),
        ("extraperf::SetResInstalled(CalleeOf(h.item(\"XRS1\")->addr));", "extraperf::SetResInstalled(CalleeOf(h.item(\"XRS2\")->addr));"),
        ("QsFx(h);", "QsLod(h);"),
    ]),
]


def main():
    fails = 0
    for f, sig, calls, tampers in CASES:
        rel = "mod/Nioh3EngineFix/src/" + f
        if f == "extraperf_install.cpp" and "void QsGi(" not in (EF / "src" / f).read_text(encoding="utf-8"):
            print(f"{f} {sig.split('(')[0]}: split undone (recut #163114, proof: split_proof_installsites.py recut check)")
            continue
        base = tokens(fn(base_text(REV, rel).replace("\r\n", "\n"), sig))
        new_src = (EF / "src" / f).read_text(encoding="utf-8").replace("\r\n", "\n")
        got = tokens(rebuild(new_src, sig, calls))
        for call, params in bound(new_src, calls):
            print(f"  args NOT bound: {call} vs params {params}")
            fails += 1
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
    sys.exit(main())
