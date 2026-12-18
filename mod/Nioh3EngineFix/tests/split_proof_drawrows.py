r"""split_proof_drawrows.py - offline proof for the cx-pc2 #161704 EngineFix menu/draw.h splits (no game):
hostui::Parse -> ParseSection, CutHints, ParseTabbed, ParseMoveSwitch, ParseLabelValue, SetSlider;
PutToggleRows -> PutAppRows, PutPsRows, PutPrefRows; PutMeterSettingRows -> PutMeterLookRows, PutMeterSwitchRows,
PutConfigRows (the two Put*Rows stay as 3-call dispatchers, so FillBody is unchanged).

    py -I tests/split_proof_drawrows.py [base-rev, default f79d852b7 = rw/ef-drawimpl-161620 before this split]

Stacked on rw/ef-drawimpl-161620: split_proof_drawimpl.py proves DrawImpl at f79d852b; this proves the three functions
here against that revision. The check puts the helper bodies back in place of their calls (undoing only the call
glue: 'if (Helper(...)) return true;' / 'return Helper(...);' over the helpers' trailing 'return false;', and the
'Helper(...); return;' early exits in Parse) and compares the C token stream (comments and whitespace ignored) with
the base revision's original functions: IDENTICAL. Then every helper gets one tamper and the same rebuild must DIFFER.
Last, menu.cpp (which #includes draw.h) is compiled with build.bat's cl flags from base and split sources: warnings
must be equal (line numbers masked). Ends "ALL SPLIT PROOFS OK".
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
REV = sys.argv[1] if len(sys.argv) > 1 else "f79d852b7"
REPO = EF.parents[1]
OUT = EF / "build" / "split161704"
FLAGS = "/nologo /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE"
TUS = ["menu.cpp"]
REL = "mod/Nioh3EngineFix/src/menu/draw.h"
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
    """REV's EF src + the shared headers menu.cpp reaches under build/split161704/base (headers resolve like the real build)"""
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


ROWSIG = "(P& put, Row (&body)[128], int& nb, int& selRow, const int id)"
ARGS = "(put, body, nb, selRow, id)"


def chain(s, name, helpers):
    """dispatcher name -> its helpers' if-blocks in order (each helper body minus its trailing 'return false;')"""
    d = fn(s, f"static bool {name}{ROWSIG} {{")
    for k, h in enumerate(helpers):
        b = body(s, f"static bool {h}{ROWSIG} {{").rstrip()
        if k + 1 < len(helpers):
            assert b.endswith("return false;"), h
            d = put_one(d, f"if ({h}{ARGS}) return true;", b[:-len("return false;")])
        else:
            d = put_one(d, f"return {h}{ARGS};", b)
    return d


PARSE = "void Parse(const char* text, uint32_t color, bool sel, Item& o) {"


def parse(s):
    d = fn(s, PARSE)
    for call, sig in (("ParseSection(text, o);", "static void ParseSection("), ("CutHints(b, o);", "static void CutHints("),
                      ("ParseTabbed(b, tab, o);", "static void ParseTabbed("), ("ParseMoveSwitch(b, o);", "static void ParseMoveSwitch("),
                      ("ParseLabelValue(b, o);", "static void ParseLabelValue("), ("SetSlider(o);", "static void SetSlider(")):
        d = put_one(d, call, body(s, sig))
    return d


TOGGLE = ["PutAppRows", "PutPsRows", "PutPrefRows"]
METER = ["PutMeterLookRows", "PutMeterSwitchRows", "PutConfigRows"]
FUNCS = [  # (name, base signature, rebuild from split source)
    ("hostui::Parse", PARSE, parse),
    ("PutToggleRows", f"static bool PutToggleRows{ROWSIG} {{", lambda s: chain(s, "PutToggleRows", TOGGLE)),
    ("PutMeterSettingRows", f"static bool PutMeterSettingRows{ROWSIG} {{", lambda s: chain(s, "PutMeterSettingRows", METER)),
]

TAMPERS = [  # (helper, old, new) on the split source; one per helper
    ("ParseSection", 'strcmp(o.label + n - 3, " --")', 'strcmp(o.label + n - 3, "--")'),
    ("CutHints", 'Cut(b, "   B / Esc / Backspace");', 'Cut(b, "  B / Esc / Backspace");'),
    ("ParseTabbed", '"%s", tab + 1);', '"%s", tab);'),
    ("ParseMoveSwitch", "k < 7) st[k++]", "k < 6) st[k++]"),
    ("ParseLabelValue", "if (o.note[0] == '-' && o.note[1] == ' ')", "if (o.note[0] == '-' || o.note[1] == ' ')"),
    ("SetSlider", '{"Repeat delay", 0.f, 10.f}', '{"Repeat delay", 0.f, 11.f}'),
    ("PutAppRows", "Now() - g_reverseConfirmAt <= 5000", "Now() - g_reverseConfirmAt < 5000"),
    ("PutPsRows", 'st == 2 ? "MIXED"', 'st == 1 ? "MIXED"'),
    ("PutPrefRows", "gpuopt::VrsSupport() >= 0", "gpuopt::VrsSupport() > 0"),
    ("PutMeterLookRows", 'v ? "< Ring >" : "< Row >"', 'v ? "< Row >" : "< Ring >"'),
    ("PutMeterSwitchRows", "const int v = KiWindowGet();", "const int v = FrameMeterGet();"),
    ("PutConfigRows", '"%.48s", setting_ui::Shown', '"%.47s", setting_ui::Shown'),
]


def compare(name, base, got):
    if got == base:
        print(f"menu/draw.h {name}: IDENTICAL ({len(base)} tokens) vs {REV}")
        return 0
    i = next((k for k, (x, y) in enumerate(zip(base, got)) if x != y), min(len(base), len(got)))
    print(f"menu/draw.h {name}: DIFFER at token {i} (base {len(base)}, rebuilt {len(got)})\n"
          f"  base: {' '.join(base[max(0, i - 8):i + 8])}\n  new : {' '.join(got[max(0, i - 8):i + 8])}")
    return 1


def main():
    fails = 0
    old_src = base_text(REV, REL).replace("\r\n", "\n")
    new_src = (EF / "src" / "menu" / "draw.h").read_text(encoding="utf-8").replace("\r\n", "\n")
    base = {n: tokens(fn(old_src, sig)) for n, sig, _ in FUNCS}
    for n, sig, rb in FUNCS:
        fails += compare(n, base[n], tokens(rb(new_src)))
    caught_n = 0
    for helper, old, new in TAMPERS:
        assert new_src.count(old) == 1, (helper, old)
        assert old in fn(new_src, f"{helper}("), (helper, old)
        t = new_src.replace(old, new)
        caught = any(tokens(rb(t)) != base[n] for n, sig, rb in FUNCS)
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
