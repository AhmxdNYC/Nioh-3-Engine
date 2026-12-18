r"""split_proof_drawimpl.py - offline proof for the cx-pc2 #161620 EngineFix DrawImpl split (no game):
menu/draw.h DrawImpl -> DrawLsCover, DrawBossCover, FillBody (PutNavRows, PutToggleRows, PutVrsCamRows,
PutMeterSettingRows), ExplainMenuRows, ExplainSettingRows, AddTailNotes, AddTailStats, AddTailFooter, ScrollWindow,
DrawMenuRow.

    py -I tests/split_proof_drawimpl.py [base-rev, default 8bc84e6bb = rewrite/untangle before the split]

The check puts the helper bodies back in place of their calls (undoing only the call / parameter / return glue:
'continue;' <-> 'return true;', the split else-if chain's 'else return false; return true;', and DrawMenuRow's
'namespace ms = menu_style;' alias that DrawImpl declares once) and compares the C token stream (comments and
whitespace ignored) with the base revision's original DrawImpl: IDENTICAL. Then every helper gets one tamper (a changed
constant or branch) and the same rebuild must DIFFER, so the check is real. Last, menu.cpp (which #includes draw.h) is
compiled with build.bat's cl flags from base and split sources: warnings must be equal (line numbers masked).
Ends "ALL SPLIT PROOFS OK". MSVC: env N3_MSVC_SETUP, else the repo's tools\msvc\setup_x64.bat, else the pmsvc one.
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
REV = sys.argv[1] if len(sys.argv) > 1 else "8bc84e6bb"
REPO = EF.parents[1]
OUT = EF / "build" / "split161620"
FLAGS = "/nologo /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE"
TUS = ["menu.cpp"]
REL = "mod/Nioh3EngineFix/src/menu/draw.h"
SIG = "float DrawImpl(unsigned W, unsigned H) {"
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
    """REV's EF src + the shared headers menu.cpp reaches under build/split161620/base (headers resolve like the real build)"""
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


def rows(s, name):
    """a PutXxxRows helper as the original loop-body if-blocks: drop the trailing 'return false;', 'return true;' -> 'continue;'"""
    b = body(s, f"static bool {name}(").rstrip()
    assert b.endswith("return false;"), name
    return re.sub(r"\breturn true;", "continue;", b[:-len("return false;")])


def rebuild(s):
    fill = body(s, "static void FillBody(")
    for name in ("PutNavRows", "PutToggleRows", "PutVrsCamRows", "PutMeterSettingRows"):
        fill = put_one(fill, f"if ({name}(put, body, nb, selRow, id)) continue;", rows(s, name))
    ex_a = body(s, "static bool ExplainMenuRows(").rstrip()
    glue = "} else return false;\n    return true;"
    assert ex_a.endswith(glue)
    ex_a = ex_a[:-len(glue)] + "}"
    ex = ex_a + " else " + body(s, "static void ExplainSettingRows(")
    row = body(s, "static void DrawMenuRow(").lstrip()
    alias = "namespace ms = menu_style;"
    assert row.startswith(alias)
    row = row[len(alias):]
    d = fn(s, SIG)
    d = put_one(d, "return DrawLsCover(W, H);", "{" + body(s, "static float DrawLsCover(") + "}")
    d = put_one(d, "return DrawBossCover(W, H);", "{" + body(s, "static float DrawBossCover(") + "}")
    d = put_one(d, "FillBody(put, body, nb, selRow);", fill)
    d = put_one(d, "if (!ExplainMenuRows(what, effect)) ExplainSettingRows(what, effect);", ex)
    d = put_one(d, "AddTailNotes(addT, t, what, effect);", body(s, "static void AddTailNotes("))
    d = put_one(d, "AddTailStats(addT);", body(s, "static void AddTailStats("))
    d = put_one(d, "AddTailFooter(addT, t, holdNote, keyMode);", body(s, "static void AddTailFooter("))
    d = put_one(d, "ScrollWindow(nb, avail, selRow, first, shown, head);", body(s, "static void ScrollWindow("))
    d = put_one(d, "DrawMenuRow(rw, isHead, line, x0, y0, w, pad, lineH, cw, sc, fa, keyMode, valueStart);", row)
    return d


