r"""split_proof_162148.py - offline proof for the cx-pc2/1 #162148 EngineFix splits (41-60 tier, no game):
pmode.cpp ChainOf -> PmOverRate, PmChainHz, PmChainState; cbvstage.cpp Create -> CbfUsable, CbfRings, CbfMapSub;
replayprof.cpp VerifyLayout -> RpfLoopOk, RpfSubOk, RpfWaitOk, RpfTable.

    py -I tests/split_proof_162148.py [base-rev, default cda6a6526 = rewrite/untangle before this split]

Also checks every helper is declared __forceinline (the call check is tests/split_disasm_162148.py).

The check puts every helper body back in place of its call: a plain call -> its body; 'if (!H()) return;' -> body without
the trailing 'return true;' and 'return false;' -> 'return;'; 'if (!H()) return false;' -> body without the trailing
'return true;'. The rebuilt function's C token stream (comments and whitespace ignored) must be IDENTICAL to the base
revision's. Then every helper and each dispatcher gets one tamper and the same rebuild must DIFFER, so the check is real.
Last, pmode.cpp, cbvstage.cpp and replayprof.cpp are compiled with build.bat's cl flags from base and split sources:
warnings must be equal (line numbers masked). Ends "ALL SPLIT PROOFS OK". MSVC: env N3_MSVC_SETUP, else the repo's
tools\msvc\setup_x64.bat, else the pmsvc one.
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
REV = sys.argv[1] if len(sys.argv) > 1 else "cda6a6526"
REPO = EF.parents[1]
OUT = EF / "build" / "split162148"
FLAGS = "/nologo /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE"
TUS = ["pmode.cpp", "cbvstage.cpp", "replayprof.cpp"]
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
    """REV's EF src + the shared headers the TUs reach under build/split162148/base"""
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
            elif kind == "bool":  # 'if (!H(..)) return;' <- body without the trailing 'return true;', 'return false;' -> 'return;'
                b = body(s, hsig).rstrip()
                if not b.endswith("return true;") or "return false;" not in b:
                    raise GlueError(hsig)
                d = put(d, call, b[:-len("return true;")].replace("return false;", "return;"))
            elif kind == "keep":  # 'if (!H(..)) return false;' <- body without the trailing 'return true;'
                b = body(s, hsig).rstrip()
                if not b.endswith("return true;") or b[:-len("return true;")].count("return true;"):
                    raise GlueError(hsig)
                d = put(d, call, b[:-len("return true;")])
            elif kind == "cont":
                d = put(d, call, cont_body(s, hsig, "return false;", "return true;", "continue;"))
            else:  # "loop": a loop body whose 'continue;' became 'return;'
                d = put(d, call, cont_body(s, hsig, None, "return;", "continue;"))
        return d
    return rb


CHO_SIG = "Chain* ChainOf(IDXGISwapChain* sc, int64_t now) {"
CHO = [("PmOverRate(e, sc, now);", "void PmOverRate(", "body"), ("PmChainHz(e, sc);", "void PmChainHz(", "body"),
       ("PmChainState(e, sc, d, fs, can);", "void PmChainState(", "body")]
CBF_SIG = "void Create(uint8_t* c) {"
CBF = [("if (!CbfUsable(size)) return;", "bool CbfUsable(", "bool"), ("if (!CbfRings(size)) return;", "bool CbfRings(", "bool"),
       ("if (!CbfMapSub(p)) return;", "bool CbfMapSub(", "bool")]
RPF_SIG = "bool VerifyLayout() {"
RPF = [("if (!RpfLoopOk(b)) return false;", "bool RpfLoopOk(", "keep"), ("if (!RpfSubOk(b)) return false;", "bool RpfSubOk(", "keep"),
       ("if (!RpfWaitOk(b)) return false;", "bool RpfWaitOk(", "keep"), ("return RpfTable(b);", "bool RpfTable(", "body")]
SRC = "mod/Nioh3EngineFix/src/"
GROUPS = [("pmode.cpp ChainOf", SRC + "pmode.cpp", CHO_SIG, lambda s: rebuild_with(CHO)(s, CHO_SIG)),
          ("cbvstage.cpp Create", SRC + "cbvstage.cpp", CBF_SIG, lambda s: rebuild_with(CBF)(s, CBF_SIG)),
          ("replayprof.cpp VerifyLayout", SRC + "replayprof.cpp", RPF_SIG, lambda s: rebuild_with(RPF)(s, RPF_SIG))]
