r"""split_proof_161903.py - offline proof for the cx-pc2 #161903 EngineFix splits (no game):
gpuopt.cpp HkResourceBarrier<S> -> HrbPassthrough, HrbKeepInPlace, HrbUav, HrbSameRes, HrbAppend (templates on S);
cbvupload.cpp CbuTableCall -> CbuUntrack, CbuScan, CbuBindCached, CbuCutRedo, CbuStore, CbuNoteTable;
thrsched_flp.cpp FlpThread -> FlpRestoreAll, FlpPruneDead, FlpScan (-> FlpConsider), FlpApply.

    py -I tests/split_proof_161903.py [base-rev, default 0c0e89805 = rw/ef-split3-161877 before this split]

The check puts every helper body back in place of its call, undoing only the call glue: a plain call -> its body;
'if (H(..)) continue;' -> body with 'return true;' -> 'continue;' and the trailing 'return false;' dropped (HrbUav, HrbSameRes);
FlpConsider (a loop body) -> body with 'return;' -> 'continue;'. Nested FlpScan -> FlpConsider is undone outer first.
The rebuilt function's C token stream (comments and whitespace ignored) must be IDENTICAL to the base revision's. Then every
helper and each dispatcher gets one tamper and the same rebuild must DIFFER, so the check is real. Last, gpuopt.cpp,
cbvupload.cpp and thrsched_flp.cpp are compiled with build.bat's cl flags from base and split sources: warnings must be equal
(line numbers masked). Ends "ALL SPLIT PROOFS OK". MSVC: env N3_MSVC_SETUP, else the repo's tools\msvc\setup_x64.bat, else
the pmsvc one.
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
REV = sys.argv[1] if len(sys.argv) > 1 else "0c0e89805"
REPO = EF.parents[1]
OUT = EF / "build" / "split161903"
FLAGS = "/nologo /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE"
TUS = ["gpuopt.cpp", "thrsched_flp.cpp"]
_setup = Path(os.environ["N3_MSVC_SETUP"]) if os.environ.get("N3_MSVC_SETUP") else REPO / "tools" / "msvc" / "setup_x64.bat"
if not _setup.exists():
    _setup = Path(r"C:\Users\User\pmsvc\msvc\setup_x64.bat")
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
    """REV's EF src + the shared headers the TUs reach under build/split161903/base"""
    d = OUT / "base"
    if d.exists():
        shutil.rmtree(d)
    tar = subprocess.run(["git", "archive", REV, "mod/Nioh3EngineFix/src", "mod/shared", "mod/settings", "mod/menu_navigation.h",
                          "mod/rematch_menu_bridge.h", "mod/Nioh3Training/src"], cwd=REPO, check=True, capture_output=True).stdout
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
    f = fn(text, sig)
    return f[f.index("{") + 1:f.rindex("}")]


class GlueError(Exception):
    pass


def put(text, old, new):
    if text.count(old) != 1:
        raise GlueError(old)
    return text.replace(old, new)


def bool_body(s, sig):
    """a 'false = stop' helper as the original inline code: drop the trailing 'return true;', 'return false;' -> 'return;'"""
    b = body(s, sig).rstrip()
    if not b.endswith("return true;") or b.count("return false;") != 1:
        raise GlueError(sig)
    return b[:-len("return true;")].replace("return false;", "return;")


def ret_body(s, sig, ok, bad, repl):
    """a helper whose trailing 'ok' return and early 'bad' returns map back to the inline code: drop the trailing ok, bad -> repl"""
    b = body(s, sig).rstrip()
    if not b.endswith(ok) or bad not in b:
        raise GlueError(sig)
    b = b[:-len(ok)]
    if ok in b:
        raise GlueError(sig)
    return b.replace(bad, repl)


def blk(s, sig):
    return "{" + body(s, sig) + "}"


def cont_body(s, sig, ok, bad, repl):
    """helper body mapped back to inline loop code: drop the trailing ok return (if any), bad -> repl"""
    b = body(s, sig).rstrip()
    if ok:
        if not b.endswith(ok):
            raise GlueError(sig)
        b = b[:-len(ok)]
        if ok in b:
            raise GlueError(sig)
    if bad not in b:
        raise GlueError(sig)
    return b.replace(bad, repl)


