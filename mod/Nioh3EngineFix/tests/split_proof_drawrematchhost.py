r"""split_proof_drawrematchhost.py - offline proof for the cx-pc2 #161620 EngineFix split (no game):
menu/draw.h DrawRematchHost -> hostdraw:: Waiting, TitleStatus, Rows, TitleBar, Value, Body, Tail, Hints.

    py -I tests/split_proof_drawrematchhost.py [base-rev, default 8bc84e6b = rewrite/untangle before the split]

The check puts the helper bodies back in place of their calls (undoing only the call / parameter / return glue) and compares
the C token stream (comments and whitespace ignored) with the base revision's original function: IDENTICAL.
Then every helper gets one tamper (a changed constant or branch) and the same rebuild must DIFFER, so the check is real.
Last, the real TU (menu.cpp, which includes menu/draw.h) is compiled with build.bat's cl flags from base and split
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
OUT = EF / "build" / "split_drawrematchhost"
FLAGS = "/nologo /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE"
TUS = ["menu.cpp"]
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
    """REV's mod/Nioh3EngineFix/src + the mod/ headers menu.cpp includes, under OUT/base (headers resolve like the real build)"""
    d = OUT / "base"
    if d.exists():
        shutil.rmtree(d)
    tar = subprocess.run(["git", "archive", REV, "mod/Nioh3EngineFix/src", "mod/shared", "mod/settings",
                          "mod/menu_navigation.h", "mod/rematch_menu_bridge.h", "mod/Nioh3Training/src"], cwd=REPO, check=True,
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


def hbody(s, name):
    """body of hostdraw helper `name` (signature may span lines; templates allowed)"""
    a = s.index("namespace hostdraw {")
    i = s.index("\n" + name + "(", a) if ("\n" + name + "(") in s[a:] else -1
    import re as _re
    m = _re.compile(r"\n(?:void|uint32_t) " + name + r"\(").search(s, a)
    assert m, name
    return body(s, s[m.start() + 1:s.index("{", m.start())])


def rb_drawrematchhost(s):
    f = fn(s, "float DrawRematchHost(unsigned W, unsigned H) {")

    def put(call, text):
        nonlocal f
        assert f.count(call) == 1, call
        f = f.replace(call, text)

    put("hostdraw::Waiting(x, y0, width, line, pad, scale, a, tx);", hbody(s, "Waiting"))
    ts = hbody(s, "TitleStatus")
    assert ts.rstrip().endswith("return statusC;")
    put("uint32_t statusC = hostdraw::TitleStatus(title, status, first, kCols);", ts.rstrip()[:-len("return statusC;")])
    put("hostdraw::Rows(push, wrap, rightCols, lines, items, first, n, nItems, selFirst, selLast, keyText, toggleKey, kCols);",
        hbody(s, "Rows"))
    put("hostdraw::TitleBar(x, y0, width, h, titleH, tx, pad, line, cw, scale, a, title, status, statusC, statusOwnLine, tabHints, kCols);",
        hbody(s, "TitleBar"))
    bd = hbody(s, "Body")
    assert bd.count("hostdraw::Value(it, rx, ly, cw, line, scale, a);") == 1
    put("hostdraw::Body(lines, items, bodyN, firstV, shownV, bodyTop, rx, x, width, tx, pad, line, cw, scale, a);",
        bd.replace("hostdraw::Value(it, rx, ly, cw, line, scale, a);", hbody(s, "Value")))
    put("hostdraw::Tail(lines, bodyN, n, toastStart, y, x, width, tx, pad, line, cw, scale, a);", hbody(s, "Tail"))
    hn = hbody(s, "Hints")
    # Hints' one 'return;' was DrawRematchHost's early 'return scale;' (a tamper that drops it must DIFFER, not crash)
    put("hostdraw::Hints(y, x, y0, width, h, hintH, tx, pad, line, cw, scale, a, tabHints);", hn.replace("return;", "return scale;"))
    return f


CASES = [  # (file, original signature, rebuild, tampers: (old, new) on the split source)
    ("menu/draw.h", "float DrawRematchHost(unsigned W, unsigned H) {", rb_drawrematchhost, [
        ('"Waiting for the menu worker. Esc: back."', '"Waiting for the menu worker. Esc: close."'),            # Waiting
        ('else if (!strncmp(status, "active:", 7)) statusC = cYellow;', 'else if (!strncmp(status, "active:", 7)) statusC = cGreen;'),  # TitleStatus
        ("if (strlen(it.value) > (size_t)kCols - 8 && it.slider < 0) {", "if (strlen(it.value) > (size_t)kCols - 9 && it.slider < 0) {"),  # Rows
        ("const bool ownLine = rc && labelCols < 14;", "const bool ownLine = rc && labelCols < 15;"),                # Rows
        ("ms::Divider(x + scale, y0 + titleH, width - 2.f * scale, scale, a);", "ms::Divider(x + scale, y0 + titleH, width - 3.f * scale, scale, a);"),  # TitleBar
        ("if (!l.inl) ++v;", "if (l.inl) ++v;"),                                                                   # Body
        ("ms::Slider(rx - vw - cw * 11.f, ly, cw * 10.f, line, it.slider, scale, a);",
         "ms::Slider(rx - vw - cw * 12.f, ly, cw * 10.f, line, it.slider, scale, a);"),                           # Value
        ("if (i == toastStart) osd::DrawRect(", "if (i != toastStart) osd::DrawRect("),                             # Tail
        ("kPad, 5, cw, line, scale, a);", "kPad, 4, cw, line, scale, a);"),                                                   # Hints
        ("keys, k, cw, line, scale, a);\n        }\n        return;\n",
         "keys, k, cw, line, scale, a);\n        }\n        ;\n"),                                                # Hints glue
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