HELPERS = [(0, h) for _, h, _ in CHO] + [(1, h) for _, h, _ in CBF] + [(2, h) for _, h, _ in RPF]

TAMPERS = [  # (group index, function holding it, old, new) on the split source; one per helper + one per dispatcher
    (0, "void PmOverRate(", "e->overLogged = true;", "e->overLogged = false;"),
    (0, "void PmChainHz(", "dm.dmSize = sizeof(dm);", "dm.dmSize = sizeof(od);"),
    (0, "void PmChainState(", "e->flags = d.Flags;", "e->flags = 0;"),
    (0, CHO_SIG, "PmChainState(e, sc, d, fs, can);", "PmChainState(e, sc, d, fs, 1);"),
    (1, "bool CbfUsable(", "size < 65536", "size < 65535"),
    (1, "bool CbfRings(", "rd.SampleDesc.Count = 1;", "rd.SampleDesc.Count = 2;"),
    (1, "bool CbfMapSub(", "D3D12_RANGE none{0, 0};", "D3D12_RANGE none{0, 1};"),
    (1, CBF_SIG, "if (!CbfRings(size)) return;", "if (!CbfRings(size >> 1)) return;"),
    (2, "bool RpfLoopOk(", "p[2] != 0x05", "p[2] != 0x06"),
    (2, "bool RpfSubOk(", "q[2] != 0x3D", "q[2] != 0x3E"),
    (2, "bool RpfWaitOk(", "w[1] != 0x15", "w[1] != 0x16"),
    (2, "bool RpfTable(", "else if (InSelf(v)) ++own;", "else if (InSelf(v)) ++eng;"),
    (2, RPF_SIG, "if (!RpfSubOk(b)) return false;", "if (!RpfSubOk(b)) return true;"),
]


def main():
    fails = 0
    for gi, hsig in HELPERS:
        ok = ("__forceinline " + hsig) in (REPO / GROUPS[gi][1]).read_text(encoding="utf-8")
        print(f"  {hsig.split(' ', 1)[1][:-1]}: {'__forceinline' if ok else 'NOT __forceinline'}")
        fails += not ok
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


# #163297/#163334 recut: split 40c6729bb changed /O2 code only in cbvstage (Create) (gate 10e4f20ca, bridge file #10395, 40c6729bb^..40c6729bb;
# pmode and replayprof identical). So only the cbvstage Create cut is undone; pmode ChainOf and replayprof VerifyLayout stay split.
# With CbfUsable gone this proof is the recut check: the tip compiles to the same code as the tip with the whole split undone
# (all 3 TUs; the kept cuts are judged by split_codegen there).
RECUT_SPLITS = ["40c6729bb"]
RECUT_PATHS = ['mod/Nioh3EngineFix/src/cbvstage.cpp', 'mod/Nioh3EngineFix/src/pmode.cpp', 'mod/Nioh3EngineFix/src/replayprof.cpp']


def recut():
    if "bool CbfUsable(" in (EF / "src" / "cbvstage.cpp").read_text(encoding="utf-8"):
        return None
    from split_recut import recut_gate, recut_rev  # noqa: E402
    rev = recut_rev(Path(__file__).name, RECUT_PATHS, REPO)
    print(f"#162148 cbvstage Create cut undone (recut #163297/#163334): recut check {rev[:9] if rev != '.' else 'working tree'}")
    return recut_gate("Nioh3EngineFix", RECUT_SPLITS, RECUT_PATHS, rev, REPO)


if __name__ == "__main__":
    _os = __import__("os"); _t = _os.path.dirname(_os.path.abspath(__file__))  # binding gate (#162364)
    sys.path.insert(0, _os.path.join(_t, "..", "..", "shared"))
    _rc = recut()
    if _rc is not None:
        sys.exit(_rc)
    from split_bind import gated_exit  # noqa: E402
    gated_exit(main(), REV, ".", ["mod/Nioh3EngineFix/src"], cwd=_os.path.join(_t, "..", "..", ".."))
