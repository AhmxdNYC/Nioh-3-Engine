r"""split_proof_buildoverlay.py - offline proof for the cx-pc2 #161620 EngineFix split (no game):
osd/fade.h BuildOverlay -> CounterLine, PopupLines, NoticeLines, PlacePadViz, PlaceInputHist.

    py -I tests/split_proof_buildoverlay.py [base-rev, default 8bc84e6b = rewrite/untangle before the split]

The check puts the helper bodies back in place of their calls (undoing only the call / parameter glue) and compares
the C token stream (comments and whitespace ignored) with the base revision's original function: IDENTICAL.
Then every helper gets one tamper (a changed constant or branch) and the same rebuild must DIFFER, so the check is real.
Last, the real TU (osd.cpp, which includes osd/fade.h) is compiled with build.bat's cl flags from base and split
sources: warnings must be equal (line numbers masked). Ends "ALL SPLIT PROOFS OK".
MSVC: N3_MSVC_SETUP, else the checkout's tools\msvc\setup_x64.bat, else C:\Users\User\pmsvc\msvc\setup_x64.bat.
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
REV = sys.argv[1] if len(sys.argv) > 1 else "8bc84e6b"
REPO = EF.parents[1]
OUT = EF / "build" / "split_buildoverlay"
FLAGS = "/nologo /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE"
TUS = ["osd.cpp"]
_setup = None
for _c in (os.environ.get("N3_MSVC_SETUP"), REPO / "tools" / "msvc" / "setup_x64.bat",
           r"C:\Users\User\pmsvc\msvc\setup_x64.bat", r"tools\msvc\setup_x64.bat"):
    if _c and Path(_c).exists():
        _setup = Path(_c)
        break
PRE = ('call "%s" >nul && ' % _setup) if _setup else ""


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
    """REV's mod/Nioh3EngineFix/src + mod/shared under OUT/base (headers resolve like the real build)"""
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


GLUE = [  # (call in BuildOverlay, helper signature, wrap) - wrap: the helper body was the call's if-block ("{}") or plain statements
    ("CounterLine(counter);", "static void CounterLine(Line& counter) {", True),
    ("PopupLines(pop, np, popAlpha, now);", "static void PopupLines(Line* pop, int& np, float& popAlpha, int64_t now) {", True),
    ("NoticeLines(note, nn, noteAlpha, now);", "static void NoticeLines(Line* note, int& nn, float& noteAlpha, int64_t now) {", False),
    ("PlacePadViz(W, H, k1080, margin, offX, offY, sc);",
     "static void PlacePadViz(UINT W, UINT H, float k1080, float margin, float offX, float offY, float sc) {", True),
    ("PlaceInputHist(W, H, k1080, margin, offX, offY, sc);",
     "static void PlaceInputHist(UINT W, UINT H, float k1080, float margin, float offX, float offY, float sc) {", True),
]


def rb_buildoverlay(s):
    bo = fn(s, "void BuildOverlay(UINT W, UINT H, int64_t now) {")
    for call, sig, wrap in GLUE:
        assert bo.count(call) == 1, call
        b = body(s, sig)
        bo = bo.replace(call, "{" + b + "}" if wrap else b)
    return bo


CASES = [  # (file, original signature, rebuild, tampers: (old, new) on the split source)
    ("osd/fade.h", "void BuildOverlay(UINT W, UINT H, int64_t now) {", rb_buildoverlay, [
        ('else counter.add(kGray, " | FG: off%s", tick);', 'else counter.add(kGray, " | FG: on%s", tick);'),
        ("static const int kTiers[3] = {30, 60, 120};", "static const int kTiers[3] = {30, 60, 144};"),
        ("InterlockedExchange(&g_noticeState, 3);", "InterlockedExchange(&g_noticeState, 2);"),
        ("g_padScale = 1.0f;  // sprites only", "g_padScale = 2.0f;  // sprites only"),
        ("const int before = g_n;", "const int before = g_n + 1;"),
        ("if (g_cfg.fpsCounter && !ovHide) CounterLine(counter);", "CounterLine(counter);"),
    ]),
]


def main():
    fails = 0
    for f, sig, rb, tampers in CASES:
        rel = "mod/Nioh3EngineFix/src/" + f
        base = tokens(fn(base_text(REV, rel).replace("\r\n", "\n"), sig))
        new_src = (EF / "src" / f).read_text(encoding="utf-8").replace("\r\n", "\n")
        got = tokens(rb(new_src))
        if got == base:
            print(f"{f} {sig[:-2]}: IDENTICAL ({len(base)} tokens) vs {REV}")
        else:
            i = next((k for k, (x, y) in enumerate(zip(base, got)) if x != y), min(len(base), len(got)))
            print(f"{f} {sig[:-2]}: DIFFER at token {i}\n  base: {' '.join(base[max(0, i - 8):i + 8])}\n  new : {' '.join(got[max(0, i - 8):i + 8])}")
            fails += 1
        for old, new in tampers:
            assert new_src.count(old) == 1, (f, old)
            caught = tokens(rb(new_src.replace(old, new))) != base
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


if __name__ == "__main__":
    _os = __import__("os"); _t = _os.path.dirname(_os.path.abspath(__file__))  # binding gate (#162364)
    sys.path.insert(0, _os.path.join(_t, "..", "..", "shared"))
    from split_bind import gated_exit  # noqa: E402
    gated_exit(main(), REV, ".", ["mod/Nioh3EngineFix/src"], cwd=_os.path.join(_t, "..", "..", ".."))
