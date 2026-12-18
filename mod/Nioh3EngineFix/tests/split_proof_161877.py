r"""split_proof_161877.py - offline proof for the cx-pc2 #161877 EngineFix splits (no game):
vpad.cpp Exec -> ExecPress, ExecHeld, ExecStick, ExecPadSet, ExecTrigger, ExecKey, ExecMenu, ExecState (one per braced case);
tour.cpp Start -> TourConfig, TourHeadsOk, TourCallSitesOk, TourBlockSaves, TourHookImports, TourResume; frameoverlap.cpp
FoPresent -> FoTestStall, FoParamsStock, FoSyncTick, FoFillRec, FoWriteTail, FoSwitchHalves, FoSnapshotEnd.

    py -I tests/split_proof_161877.py [base-rev, default 0c83e1934 = rw/ef-split3-161810 before this split]

The check puts every helper body back in place of its call, undoing only the call glue: a case 'return H(c, r, n);' -> '{ body }';
'if (!H(..)) return;' -> body with 'return false;' -> 'return;' and the trailing 'return true;' dropped; TourBlockSaves'
'uint8_t* const t = H(..); if (!t) return;' -> body with 'return nullptr;' -> 'return;' and 'return t;' dropped;
'const int hooked = H();' -> body without 'return hooked;'; FoParamsStock 'if (H(..)) return;' -> '{ body }' with
'return true;' -> 'return;' and the trailing 'return false;' dropped; a braced block call -> '{ body }'; the rest -> body.
The rebuilt function's C token stream (comments and whitespace ignored) must be IDENTICAL to the base revision's. Then every
helper and each dispatcher gets one tamper and the same rebuild must DIFFER, so the check is real. Last, vpad.cpp, tour.cpp
and frameoverlap.cpp are compiled with build.bat's cl flags from base and split sources: warnings must be equal (line numbers
masked). Ends "ALL SPLIT PROOFS OK". MSVC: env N3_MSVC_SETUP, else the repo's tools\msvc\setup_x64.bat, else the pmsvc one.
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
REV = sys.argv[1] if len(sys.argv) > 1 else "0c83e1934"
REPO = EF.parents[1]
OUT = EF / "build" / "split161877"
FLAGS = "/nologo /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE"
TUS = ["vpad.cpp", "tour.cpp", "frameoverlap.cpp"]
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
    """REV's EF src + the shared headers the TUs reach under build/split161877/base"""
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


# ---- vpad Exec ----
VP_REL = "mod/Nioh3EngineFix/src/vpad.cpp"
VP_SIG = "int Exec(const char* line, char* r, size_t n) {"
EXEC = ["ExecPress", "ExecHeld", "ExecStick", "ExecPadSet", "ExecTrigger", "ExecKey", "ExecMenu"]  # + ExecState(r, n): no Cmd


def vp_rebuild(s):
    d = fn(s, VP_SIG)
    for h in EXEC:
        d = put(d, f"return {h}(c, r, n);", blk(s, f"int {h}(const Cmd& c, char* r, size_t n)"))
    d = put(d, "return ExecState(r, n);", blk(s, "int ExecState(char* r, size_t n)"))
    return d


# ---- tour Start ----
TOUR_REL = "mod/Nioh3EngineFix/src/tour.cpp"
TOUR_SIG = "void Start(const StartInfo& info) {"


def tour_rebuild(s):
    d = fn(s, TOUR_SIG)
    d = put(d, "if (!TourConfig(info)) return;", ret_body(s, "bool TourConfig(const StartInfo& info)", "return true;", "return false;", "return;"))
    d = put(d, "if (!TourHeadsOk()) return;", ret_body(s, "bool TourHeadsOk()", "return true;", "return false;", "return;"))
    d = put(d, "if (!TourCallSitesOk(tickTarget)) return;",
            ret_body(s, "bool TourCallSitesOk(uint64_t& tickTarget)", "return true;", "return false;", "return;"))
    d = put(d, "uint8_t* const t = TourBlockSaves(tickTarget);\n    if (!t) return;",
            ret_body(s, "uint8_t* TourBlockSaves(uint64_t tickTarget)", "return t;", "return nullptr;", "return;"))
    hb = body(s, "int TourHookImports()").rstrip()
    if not hb.endswith("return hooked;"):
        raise GlueError("TourHookImports")
    d = put(d, "const int hooked = TourHookImports();", hb[:-len("return hooked;")])
    d = put(d, "TourResume();", body(s, "void TourResume()"))
    return d


# ---- frameoverlap FoPresent ----
FO_REL = "mod/Nioh3EngineFix/src/frameoverlap.cpp"
FO_SIG = "void __fastcall FoPresent(uintptr_t dev, uintptr_t p2) {"


