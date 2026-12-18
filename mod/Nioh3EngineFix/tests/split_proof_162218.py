r"""split_proof_162218.py - offline proof for the cx-pc2 #162218 EF splits (41-60 tier, no game):
loadmem.cpp SweeperMain (48) -> SmScan, thrsched.cpp Ingest (55) -> IngestThr,
bootnotice.cpp Watch (41) -> BnSkips/BnSaveMgr (all helpers __forceinline).

    py -I tests/split_proof_162218.py [base-rev, default 7231b19b8 = rewrite/untangle before the splits]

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
REV = sys.argv[1] if len(sys.argv) > 1 else "7231b19b8"
REPO = EF.parents[1]
OUT = EF / "build" / "split162218"
FLAGS = "/nologo /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE"
TUS = ["loadmem.cpp", "thrsched.cpp", "bootnotice.cpp"]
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
    """REV's mod/Nioh3EngineFix/src + mod/shared under build/split162218/base (headers resolve like the real build)"""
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
        nm = hsig.split("(")[0].split()[-1]  # args of the helper call itself (not of an enclosing if)
        c0 = call.index(nm + "(") + len(nm) + 1
        args = [a.strip() for a in call[c0:call.index(")", c0)].split(",") if a.strip()]
        h = s[s.index(hsig):]
        pl = h[h.index("(") + 1:h.index(") {")]  # array refs: "HANDLE (&th)[1024]" -> th
        params = [re.findall(r"\w+", re.sub(r"\[\w*\]", "", p))[-1] for p in pl.split(",")] if pl.strip() else []
        if args != params:
            bad.append((call, params))
    return bad


CASES = [  # (file, original signature, calls (call, helper sig, prelude, wrap), tampers (old, new) on the split source)
    ("loadmem.cpp", "DWORD WINAPI SweeperMain(LPVOID) {", [
        ("SmScan(arena, heaps, states, nh);", "static __forceinline void SmScan(", [], False),
    ], [
        ("const size_t nf = FindHeaps(arena, found, 96);", "const size_t nf = FindHeaps(arena, found, 95);"),
        ("if (!have && nh < 96) {", "if (!have && nh <= 96) {"),
        ("g_heapCount = nh;", "g_heapCount = nh + 1;"),
        ("if (nh && g_state == 0) {", "if (nh && g_state != 3) {"),
        ("SmScan(arena, heaps, states, nh);", "(void)0;"),
    ]),
    ("thrsched.cpp", "void Ingest() {", [
        ("IngestThr(t, tid);", "static __forceinline void IngestThr(", [], False),
    ], [
        ("memcpy(&csw, t + kTiCsw, 4);", "memcpy(&csw, t + kTiState, 4);"),
        ("memcpy(&pr, t + kTiPrio, 4);", "memcpy(&pr, t + kTiBase, 4);"),
        ("r.csw0 = csw;", "r.csw0 = 0;"),
        ("++r.n[BucketOf(st, rs)];", "++r.n[BucketOf(rs, st)];"),
        ("if (tid == g_selfTid) continue;", "if (tid == 0) continue;"),
    ]),
    ("bootnotice.cpp", "DWORD WINAPI Watch(void* param) {", [
        ("BnSkips(page, s1, s2);", "static __forceinline void BnSkips(", [], False),
        ("BnSaveMgr(st, lastSm);", "static __forceinline void BnSaveMgr(", [], False),
    ], [
        ("if (k1 > s1) g_log(", "if (k1 >= s1) g_log("),
        ("(#%ld; answered as No: settings unchanged)\", s2 = k2);", "(#%ld; answered as No: settings unchanged)\", s1 = k2);"),
        ("ReadI32(sm + 0x10, &v) && v != lastSm", "ReadI32(sm + 0x14, &v) && v != lastSm"),
        ("        lastSm = v;\n    }\n}", "    }\n}"),
        ("BnSkips(page, s1, s2);", "BnSkips(page, s2, s1);"),
    ]),
]


def main():
    fails = 0
    for f, sig, calls, tampers in CASES:
        rel = "mod/Nioh3EngineFix/src/" + f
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


# #163297/#163334 recut: split b6f5405cd changed /O2 code in bootnotice (Watch) and thrsched (Ingest, and CensusThread in the same TU)
# (gate 10e4f20ca, bridge file #10395; loadmem identical). So the Watch and Ingest cuts are undone; loadmem SweeperMain stays split.
# With BnSkips gone this proof is the recut check: the tip compiles to the same code as the tip with the whole split undone
# (all 3 TUs; the kept SweeperMain cut is judged by split_codegen there).
RECUT_SPLITS = ["b6f5405cd"]
RECUT_PATHS = ['mod/Nioh3EngineFix/src/bootnotice.cpp', 'mod/Nioh3EngineFix/src/loadmem.cpp', 'mod/Nioh3EngineFix/src/thrsched.cpp']


def recut():
    if "void BnSkips(" in (EF / "src" / "bootnotice.cpp").read_text(encoding="utf-8"):
        return None
    from split_recut import recut_gate, recut_rev  # noqa: E402
    rev = recut_rev(Path(__file__).name, RECUT_PATHS, REPO)
    print(f"#162218 Watch+Ingest cuts undone (recut #163297/#163334): recut check {rev[:9] if rev != '.' else 'working tree'}")
    return recut_gate("Nioh3EngineFix", RECUT_SPLITS, RECUT_PATHS, rev, REPO)


if __name__ == "__main__":
    _os = __import__("os"); _t = _os.path.dirname(_os.path.abspath(__file__))  # binding gate (#162364)
    sys.path.insert(0, _os.path.join(_t, "..", "..", "shared"))
    _rc = recut()
    if _rc is not None:
        sys.exit(_rc)
    from split_bind import gated_exit  # noqa: E402
    gated_exit(main(), REV, ".", ["mod/Nioh3EngineFix/src"], cwd=_os.path.join(_t, "..", "..", ".."))
