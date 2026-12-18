r"""split_proof_161764.py - offline proof for the cx-pc2 #161764 EngineFix splits (no game):
menu/actions.h ApplyConfigValue -> ApplyOverlayLive, ApplyMenuLive (+ ApplyMenuLiveHud, the tail of its else-if
chain), ApplyTuningLive; osd/latency.h OnPresent -> SwitchSwapchain, PickQueue, TickFrameClocks; savelib.cpp Bootstrap
-> BootstrapExisting, ReadPicks, WriteSlots.

    py -I tests/split_proof_161764.py [base-rev, default 2c4340c33 = rewrite/untangle before the split]

The check puts the helper bodies back in place of their calls (undoing only the call glue: SwitchSwapchain/PickQueue
'return false;' <-> 'return;' with their trailing 'return true;' dropped, ApplyMenuLive's '} else ApplyMenuLiveHud(d, v);'
<-> '} else if ...') and compares the C token stream (comments and whitespace ignored) with the base revision's original
function: IDENTICAL. Then every helper gets one tamper and the same rebuild must DIFFER, so the check is real. Last, the
TUs that compile the three files (menu.cpp, osd.cpp, savelib.cpp) are compiled with build.bat's cl flags from base and
split sources: warnings must be equal (line numbers masked). Ends "ALL SPLIT PROOFS OK".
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
REV = sys.argv[1] if len(sys.argv) > 1 else "2c4340c33"
REPO = EF.parents[1]
OUT = EF / "build" / "split161764"
FLAGS = "/nologo /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE"
TUS = ["menu.cpp", "osd.cpp", "savelib.cpp"]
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
    """REV's EF src + the shared headers menu.cpp reaches under build/split161764/base (headers resolve like the real build)"""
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
    """Statements of a function (between its outer braces)."""
    f = fn(text, sig)
    return f[f.index("{") + 1:f.rindex("}")]


def put_one(text, old, new):
    assert text.count(old) == 1, old
    return text.replace(old, new)


def unbool(b):
    """a bool early-exit helper's body as the original statements: drop the trailing 'return true;', 'return false;' -> 'return;'"""
    b = b.rstrip()
    assert b.endswith("return true;")
    return b[:-len("return true;")].replace("return false;", "return;")


def rb_apply(s):
    d = fn(s, "void ApplyConfigValue(int index) {")
    menu = put_one(body(s, "static void ApplyMenuLive("), "ApplyMenuLiveHud(d, v);", body(s, "static void ApplyMenuLiveHud("))
    d = put_one(d, "ApplyOverlayLive(d, v);", body(s, "static void ApplyOverlayLive("))
    d = put_one(d, "ApplyMenuLive(d, v);", menu)
    return put_one(d, "ApplyTuningLive(d, v);", body(s, "static void ApplyTuningLive("))


def rb_present(s):
    d = fn(s, "void OnPresent(IDXGISwapChain* sc, cover_present::Ticket* cover) {")
    d = put_one(d, "if (!SwitchSwapchain(sc, now)) return;", unbool(body(s, "static bool SwitchSwapchain(")))
    d = put_one(d, "if (!PickQueue(sc, q)) return;", unbool(body(s, "static bool PickQueue(")))
    return put_one(d, "TickFrameClocks(now);", body(s, "static void TickFrameClocks("))


def rb_boot(s):
    d = fn(s, "bool Bootstrap(const std::wstring& sandbox, const std::wstring& saveRoot) {")
    d = put_one(d, "BootstrapExisting(root);", body(s, "static void BootstrapExisting("))
    d = put_one(d, "ReadPicks(profiles, snap, account, picks, meta);", body(s, "static void ReadPicks("))
    return put_one(d, "WriteSlots(picks, stage, snap, accountW, account, stageLib, names);", body(s, "static void WriteSlots("))