def fo_rebuild(s):
    d = fn(s, FO_SIG)
    d = put(d, "FoTestStall();", blk(s, "void FoTestStall()"))
    d = put(d, "if (FoParamsStock(dev, p2, pp)) return;",
            "{" + ret_body(s, "bool FoParamsStock(uintptr_t dev", "return false;", "return true;", "return;") + "}")
    d = put(d, "FoSyncTick(dev);", blk(s, "void FoSyncTick(uintptr_t dev)"))
    d = put(d, "FoFillRec(r, dev, pp, N, frameSlot);", body(s, "void FoFillRec(FrameRec& r"))
    d = put(d, "FoWriteTail(write, r);", blk(s, "void FoWriteTail(uintptr_t write, FrameRec& r)"))
    d = put(d, "FoSwitchHalves(dev, inLo, start, write2, gen);", body(s, "void FoSwitchHalves(uintptr_t dev"))
    d = put(d, "FoSnapshotEnd(dev, N);", body(s, "void FoSnapshotEnd(uintptr_t dev, uint64_t N)"))
    return d


GROUPS = [("vpad.cpp Exec", VP_REL, VP_SIG, vp_rebuild), ("tour.cpp Start", TOUR_REL, TOUR_SIG, tour_rebuild),
          ("frameoverlap.cpp FoPresent", FO_REL, FO_SIG, fo_rebuild)]

TAMPERS = [  # (group index, function holding it, old, new) on the split source; one per helper + one per dispatcher
    (0, "int ExecPress(", "g_comp.AddButtons(c.mask, c.ms)", "g_comp.AddButtons(c.mask, c.ms + 1)"),
    (0, "int ExecHeld(", "else if (c.op == Op::Release) g_comp.Release(c.mask);", "else if (c.op == Op::Release) g_comp.Hold(c.mask);"),
    (0, "int ExecStick(", "g_comp.SetStick(c.side, x, y);", "g_comp.SetStick(c.side, y, x);"),
    (0, "int ExecPadSet(", "g_comp.SetHeld(c.pad);", "g_comp.SetHeld(c.pad); g_comp.PadRound();"),
    (0, "int ExecTrigger(", "g_comp.AddTrigger(c.side, v, c.ms)", "g_comp.AddTrigger(c.side, v, c.ms + 1)"),
    (0, "int ExecKey(", "if (!last) return", "if (last) return"),
    (0, "int ExecMenu(", "c.op == Op::MenuSet, c.value", "c.op == Op::MenuGet, c.value"),
    (0, "int ExecState(", "mp == 0) ? 1 : 0", "mp == 0) ? 1 : 2"),
    (0, VP_SIG, "case Op::Stick: return ExecStick(c, r, n);", "case Op::Stick: return ExecTrigger(c, r, n);"),
    (1, "bool TourConfig(", "I(L\"TourPasses\", 1, 1, 10)", "I(L\"TourPasses\", 1, 1, 11)"),
    (1, "bool TourHeadsOk(", "if (hooked) TLOG(", "if (!hooked) TLOG("),
    (1, "bool TourCallSitesOk(", "!CallSiteOk(kSb3Site, kSbBackupCallee)", "!CallSiteOk(kSb2Site, kSbBackupCallee)"),
    (1, "uint8_t* TourBlockSaves(", "*g_blockOn = 0;", "*g_blockOn = 1;"),
    (1, "int TourHookImports(", "hooked += HookImport(\"MoveFileW\"", "hooked -= HookImport(\"MoveFileW\""),
    (1, "void TourResume(", "g_run.stage = -1;", "g_run.stage = 0;"),
    (1, TOUR_SIG, "if (!TourHeadsOk()) return;\n    uint64_t tickTarget = 0;", "uint64_t tickTarget = 0;\n    if (!TourHeadsOk()) return;"),
    (2, "void FoTestStall(", "m == 3 ? 8000 : 5600", "m == 3 ? 8000 : 5000"),
    (2, "bool FoParamsStock(", "++s_noAdvance;", "++s_stockOther;"),
    (2, "void FoSyncTick(", "F<uint32_t>(t + 8) = 0;", "F<uint32_t>(t + 8) = 1;"),
    (2, "void FoFillRec(", "r.fenceValid = 0;", "r.fenceValid = 1;"),
    (2, "void FoWriteTail(", "w[0] = 0x8F;", "w[0] = 0x90;"),
    (2, "void FoSwitchHalves(", "F<uint32_t>(dev + kSinceFlush) = 0;", "F<uint32_t>(dev + kSinceFlush) = 1;"),
    (2, "void FoSnapshotEnd(", "g_lastWasFO = true;", "g_lastWasFO = false;"),
    (2, FO_SIG, "FoFillRec(r, dev, pp, N, frameSlot);\n    FoWriteTail(write, r);", "FoWriteTail(write, r);\n    FoFillRec(r, dev, pp, N, frameSlot);"),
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


# #163151 recut: split 0c0e89805 changed /O2 code; once recut this proof is the recut check.
RECUT_SPLITS = ["0c0e89805"]
RECUT_PATHS = ['mod/Nioh3EngineFix/src/frameoverlap.cpp', 'mod/Nioh3EngineFix/src/tour.cpp', 'mod/Nioh3EngineFix/src/vpad.cpp']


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