def rebuild_with(steps):
    def rb(s, sig):
        d = fn(s, sig)
        for call, hsig, kind in steps:
            if kind == "body":
                d = put(d, call, body(s, hsig))
            elif kind == "cont":
                d = put(d, call, cont_body(s, hsig, "return false;", "return true;", "continue;"))
            else:  # "loop": a loop body whose 'continue;' became 'return;'
                d = put(d, call, cont_body(s, hsig, None, "return;", "continue;"))
        return d
    return rb


HRB_REL = "mod/Nioh3EngineFix/src/gpuopt.cpp"
HRB_SIG = "void STDMETHODCALLTYPE HkResourceBarrier(ID3D12GraphicsCommandList* cl, UINT n, const D3D12_RESOURCE_BARRIER* b) {"
HRB = [("HrbPassthrough<S>(cl, n, b, ra);", "void HrbPassthrough(", "body"),
       ("HrbKeepInPlace<S>(i, cl, x);", "void HrbKeepInPlace(", "body"),
       ("if (HrbUav<S>(p, i, cl, x, r, same, uavCovered)) continue;", "bool HrbUav(", "cont"),
       ("if (HrbSameRes<S>(p, i, cl, x, same)) continue;", "bool HrbSameRes(", "cont"),
       ("HrbAppend<S>(p, i, cl, x, need);", "void HrbAppend(", "body")]
CBU_REL = "mod/Nioh3EngineFix/src/cbvupload.cpp"
CBU_SIG = 'extern "C" void CbuTableCall(uint8_t* c, int* rootIdx, int stage, uint8_t* layout, uint64_t* fenceCache) {'
CBU = [("CbuUntrack(c);", "void CbuUntrack(", "body"),
       ("CbuScan(x, k, c, stage, ent, count, mask0, tag, list, stag, cbn, mask, maskWould);", "void CbuScan(", "body"),
       ("CbuBindCached(c, k, stage, list, root, t, n, maskp, mask);", "void CbuBindCached(", "body"),
       ("CbuCutRedo(x, k, t, c, rootIdx, stage, layout, fenceCache, mask0, mask, maskp);", "void CbuCutRedo(", "body"),
       ("CbuStore(x, c, stage, ent, count, mask, tag, list, stag);", "void CbuStore(", "body"),
       ("CbuNoteTable(x, t, c, ring, cur0, wraps0, n, tag, list, stag, root);", "void CbuNoteTable(", "body")]
FLP_REL = "mod/Nioh3EngineFix/src/thrsched_flp.cpp"
FLP_SIG = "DWORD WINAPI FlpThread(LPVOID) {"
FLP = [("FlpRestoreAll(lw, on, why);", "void FlpRestoreAll(", "body"),
       ("FlpPruneDead(lw, haveLoad, havePoll);", "void FlpPruneDead(", "body"),
       ("FlpScan(snap, lw, tries);", "void FlpScan(", "body"),
       ("FlpConsider(tid, lw, tries);", "void FlpConsider(", "loop"),
       ("FlpApply(lw, on, why);", "void FlpApply(", "body")]

# CbuTableCall is not merged: its split left an out-of-line call to CbuScan in the hot path (cx-ops #161938 dumpbin);
# cbvupload.cpp stays at base, so its group and tampers are dropped. CBU above stays for the follow-up.
GROUPS = [("gpuopt.cpp HkResourceBarrier", HRB_REL, HRB_SIG, lambda s: rebuild_with(HRB)(s, HRB_SIG)),
          ("thrsched_flp.cpp FlpThread", FLP_REL, FLP_SIG, lambda s: rebuild_with(FLP)(s, FLP_SIG))]