FUNCS = [  # (file under src, function, base signature, rebuild from split source)
    ("menu/actions.h", "ApplyConfigValue", "void ApplyConfigValue(int index) {", rb_apply),
    ("osd/latency.h", "OnPresent", "void OnPresent(IDXGISwapChain* sc, cover_present::Ticket* cover) {", rb_present),
    ("savelib.cpp", "Bootstrap", "bool Bootstrap(const std::wstring& sandbox, const std::wstring& saveRoot) {", rb_boot),
]

TAMPERS = [  # (file, helper, old, new) on the split source; one per helper
    ("menu/actions.h", "ApplyOverlayLive", "o.popup = atoi(v.c_str());", "o.popup = atoi(v.c_str()) + 1;"),
    ("menu/actions.h", "ApplyMenuLive", "* 100.0), 50, 400)", "* 100.0), 50, 401)"),
    ("menu/actions.h", "ApplyMenuLiveHud", '!strcmp(d.key, "GameMenuRepeat")', '!strcmp(d.key, "GameMenuRepeaT")'),
    ("menu/actions.h", "ApplyTuningLive", 'v == "2"', 'v == "1"'),
    ("osd/latency.h", "SwitchSwapchain", "++g_queueWaits < 600", "++g_queueWaits < 601"),
    ("osd/latency.h", "PickQueue", "} else if (!g_anyThreadQueue && t_lastDirectQ) {", "} else if (!g_anyThreadQueue || t_lastDirectQ) {"),
    ("osd/latency.h", "TickFrameClocks", "tilestats::OnFrame();", "tilestats::OnFrame(); tilestats::OnFrame();"),
    ("savelib.cpp", "BootstrapExisting", 'Fail("Incomplete library")', 'Fail("Incomplete librarY")'),
    ("savelib.cpp", "ReadPicks", '"savedAt", pk.savedAt', '"savedat", pk.savedAt'),
    ("savelib.cpp", "WriteSlots", "stageLib.Verify(name);", "stageLib.Verify(name + \"\");"),
]


def compare(name, base, got):
    if got == base:
        print(f"{name}: IDENTICAL ({len(base)} tokens) vs {REV}")
        return 0
    i = next((k for k, (x, y) in enumerate(zip(base, got)) if x != y), min(len(base), len(got)))
    print(f"{name}: DIFFER at token {i} (base {len(base)}, rebuilt {len(got)})" + chr(10) +
          f"  base: {' '.join(base[max(0, i - 8):i + 8])}" + chr(10) + f"  new : {' '.join(got[max(0, i - 8):i + 8])}")
    return 1


def main():
    fails = 0
    CRLF, LF = chr(13) + chr(10), chr(10)
    old = {f: base_text(REV, "mod/Nioh3EngineFix/src/" + f).replace(CRLF, LF) for f, *_ in FUNCS}
    new = {f: (EF / "src" / f).read_text(encoding="utf-8").replace(CRLF, LF) for f, *_ in FUNCS}
    base = {n: tokens(fn(old[f], sig)) for f, n, sig, _ in FUNCS}
    for f, n, sig, rb in FUNCS:
        fails += compare(f"{f} {n}", base[n], tokens(rb(new[f])))
    caught_n = 0
    for f, helper, o, t in TAMPERS:
        s = new[f]
        assert s.count(o) == 1, (helper, o)
        assert o in fn(s, f" {helper}("), (helper, o)
        n, rb = next((n, rb) for ff, n, sig, rb in FUNCS if ff == f)
        caught = tokens(rb(s.replace(o, t))) != base[n]
        caught_n += caught
        print(f"  tamper {helper}: {o[:50]!r}: {'CAUGHT' if caught else 'MISSED'}")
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


# #163151 recut: split 287eb39a1 changed /O2 code; once recut this proof is the recut check.
RECUT_SPLITS = ["287eb39a1"]
RECUT_PATHS = ['mod/Nioh3EngineFix/src/menu/actions.h', 'mod/Nioh3EngineFix/src/osd/latency.h', 'mod/Nioh3EngineFix/src/savelib.cpp']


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
