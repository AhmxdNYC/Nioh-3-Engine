r"""split_proof_162634.py - offline proof for the cx-pc2/0 #162634 EngineFix splits (41-60 tier, no game):
psojournal_pl.cpp PlOpen -> PlOpenGate, PlOpenCreate, PlOpenClaim; readhook.cpp Start -> StartSrLog, StartGate;
vpad.cpp HkXInputGetState -> HkXiMix.

    py -I tests/split_proof_162634.py [base-rev, default 3fc8cd1ae = rewrite/untangle before this split]

Also checks every helper is declared __forceinline (tests/split_disasm_162634.py checks the /O2 code of the three split
functions is the base's instruction for instruction).

The check puts every helper body back in place of its call (a plain call -> its body; 'if (!H(..)) return;' -> its body
without the trailing 'return true;' and 'return false;' -> 'return;'; 'if (!H(..)) return false;' -> its body without the
trailing 'return true;'; StartSrLog(c, log); -> '{' body '}', the bare scope block it was). The rebuilt function's C token
stream (comments and whitespace ignored) must be IDENTICAL to the base revision's. Then the whole file with the function
rebuilt and the helper definitions removed must be token-IDENTICAL to the base file (nothing else moved). Then every helper
and each dispatcher gets one tamper and the same rebuild must DIFFER, so the check is real. Last, psojournal_pl.cpp,
readhook.cpp and vpad.cpp are compiled with build.bat's cl flags from base and split sources: warnings must be equal (line
numbers masked). Then split_bind's argument-binding gate. Ends "ALL SPLIT PROOFS OK".
MSVC: env N3_MSVC_SETUP, else the repo's tools\msvc\setup_x64.bat, else the pmsvc one.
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
from split_proof_lib import base_text, binding_gate, tokens  # noqa: E402

EF = Path(__file__).resolve().parents[1]
REV = sys.argv[1] if len(sys.argv) > 1 else "3fc8cd1ae"
REPO = EF.parents[1]
OUT = EF / "build" / "split162634"
FLAGS = "/nologo /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE"
TUS = ["psojournal_pl.cpp", "readhook.cpp", "vpad.cpp"]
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
    """REV's EF src + the shared headers the TUs reach under build/split162634/base"""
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
    i, depth = (a + len(sig) - 1 if sig.endswith("{") else text.index("{", a)), 0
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
            elif kind == "block":  # 'H(..);' <- '{' body '}' (the bare scope block it was)
                d = put(d, call, blk(s, hsig))
            elif kind == "cont":
                d = put(d, call, cont_body(s, hsig, "return false;", "return true;", "continue;"))
            else:  # "loop": a loop body whose 'continue;' became 'return;'
                d = put(d, call, cont_body(s, hsig, None, "return;", "continue;"))
        return d
    return rb


PL_SIG = "void PlOpen(ID3D12Device* dev) {"
PL = [("if (!PlOpenGate(f)) return;", "bool PlOpenGate(", "bool"), ("if (!PlOpenCreate(d1, lib)) return;", "bool PlOpenCreate(", "bool"),
      ("if (!PlOpenClaim(lib, lib1)) return;", "bool PlOpenClaim(", "bool")]
RH_SIG = "bool Start(const ioctx::Ctx& c, bool loadStatsOn) {"
RH = [("StartSrLog(c, log);", "void StartSrLog(", "block"), ("if (!StartGate(c, log, probe)) return false;", "bool StartGate(", "keep")]
VP_SIG = "DWORD WINAPI HkXInputGetState(DWORD idx, XINPUT_STATE* st) {"
VP = [("HkXiMix(st, p);", "void HkXiMix(", "body")]
SRC = "mod/Nioh3EngineFix/src/"
GROUPS = [("psojournal_pl.cpp PlOpen", SRC + "psojournal_pl.cpp", PL_SIG, lambda s: rebuild_with(PL)(s, PL_SIG), PL),
          ("readhook.cpp Start", SRC + "readhook.cpp", RH_SIG, lambda s: rebuild_with(RH)(s, RH_SIG), RH),
          ("vpad.cpp HkXInputGetState", SRC + "vpad.cpp", VP_SIG, lambda s: rebuild_with(VP)(s, VP_SIG), VP)]
HELPERS = [(0, h) for _, h, _ in PL] + [(1, h) for _, h, _ in RH] + [(2, h) for _, h, _ in VP]

TAMPERS = [  # (group index, function holding it, old, new) on the split source; one per helper + one per dispatcher
    (0, "bool PlOpenGate(", "if (g_cfg.pl != 1) {", "if (g_cfg.pl != 2) {"),
    (0, "bool PlOpenCreate(", "PlCreate(d1, nullptr, 0, &lib);", "PlCreate(d1, nullptr, 1, &lib);"),
    (0, "bool PlOpenClaim(", "compare_exchange_strong(expect, 1)", "compare_exchange_strong(expect, 2)"),
    (0, PL_SIG, "if (!PlOpenGate(f)) return;", "if (!PlOpenGate(0)) return;"),
    (1, "void StartSrLog(", "bool srWine = false;", "bool srWine = true;"),
    (1, "bool StartGate(", "if (!c.knownBuild) {", "if (c.knownBuild) {"),
    (1, RH_SIG, "if (!StartGate(c, log, probe)) return false;", "if (!StartGate(c, log, false)) return false;"),
    (2, "void HkXiMix(", "g.wButtons |= p.buttons;", "g.wButtons = p.buttons;"),
    (2, VP_SIG, "HkXiMix(st, p);", "HkXiMix(st, Pad{});"),
]


def whole(s, gi):
    """the split file with the function rebuilt and every helper definition removed (comments are not tokens)"""
    label, rel, sig, rb, steps = GROUPS[gi]
    t = s.replace(fn(s, sig), rb(s), 1)
    for _, hsig, _ in steps:
        t = put(t, fn(t, "static __forceinline " + hsig), "")
    return t


def main():
    fails = 0
    for gi, hsig in HELPERS:
        ok = ("__forceinline " + hsig) in (REPO / GROUPS[gi][1]).read_text(encoding="utf-8")
        print(f"  {hsig.split(' ', 1)[1][:-1]}: {'__forceinline' if ok else 'NOT __forceinline'}")
        fails += not ok
    srcs, bases = [], []
    for gi, (label, rel, sig, rb, _) in enumerate(GROUPS):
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
        same = tokens(whole(new, gi)) == tokens(old)
        print(f"{label}: whole file (function rebuilt, helpers removed) {'IDENTICAL' if same else 'DIFFER'} vs {REV}")
        fails += not same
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
    fails += binding_gate(REV, ("mod/Nioh3EngineFix/src",))  # argument binding (docs/dev/split-proof.md step 5)
    print("ALL SPLIT PROOFS OK" if not fails else f"FAILED ({fails})")
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
