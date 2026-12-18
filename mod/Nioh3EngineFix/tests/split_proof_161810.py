r"""split_proof_161810.py - offline proof for the cx-pc2 #161810 EngineFix splits (no game):
frameoverlap.cpp Start -> FoReadTuning, FoResolveEngine, FoVerifyCode, FoAllocRelays, FoBuildSitePatches, FoAddNotFreedPatch,
FoAddPtrPatches, FoFinishStart; tour.cpp Tick -> one helper per state (TickWaitArm .. TickDwell); menu/pad_feed.h PadFeed ->
PadObserve, PadCover, PadTapGesture, PadHoldGesture, PadMaskLease, PadGameMenuAssist, PadBlank.

    py -I tests/split_proof_161810.py [base-rev, default 221fa2a06 = rw/ef-explainrows-161747 before this split]

The check puts every helper body back in place of its call, undoing only the call glue: 'if (!H(..)) return;' with a
helper that ends 'return true;' and fails with 'return false;' -> its body with 'return false;' -> 'return;'; a state
helper call 'H(..); return;' that came from a braced case -> '{ body return; }'; a lease / game-menu block -> '{ body }'.
The rebuilt function's C token stream (comments and whitespace ignored) must be IDENTICAL to the base revision's. Then every
helper and each dispatcher gets one tamper and the same rebuild must DIFFER, so the check is real. Last, frameoverlap.cpp,
tour.cpp and menu.cpp (which #includes menu/pad_feed.h) are compiled with build.bat's cl flags from base and split sources:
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
REV = sys.argv[1] if len(sys.argv) > 1 else "221fa2a06"
REPO = EF.parents[1]
OUT = EF / "build" / "split161810"
FLAGS = "/nologo /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE"
TUS = ["frameoverlap.cpp", "tour.cpp", "menu.cpp"]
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
    """REV's EF src + the shared headers the TUs reach under build/split161810/base"""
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


# ---- frameoverlap Start ----
FO_REL = "mod/Nioh3EngineFix/src/frameoverlap.cpp"
FO_SIG = "void Start(const StartInfo& info) {"


def fo_rebuild(s):
    d = fn(s, FO_SIG)
    d = put(d, "FoReadTuning(info);", body(s, "void FoReadTuning(const StartInfo& info)"))
    d = put(d, "FoResolveEngine(b);", body(s, "void FoResolveEngine(uintptr_t b)"))
    d = put(d, "FoVerifyCode(b, sites, ok);", body(s, "void FoVerifyCode(uintptr_t b"))
    d = put(d, "if (!FoAllocRelays(b)) return;", bool_body(s, "bool FoAllocRelays(uintptr_t b)"))
    d = put(d, "if (!FoBuildSitePatches(b, sites)) return;", bool_body(s, "bool FoBuildSitePatches(uintptr_t b"))
    d = put(d, "FoAddNotFreedPatch(b);", "{" + body(s, "void FoAddNotFreedPatch(uintptr_t b)") + "}")
    d = put(d, "FoAddPtrPatches(b, tab, vt, kPPRva);", body(s, "void FoAddPtrPatches(uintptr_t b"))
    d = put(d, "FoFinishStart(key);", body(s, "void FoFinishStart(int key)"))
    return d


# ---- tour Tick ----
TOUR_REL = "mod/Nioh3EngineFix/src/tour.cpp"
TOUR_SIG = "void Tick() {"
STATES = [  # (state, helper, call args, braced case in the original)
    ("WaitArm", "TickWaitArm", "r, now", False), ("NextStage", "TickNextStage", "r", False),
    ("Loading", "TickLoading", "r, inState", True), ("Settle", "TickSettle", "r, now, inState", False),
    ("NextPoint", "TickNextPoint", "r, now", False), ("Warping", "TickWarping", "r, now, inState", True),
    ("WarpSettle", "TickWarpSettle", "r, now, inState", False), ("Dwell", "TickDwell", "r, now", True),
]


def tour_rebuild(s):
    d = fn(s, TOUR_SIG)
    for st, h, args, braced in STATES:
        b = body(s, f"void {h}(")
        call = f"case St::{st}:\n            {h}({args});\n            return;"
        new = f"case St::{st}: {{{b} return; }}" if braced else f"case St::{st}: {b} return;"
        d = put(d, call, new)
    return d


# ---- PadFeed ----
PAD_REL = "mod/Nioh3EngineFix/src/menu/pad_feed.h"
PAD_SIG = "void PadFeed(DWORD idx, XINPUT_STATE* st, bool own) {"


