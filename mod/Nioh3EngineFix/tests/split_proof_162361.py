r"""split_proof_162361.py - offline proof for the cx-pc2/1 #162361 EngineFix splits (41-60 tier, no game):
thrsched.cpp CensusThread -> TsWindow, TsWait; memstats.cpp LogLine -> MsProc, MsVram, MsSys, MsFirst, MsDelta;
asyncslots.cpp BootTry -> BtSlot0, BtSlotsN.

    py -I tests/split_proof_162361.py [base-rev, default 9a36a2e37 = rewrite/untangle with this split's claim rows]

Also checks every helper is declared __forceinline (tests/split_disasm_162361.py checks the /O2 code of the three split
functions is the base's instruction for instruction).

The check puts every helper body back in place of its call (a plain call -> its body). The rebuilt function's C token
stream (comments and whitespace ignored) must be IDENTICAL to the base revision's. Then the whole file with the function
rebuilt and the helper definitions removed must be token-IDENTICAL to the base file (nothing else moved). Then every
helper and each dispatcher gets one tamper and the same rebuild must DIFFER, so the check is real. Last, thrsched.cpp,
memstats.cpp and asyncslots.cpp are compiled with build.bat's cl flags from base and split sources: warnings must be
equal (line numbers masked). Then split_bind's argument-binding gate. Ends "ALL SPLIT PROOFS OK". MSVC: env
N3_MSVC_SETUP, else the repo's tools\msvc\setup_x64.bat, else the pmsvc one.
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
REV = sys.argv[1] if len(sys.argv) > 1 else "9a36a2e37"
SPLIT = "771c447cf"  # the split commit (whole-file check, #163368)
REPO = EF.parents[1]
OUT = EF / "build" / "split162361"
FLAGS = "/nologo /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE"
TUS = ["thrsched.cpp", "memstats.cpp", "asyncslots.cpp"]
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
    """REV's EF src + the shared headers the TUs reach under build/split162361/base"""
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
    i, depth = (a + len(sig) - 1 if sig.endswith("{") else text.index("{", a)), 0  # TailFn's sig has a '{' in a comment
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


CEN_SIG = "DWORD WINAPI CensusThread(LPVOID) {"
CEN = [("TsWindow(el, t0);", "void TsWindow(", "body"), ("TsWait(timer);", "void TsWait(", "body")]
MLL_SIG = "void LogLine() {"
MLL = [("MsProc(s, pm, peakWs);", "void MsProc(", "body"), ("MsVram(vram, s, vlb, vnb);", "void MsVram(", "body"),
       ("MsSys(sys, haveSys, ms);", "void MsSys(", "body"), ("MsFirst(s);", "void MsFirst(", "body"),
       ("MsDelta(delta, s, f, mins);", "void MsDelta(", "body")]
BTT_SIG = "bool BootTry(uintptr_t base, BootCfg& b, void (*log)(const char*, ...)) {"
BTT = [("BtSlot0(base, b, gate, tab, added);", "void BtSlot0(", "body"), ("BtSlotsN(b, tab, added);", "void BtSlotsN(", "body")]
SRC = "mod/Nioh3EngineFix/src/"
GROUPS = [("thrsched.cpp CensusThread", SRC + "thrsched.cpp", CEN_SIG, lambda s: rebuild_with(CEN)(s, CEN_SIG), CEN),
          ("memstats.cpp LogLine", SRC + "memstats.cpp", MLL_SIG, lambda s: rebuild_with(MLL)(s, MLL_SIG), MLL),
          ("asyncslots.cpp BootTry", SRC + "asyncslots.cpp", BTT_SIG, lambda s: rebuild_with(BTT)(s, BTT_SIG), BTT)]
HELPERS = [(0, h) for _, h, _ in CEN] + [(1, h) for _, h, _ in MLL] + [(2, h) for _, h, _ in BTT]

TAMPERS = [  # (group index, function holding it, old, new) on the split source; one per helper + one per dispatcher
    (0, "void TsWindow(", "g_costUs.clear();", "g_costUs.shrink_to_fit();"),
    (0, "void TsWait(", "else Sleep(1);", "else Sleep(2);"),
    (0, CEN_SIG, "TsWindow(el, t0);", "TsWindow(el + 1, t0);"),
    (1, "void MsProc(", "s.ws = (double)pm.WorkingSetSize / kMB;", "s.ws = (double)pm.PeakWorkingSetSize / kMB;"),
    (1, "void MsVram(", '"VRAM n/a"', '"VRAM na"'),
    (1, "void MsSys(", "(double)ms.ullAvailPhys / kMB", "(double)ms.ullTotalPhys / kMB"),
    (1, "void MsFirst(", "g_first.vn = s.vn;", "g_first.vn = s.vl;"),
    (1, "void MsDelta(", "if (mins > 0.1)", "if (mins > 0.2)"),
    (1, MLL_SIG, "MsDelta(delta, s, f, mins);", "MsDelta(delta, s, f, mins + 1);"),
    (2, "void BtSlot0(", "tab[0] = 1; VirtualProtect", "tab[0] = 2; VirtualProtect"),
    (2, "void BtSlotsN(", "if (tab[12 * i] == 1) added |= 1u << i;", "if (tab[12 * i] == 1) added |= 2u << i;"),
    (2, BTT_SIG, "BtSlotsN(b, tab, added);", "BtSlotsN(b, tab + 1, added);"),
]


def whole(s, gi):
    """the split file with the function rebuilt and every helper definition removed (comments are not tokens)"""
    label, rel, sig, rb, steps = GROUPS[gi]
    t = s.replace(fn(s, sig), rb(s), 1)
    for _, hsig, _ in steps:
        t = put(t, fn(t, "__forceinline " + hsig), "")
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
        # the whole-file check is about the split commit (it changed nothing else in the file); once later work edits the
        # file (#162841 split cbvupload Start, recuts) it is judged on the split commit's text; the function check above
        # still judges the tip (same fix as split_proof_162556, #163154)
        at, wf = "", new
        sp = base_text(SPLIT, rel).replace("\r\n", "\n")
        if sp != new:
            at, wf = f" (at split {SPLIT}: {rel.rsplit('/', 1)[-1]} changed after it)", sp
        same = tokens(whole(wf, gi)) == tokens(old)
        print(f"{label}: whole file (function rebuilt, helpers removed) {'IDENTICAL' if same else 'DIFFER'} vs {REV}{at}")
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