TAMPERS = [  # (helper, old, new) on the split source; one per helper
    ("DrawLsCover", "if(stage[0])osd::DrawText(x,y+64.0f,stage,0xFFBBBBBB,scale);", "if(!stage[0])osd::DrawText(x,y+64.0f,stage,0xFFBBBBBB,scale);"),
    ("DrawBossCover", '"Loading boss match"', '"Loading boss matc"'),
    ("PutNavRows", "if (id == kPatchLineFirst) lines = PatchLines();", "if (id != kPatchLineFirst) lines = PatchLines();"),
    ("PutToggleRows", "Now() - g_reverseConfirmAt <= 5000", "Now() - g_reverseConfirmAt < 5000"),
    ("PutVrsCamRows", "g_camDist > 0.f", "g_camDist >= 0.f"),
    ("PutMeterSettingRows", 'v ? "< Ring >" : "< Row >"', 'v ? "< Row >" : "< Ring >"'),
    ("FillBody", "if (prev == pending) pending = nullptr;", "if (prev != pending) pending = nullptr;"),
    ("ExplainMenuRows", "Now()-g_saveConfirmAt<5000", "Now()-g_saveConfirmAt<5001"),
    ("ExplainSettingRows", "if (g_sel == kVrsRowFirst + vrsmenu::kRowWide) {", "if (g_sel == kVrsRowFirst + vrsmenu::kRowSkip) {"),
    ("AddTailNotes", "nextEnum = t + 2000;", "nextEnum = t + 2001;"),
    ("AddTailStats", "if (r.fpcPct >= 0)", "if (r.fpcPct > 0)"),
    ("AddTailFooter", "t - g_saveShownAt < 4000", "t - g_saveShownAt < 3000"),
    ("ScrollWindow", "if (row + 2 > scroll + shown)", "if (row + 1 > scroll + shown)"),
    ("DrawMenuRow", "if (tl < sizeof tok)", "if (tl <= sizeof tok)"),
]


def main():
    fails = 0
    base = tokens(fn(base_text(REV, REL).replace("\r\n", "\n"), SIG))
    new_src = (EF / "src" / "menu" / "draw.h").read_text(encoding="utf-8").replace("\r\n", "\n")
    got = tokens(rebuild(new_src))
    if got == base:
        print(f"menu/draw.h DrawImpl: IDENTICAL ({len(base)} tokens) vs {REV}")
    else:
        i = next((k for k, (x, y) in enumerate(zip(base, got)) if x != y), min(len(base), len(got)))
        print(f"menu/draw.h DrawImpl: DIFFER at token {i} (base {len(base)}, rebuilt {len(got)})\n"
              f"  base: {' '.join(base[max(0, i - 8):i + 8])}\n  new : {' '.join(got[max(0, i - 8):i + 8])}")
        fails += 1
    caught_n = 0
    for helper, old, new in TAMPERS:
        assert new_src.count(old) == 1, (helper, old)
        assert old in fn(new_src, f"{helper}("), (helper, old)
        caught = tokens(rebuild(new_src.replace(old, new))) != base
        caught_n += caught
        print(f"  tamper {helper}: {old[:50]!r}: {'CAUGHT' if caught else 'MISSED'}")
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


if __name__ == "__main__":
    _os = __import__("os"); _t = _os.path.dirname(_os.path.abspath(__file__))  # binding gate (#162364)
    sys.path.insert(0, _os.path.join(_t, "..", "..", "shared"))
    from split_bind import gated_exit  # noqa: E402
    gated_exit(main(), REV, ".", ["mod/Nioh3EngineFix/src"], cwd=_os.path.join(_t, "..", "..", ".."))
