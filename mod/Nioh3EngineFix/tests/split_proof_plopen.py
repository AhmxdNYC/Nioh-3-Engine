r"""split_proof_plopen.py - offline proof for the performance-pc2 #161661 split of psojournal_pl.cpp PlOpen (132 lines)
into PlCacheLine, PlIdentity, PlPromoteFresh, PlLoadFile, PlPublish, PlLogOpened (no game).

    py -I tests/split_proof_plopen.py [base-rev, default 853250feb = rewrite/untangle before the split]

The rebuild puts each helper body back in place of its call and compares the C token stream (comments and whitespace
ignored) with the base revision's PlOpen: IDENTICAL. Each helper then gets a tamper that must DIFFER. Last,
psojournal_pl.cpp is compiled with build.bat's cl flags from base and split sources: warnings must be equal (line
numbers masked). Ends "ALL SPLIT PROOFS OK".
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
TUS = ["psojournal_pl.cpp"]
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
    for call, hsig in BOOL_CALLS:  # cx-pc2/0 #162634 'false = stop' helpers first: 'if (!H(..)) return;' -> the inline code
        b = body(s, hsig).rstrip()
        assert b.endswith("return true;") and b.count("return true;") == 1, hsig
        f = f.replace(call, b[:-len("return true;")].replace("return false;", "return;"))
    for call, hsig, prelude, wrap in calls:
        b = body(s, hsig)
        for p in prelude:
            assert b.count(p) == 1, (hsig, p)
            b = b.replace(p, "", 1)
        f = f.replace(call, "{" + b + "}" if wrap else b)  # a changed call (tamper) is left in place and so DIFFERs
    return f


BOOL_CALLS = [  # #162634 PlOpen splits (tests/split_proof_162634.py): expanded before CALLS
    ("if (!PlOpenGate(f)) return;", "static __forceinline bool PlOpenGate("),
    ("if (!PlOpenCreate(d1, lib)) return;", "static __forceinline bool PlOpenCreate("),
    ("if (!PlOpenClaim(lib, lib1)) return;", "static __forceinline bool PlOpenClaim("),
]
CALLS = [  # (call statement in PlOpen, helper signature start, prelude lines, was a { } block)
    ("PlCacheLine(f, w);", "static void PlCacheLine(", [], False),
    ("PlIdentity(dev, w);", "static void PlIdentity(", [], False),
    ("PlPromoteFresh(fresh);", "static void PlPromoteFresh(", [], False),
    ("PlLoadFile(fh, d1, w, lib, why, blobBytes);", "static void PlLoadFile(", [], False),
    ("PlPublish(dev, lib, lib1);", "static void PlPublish(", [], False),
    ("PlLogOpened(t0, why, blobBytes);", "static void PlLogOpened(", [], False),
]
CASES = [  # (file, original signature, calls, tampers: (old, new) on the split source)
    ("psojournal_pl.cpp", "void PlOpen(ID3D12Device* dev) {", CALLS, [
        ('f ? "" : "none"', 'f ? "none" : ""'),
        ("w.exeSize = jh.exeSize;", "w.exeSize = jh.exeStamp;"),
        ("if (!good || !MoveFileExW(fresh.c_str()", "if (!MoveFileExW(fresh.c_str()"),
        ("} else if (have.exeStamp != w.exeStamp || have.exeSize != w.exeSize) {", "} else if (have.exeStamp != w.exeStamp) {"),
        ("g_pl.dev2 = d2;", "g_pl.dev2 = nullptr;"),
        ("(double)blobBytes / 1048576.0", "(double)blobBytes / 1000000.0"),
        ("PlLoadFile(fh, d1, w, lib, why, blobBytes);", "PlLoadFile(fh, d1, w, lib, why, blobBytes); g_pl.fromFile = true;"),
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
