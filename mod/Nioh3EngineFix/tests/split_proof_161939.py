r"""split_proof_161939.py - offline proof for the cx-pc2 #161939 EngineFix splits (no game):
dllmain.cpp CensusAttempt -> CensusSnapshot, CensusSuspend, CensusRip, CensusNewThreads, CensusPublish;
gpuopt.cpp RewriteBarriers -> RbwNonTransition, RbwR2 (-> RbwR2a, RbwR2b);
extraperf.cpp ApplyS -> ApsCloudFog, ApsShadowTerrain, ApsAoPost, ApsSsr.

    py -I tests/split_proof_161939.py [base-rev, default d73609768 = rw/ef-split3-161903 before this split]

The check puts every helper body back in place of its call, undoing only the call glue: a plain call -> its body;
'if (RbwNonTransition(..)) continue;' -> body with 'return true;' -> 'continue;' and the trailing 'return false;' dropped;
'if (!CensusSnapshot(..)) return false;' -> '{' body '}' with the trailing 'return true;' dropped (its one early
'return false;' stays: the caller returned false too). Nested RbwR2 -> RbwR2a/RbwR2b is undone outer first.
The rebuilt function's C token stream (comments and whitespace ignored) must be IDENTICAL to the base revision's. Then every
helper and each dispatcher gets one tamper and the same rebuild must DIFFER, so the check is real. Last, dllmain.cpp,
gpuopt.cpp and extraperf.cpp are compiled with build.bat's cl flags from base and split sources: warnings must be equal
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
REV = sys.argv[1] if len(sys.argv) > 1 else "d73609768"
REPO = EF.parents[1]
OUT = EF / "build" / "split161939"
FLAGS = "/nologo /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE"
TUS = ["dllmain.cpp", "gpuopt.cpp", "extraperf.cpp"]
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
    """REV's EF src + the shared headers the TUs reach under build/split161939/base"""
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
            elif kind == "blkret":  # 'if (!H(..)) return false;' over a block whose early exit returned false
                d = put(d, call, "{" + cont_body(s, hsig, "return true;", "return false;", "return false;") + "}")
            elif kind == "cont":
                d = put(d, call, cont_body(s, hsig, "return false;", "return true;", "continue;"))
            else:  # "loop": a loop body whose 'continue;' became 'return;'
                d = put(d, call, cont_body(s, hsig, None, "return;", "continue;"))
        return d
    return rb


CEN_REL = "mod/Nioh3EngineFix/src/dllmain.cpp"
CEN_SIG = "bool CensusAttempt(std::vector<Item*>& items,"
CEN = [("if (!CensusSnapshot(nextThread, self, pid, md, hs, tids)) return false;", "bool CensusSnapshot(", "blkret"),
       ("CensusSuspend(hs, tids, suspended, md);", "void CensusSuspend(", "body"),
       ("CensusRip(hs, tids, suspended, items, md, clash);", "void CensusRip(", "body"),
       ("CensusNewThreads(nextThread, self, tids, md, clash);", "void CensusNewThreads(", "body"),
       ("CensusPublish(items, mwSites, md, written, uncertain, stop);", "void CensusPublish(", "body")]
RBW_REL = "mod/Nioh3EngineFix/src/gpuopt.cpp"
RBW_SIG = "UINT RewriteBarriers(ID3D12GraphicsCommandList* cl, UINT n,"
RBW = [("if (RbwNonTransition(x, out, glue, m)) continue;", "bool RbwNonTransition(", "cont"),
       ("RbwR2(x, t, e, tid, gen, r2a, r2b, after, out, glue, m, handled);", "void RbwR2(", "body"),
       ("RbwR2a(x, P, out, glue, m);", "void RbwR2a(", "body"),
       ("RbwR2b(x, t, P, after, out, glue, m);", "void RbwR2b(", "body")]
APS_REL = "mod/Nioh3EngineFix/src/extraperf.cpp"
APS_SIG = "void ApplyS(uint8_t* S) {"
APS = [("ApsCloudFog(S);", "void ApsCloudFog(", "body"),
       ("ApsShadowTerrain(S);", "void ApsShadowTerrain(", "body"),
       ("ApsAoPost(S);", "void ApsAoPost(", "body"),
       ("ApsSsr(S);", "void ApsSsr(", "body")]