TAMPERS = [  # (group index, function holding it, old, new) on the split source; one per helper + one per dispatcher
    (0, "void HrbPassthrough(", "Add(g_c.passthrough, n);", "Add(g_c.passthrough, n + 1);"),
    (0, "void HrbKeepInPlace(", "g_origRB[S](cl, 1, &x);", "g_origRB[S](cl, 0, &x);"),
    (0, "bool HrbUav(", "if (gpuopt_trace) TraceBarrier(cl, S, 3, x, true);", "if (gpuopt_trace) TraceBarrier(cl, S, 2, x, true);"),
    (0, "bool HrbSameRes(", "Add(g_c.undoDropped, 2);", "Add(g_c.undoDropped, 1);"),
    (0, "void HrbAppend(", "Add(g_c.fullSplits);", "Add(g_c.conflictSplits);"),
    (0, HRB_SIG, "if (HrbUav<S>(p, i, cl, x, r, same, uavCovered)) continue;",
     "if (HrbUav<S>(p, i, cl, x, r, same, !uavCovered)) continue;"),
    (1, "void FlpRestoreAll(", "if (!on && l.lowered) {", "if (l.lowered) {"),
    (1, "void FlpPruneDead(", "(lw[i].poll ? havePoll : haveLoad) = true;", "(lw[i].poll ? haveLoad : havePoll) = true;"),
    (1, "void FlpScan(", "te.dwSize = sizeof(te);", "te.dwSize = sizeof(te) - 4;"),
    (1, "void FlpConsider(", "if (t >= 5) return;", "if (t >= 6) return;"),
    (1, "void FlpApply(", "if (!l.lowered) l.orig = cur;", "l.orig = cur;"),
    (1, FLP_SIG, "FlpApply(lw, on, why);\n        g_flpThreads", "FlpApply(lw, !on, why);\n        g_flpThreads"),
]


def main():
    fails = 0
    srcs, bases = [], []
    for label, rel, sig, rb in GROUPS:
        old = base_text(REV, rel).replace("\r\n", "\n")
        new = (REPO / rel).read_text(encoding="utf-8").replace("\r\n", "\n")
        srcs.append(new)
        b = tokens(fn(old, sig))
        bases.append(b)
        got = tokens(rb(new))
        if got == b:
            print(f"{label}: IDENTICAL ({len(got)} tokens) vs {REV}")
        else:
            i = next((k for k, (x, y) in enumerate(zip(b, got)) if x != y), min(len(b), len(got)))
            print(f"{label}: DIFFER at token {i} (base {len(b)}, rebuilt {len(got)})\n  base: {' '.join(b[max(0, i - 8):i + 8])}\n"
                  f"  new : {' '.join(got[max(0, i - 8):i + 8])}")
            fails += 1
    caught_n = 0
    for gi, where, old, new in TAMPERS:
        s = srcs[gi]
        assert s.count(old) == 1, (where, old)
        assert old in fn(s, where), (where, old)
        t = s.replace(old, new)
        try:
            caught = tokens(GROUPS[gi][3](t)) != bases[gi]
        except GlueError:
            caught = True
        caught_n += caught
        print(f"  tamper {where.split('(')[0]}: {old[:50]!r}: {'CAUGHT' if caught else 'MISSED'}")
        fails += not caught
    print(f"tampers caught {caught_n}/{len(TAMPERS)}")
    wb, wn = warnings(base_tree(), "base"), warnings(EF / "src", "new")
    for tu in TUS:
        same = wb[tu] == wn[tu]
        print(f"warnings {tu}: base {len(wb[tu])}, split {len(wn[tu])}: {'EQUAL' if same else 'DIFFER'}")
        if not same:
            print("  base :", wb[tu], "\n  split:", wn[tu])
        fails += not same
    print("ALL SPLIT PROOFS OK" if not fails else f"FAILED ({fails})")
    return 1 if fails else 0


# #163151 recut: split d73609768 changed /O2 code; once recut this proof is the recut check.
RECUT_SPLITS = ["d73609768"]
RECUT_PATHS = ['mod/Nioh3EngineFix/src/cbvupload.cpp', 'mod/Nioh3EngineFix/src/gpuopt.cpp', 'mod/Nioh3EngineFix/src/thrsched_flp.cpp']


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