def pad_rebuild(s):
    d = fn(s, PAD_SIG)
    d = put(d, "PadObserve(idx, st, g, own, t);", body(s, "void PadObserve("))
    d = put(d, "PadCover(st, g, own, t, pressed);", body(s, "void PadCover("))
    d = put(d, "PadTapGesture(s, g, own, t, raw, prev, hm, alive, tapModified);", body(s, "void PadTapGesture("))
    d = put(d, "PadHoldGesture(s, t, raw, pressed, hm, alive);", body(s, "void PadHoldGesture("))
    d = put(d, "PadMaskLease(st, g, s, t, dbgBlock);", "{" + body(s, "void PadMaskLease(") + "}")
    d = put(d, "PadGameMenuAssist(idx, st, g, s, raw, t, alive, dbgBlock);", "{" + body(s, "void PadGameMenuAssist(") + "}")
    d = put(d, "PadBlank(st, g, s, raw, dbgBlock);", body(s, "void PadBlank("))
    return d


GROUPS = [("frameoverlap.cpp Start", FO_REL, FO_SIG, fo_rebuild), ("tour.cpp Tick", TOUR_REL, TOUR_SIG, tour_rebuild),
          ("menu/pad_feed.h PadFeed", PAD_REL, PAD_SIG, pad_rebuild)]

TAMPERS = [  # (group index, function holding it, old, new) on the split source; one per helper + one per dispatcher
    (0, "void FoReadTuning(", "L\"FO_Pct\", 25,", "L\"FO_Pct\", 30,"),
    (0, "void FoResolveEngine(", "fn(0x126984)", "fn(0x126985)"),
    (0, "void FoVerifyCode(", "memcmp(at - 10, k, sizeof k)", "memcmp(at - 9, k, sizeof k)"),
    (0, "bool FoAllocRelays(", "g_relays + 2048, &g_prevGen8", "g_relays + 2056, &g_prevGen8"),
    (0, "bool FoBuildSitePatches(", "pt.neu[0] = 0x90;", "pt.neu[0] = 0xCC;"),
    (0, "void FoAddNotFreedPatch(", "pt.n = 12;", "pt.n = 13;"),
    (0, "void FoAddPtrPatches(", "(uintptr_t)&FoNode", "(uintptr_t)&FoPresent"),
    (0, "void FoFinishStart(", "if (key == 1) {", "if (key == 2) {"),
    (0, FO_SIG, "if (!FoAllocRelays(b)) return;\n    if (!FoBuildSitePatches(b, sites)) return;",
     "if (!FoBuildSitePatches(b, sites)) return;\n    if (!FoAllocRelays(b)) return;"),
    (1, "void TickWaitArm(", "r.tArmOk = 0;", "r.tArmOk = 1;"),
    (1, "void TickNextStage(", "r.pt = 0;", "r.pt = -1;"),
    (1, "void TickLoading(", "inState > 20 && QueueEmpty()", "inState > 30 && QueueEmpty()"),
    (1, "void TickSettle(", "r.loadS = (double)(r.tState - r.tReq)", "r.loadS = (double)(r.tState - r.tArmOk)"),
    (1, "void TickNextPoint(", "if (r.pt == 0) {", "if (r.pt <= 0) {"),
    (1, "void TickWarping(", "!r.sawWarp && inState > 5", "!r.sawWarp && inState > 6"),
    (1, "void TickWarpSettle(", "if (inState < 1.0) return;", "if (inState < 2.0) return;"),
    (1, "void TickDwell(", "r.interrupted = true;", "r.interrupted = false;"),
    (1, TOUR_SIG, "            TickWarping(r, now, inState);", "            TickWarpSettle(r, now, inState);"),
    (2, "void PadObserve(", "inputlog::ObservePad((int)idx", "inputlog::ObservePad((int)idx + 1"),
    (2, "void PadCover(", "st->dwPacketNumber+=0x40000000u;", "st->dwPacketNumber+=0x20000000u;"),
    (2, "void PadTapGesture(", "if (s.nTaps >= 3) {", "if (s.nTaps >= 2) {"),
    (2, "void PadHoldGesture(", "if (s.holdStart && !s.holdFired) g_holdSince = 0;", "if (s.holdStart) g_holdSince = 0;"),
    (2, "void PadMaskLease(", "dbgBlock |= paddebug::kMaskLease;", "dbgBlock |= paddebug::kLatch;"),
    (2, "void PadGameMenuAssist(", "g.sThumbLX = 0; g.sThumbLY = 0;", "g.sThumbLX = 0;"),
    (2, "void PadBlank(", "if (g_open && !s.latch)", "if (g_open)"),
    (2, PAD_SIG, "PadHoldGesture(s, t, raw, pressed, hm, alive);", "PadHoldGesture(s, t, raw, live, hm, alive);"),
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


# #163151 recut: split 0c83e1934 changed /O2 code; once recut this proof is the recut check.
RECUT_SPLITS = ["0c83e1934"]
RECUT_PATHS = ['mod/Nioh3EngineFix/src/frameoverlap.cpp', 'mod/Nioh3EngineFix/src/menu/pad_feed.h', 'mod/Nioh3EngineFix/src/tour.cpp']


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