GROUPS = [("dllmain.cpp CensusAttempt", CEN_REL, CEN_SIG, lambda s: rebuild_with(CEN)(s, CEN_SIG)),
          ("gpuopt.cpp RewriteBarriers", RBW_REL, RBW_SIG, lambda s: rebuild_with(RBW)(s, RBW_SIG)),
          ("extraperf.cpp ApplyS", APS_REL, APS_SIG, lambda s: rebuild_with(APS)(s, APS_SIG))]

TAMPERS = [  # (group index, function holding it, old, new) on the split source; one per helper + one per dispatcher
    (0, "bool CensusSnapshot(", "if (tid == self) continue;", "if (tid == pid) continue;"),
    (0, "void CensusSuspend(", "if(state!=WAIT_TIMEOUT){++md.suspend;md.stage=\"PreSuspendWait\"", "if(state==WAIT_TIMEOUT){++md.suspend;md.stage=\"PreSuspendWait\""),
    (0, "void CensusRip(", "md.ip=ctx.Rip;md.site=it->s->id;break;}", "md.ip=ctx.Rip;md.site=0;break;}"),
    (0, "void CensusNewThreads(", "if (!complete) {clash = true;", "if (complete) {clash = true;"),
    (0, "void CensusPublish(", "if (*uncertain) *stop = true;", "if (!*uncertain) *stop = true;"),
    (0, CEN_SIG, "CensusRip(hs, tids, suspended, items, md, clash);\n    if (!clash) {",
     "CensusRip(hs, tids, suspended, items, md, clash);\n    if (clash) {"),
    (1, "bool RbwNonTransition(", "if (x.Aliasing.pResourceAfter) ResFind(x.Aliasing.pResourceAfter)->last = 0;",
     "if (x.Aliasing.pResourceAfter) ResFind(x.Aliasing.pResourceBefore)->last = 0;"),
    (1, "void RbwR2a(", "out[m++].Transition.StateBefore = (D3D12_RESOURCE_STATES)(P | kShaderRead);",
     "out[m++].Transition.StateBefore = (D3D12_RESOURCE_STATES)(P | kReadMask);"),
    (1, "void RbwR2b(", "u.UAV.pResource = t.pResource;", "u.UAV.pResource = nullptr;"),
    (1, "void RbwR2(", "} else if (e->lastTid != tid || e->lastGen == gen) {", "} else if (e->lastTid != tid || e->lastGen != gen) {"),
    (1, RBW_SIG, "if ((r2a || r2b) && whole && before == 0 && after != 0) {", "if ((r2a || r2b) && before == 0 && after != 0) {"),
    (2, "void ApsCloudFog(", "PutMulInt(S, g_f[fFogZ], kFogScaleMul[fs], 8);", "PutMulInt(S, g_f[fFogZ], kFogScaleMul[fs], 16);"),
    (2, "void ApsShadowTerrain(", "PutMulFloat(S, g_f[fTessRate], kTerMul[l]);", "PutMulFloat(S, g_f[fTessRate], kShdMul[l]);"),
    (2, "void ApsAoPost(", "if (post >= 2) PutConst(S, g_f[fBloom], 0);", "if (post >= 1) PutConst(S, g_f[fBloom], 0);"),
    (2, "void ApsSsr(", "if (l >= 2) PutMulInt(S, g_f[fSsrSteps], 0.5f, 1);", "if (l >= 1) PutMulInt(S, g_f[fSsrSteps], 0.5f, 1);"),
    (2, APS_SIG, "ApsAoPost(S);\n    ApsSsr(S);", "ApsSsr(S);\n    ApsAoPost(S);"),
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


# #163151 recut: split f6cf08006 15bc2f6c0 changed /O2 code; once recut this proof is the recut check.
RECUT_SPLITS = ['f6cf08006', '15bc2f6c0']
RECUT_PATHS = ['mod/Nioh3EngineFix/src/dllmain.cpp', 'mod/Nioh3EngineFix/src/extraperf.cpp', 'mod/Nioh3EngineFix/src/gpuopt.cpp']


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
