r"""split_proof_161729.py - offline proof for the performance-pc2 #161729 splits (no game):
frameoverlap DumpThreads (65) -> FoLogState/FoLogStack, gpuprof LogMlp (85) -> MlpRegionRows/MlpTopOps,
psojournal_file OpenJournal (88) -> PjScan/PjTrim/PjMarkKnown.

    py -I tests/split_proof_161729.py [base-rev, default 2ed98c0e9 = rewrite/untangle before the splits]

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
REV = sys.argv[1] if len(sys.argv) > 1 else "2ed98c0e9"
REPO = EF.parents[1]
OUT = EF / "build" / "split161729"
FLAGS = "/nologo /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE"
TUS = ["frameoverlap.cpp", "gpuprof.cpp", "psojournal_file.cpp"]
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
    """REV's mod/Nioh3EngineFix/src + mod/shared under build/split161729/base (headers resolve like the real build)"""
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
    ("frameoverlap.cpp", "void DumpThreads(const char* why) {", [
        ("FoLogState(why, nt);", "static void FoLogState(", [], False),
        ("FoLogStack(tids, i, fr, n);", "static void FoLogStack(", [], False),
    ], [
        ("W(0xD00),\n", "W(0xD08),\n"),
        ("V<HrFn>(d, 0x128)(d)", "V<HrFn>(d, 0x120)(d)"),
        ("F<uint32_t>(g_dev + 0x3C10)", "F<uint32_t>(g_dev + 0x3C08)"),
        ("o + 48 < sizeof line", "o + 40 < sizeof line"),
        ('" %s+%llX", mn', '" %s+%llx", mn'),
    ]),
    ("gpuprof.cpp", "void LogMlp() {", [
        ("MlpRegionRows(w, fT, ms);", "static void MlpRegionRows(", [], False),
        ("MlpTopOps(w, fT, ms);", "static void MlpTopOps(", ["int rank;"], False),
    ], [
        ("if (++rank > 30) break;", "if (++rank > 31) break;"),
        ("return x.a->tot > y.a->tot;", "return x.a->tot < y.a->tot;"),
        ("if (++rank > g_cfg.mlpTop) break;", "if (++rank >= g_cfg.mlpTop) break;"),
        ('a.kind == kMkEI ? "EI" : "D"', 'a.kind == kMkEI ? "D" : "EI"'),
        ("MlpTopOps(w, fT, ms);", "MlpTopOps(w, fT, ms); delete w;"),
    ]),
    ("psojournal_file.cpp", "void OpenJournal(ID3D12Device* dev) {", [
        ("PjScan(fresh, off, end, recs, nSh, nRs, bad);", "static void PjScan(", [], False),
        ("PjTrim(fresh, off, end, bad, want);", "static void PjTrim(", [], False),
        ("PjMarkKnown();", "static void PjMarkKnown(", [], False),
    ], [
        ("if (len > kMaxRecord) break;", "if (len >= kMaxRecord) break;"),
        ("++(tag == kTagShader ? nSh : nRs);", "++(tag == kTagShader ? nRs : nSh);"),
        ("        off = kHeaderSize;\n", "        off = 0;\n"),
        ('bad ? "bad chunk" : "incomplete chunk"', 'bad ? "incomplete chunk" : "bad chunk"'),
        ("g_rec.size() < kMaxRecKeys", "g_rec.size() <= kMaxRecKeys"),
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


# #163154 recut: split e59ccdd5e (DumpThreads/LogMlp/OpenJournal) changed /O2 code (split_codegen gate 10e4f20ca, e59ccdd5e^..e59ccdd5e CHANGED:
# moved lambdas and local structs (RR/OR vectors) get new COMDATs; helpers called out of line), so the split is undone on the tip. With FoLogState gone this proof is the recut check: the tip == the tip with
# the split undone.
RECUT_SPLITS = ["e59ccdd5e"]
RECUT_PATHS = ["mod/Nioh3EngineFix/src/frameoverlap.cpp", "mod/Nioh3EngineFix/src/gpuprof.cpp", "mod/Nioh3EngineFix/src/psojournal_file.cpp"]


def recut():
    if "void FoLogState(" in (EF / "src" / "frameoverlap.cpp").read_text(encoding="utf-8"):
        return None
    from split_recut import recut_gate, recut_rev  # noqa: E402
    rev = recut_rev(Path(__file__).name, RECUT_PATHS, REPO)
    print(f"#161729 split undone (recut #163154): recut check {rev[:9] if rev != '.' else 'working tree'}")
    return recut_gate("Nioh3EngineFix", RECUT_SPLITS, RECUT_PATHS, rev, REPO, rebuild=recut_rebuild)


def recut_rebuild(path, text):
    """the split source with the split undone (later edits kept): each CASES function rebuilt, its helpers removed"""
    for f, sig, calls, _ in CASES:
        if path.endswith("/" + f) and sig in text and all(c[1] in text for c in calls):  # no helpers: already unsplit
            text = text.replace(fn(text, sig), rebuild(text, sig, calls), 1)
            for _, hsig, _, _ in calls:
                h = fn(text, hsig)
                a = text.index(h)
                e = a + len(h)
                up = text.rfind("\n", 0, max(0, a - 1)) + 1  # start of the line above the helper
                if text[up:a].lstrip().startswith("template"):
                    a = up  # its template<...> line goes with it
                text = text[:a] + text[e:]
    return text


if __name__ == "__main__":
    _os = __import__("os"); _t = _os.path.dirname(_os.path.abspath(__file__))  # binding gate (#162364)
    sys.path.insert(0, _os.path.join(_t, "..", "..", "shared"))
    _rc = recut()
    if _rc is not None:
        sys.exit(_rc)
    from split_bind import gated_exit  # noqa: E402
    gated_exit(main(), REV, ".", ["mod/Nioh3EngineFix/src"], cwd=_os.path.join(_t, "..", "..", ".."))
