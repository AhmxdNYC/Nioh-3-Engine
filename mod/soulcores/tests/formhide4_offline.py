#!/usr/bin/env python3
"""Exercise mode 4 ownership/restore behavior in local buffers; never accesses the game.
Compiles the production FormHide=4 code from soulcores/forms.cpp: Fh4State, Fh4Set/Fh4Restore/Fh4ClampRoot, the seal keep/cap,
Fh4Apply, the parts/multiplier/shell-alpha hooks, FormHide4Install (+ guard helpers) and FormHide4Tick (+ its helpers). Everything else those call is a stub in
formhide4_stubs.hpp (neutral: no press queue, no steer/follow, no cold wait); follow-ground restore has its own test
(follow_ground_offline.py). Built with MSVC cl like the other BR offline tests (#181957: g++ is not on the fleet machines and
the old one-range slice had grown to 2,600 lines). Asserts stay live: /UNDEBUG. Warnings are errors (/W4 /WX)."""
from pathlib import Path
import sys as _sys; _sys.path.insert(0, str(Path(__file__).resolve().parent)); from sc_src import forms_src
import subprocess
import tempfile

here = Path(__file__).resolve().parent
source = forms_src('utf-8')


def cut(start, end, include_end=False):
    a = source.index(start)
    b = source.index(end, a)
    return source[a:b + (len(end) if include_end else 0)]


# rewrite: FormHide4Tick is split into helpers (Fh4OwnerTick, Fh4BeginGate, ...) between FccCoreTick and FormHide4Tick
_fcc = source.index("\n}\n", source.index("void FccCoreTick(double now) {")) + 3
parts = [
    '#include "' + (here.parent / "sc_game_rvas.h").as_posix() + '"\n',  # the cut code uses named RVAs (rewrite M10 P7)
    cut("struct Fh4State {", "Fh4State g_fh4;\n", True),
    cut("struct Fh4Perf {", "bool g_nativeExitPending = false;\n", True),
    cut("void Fh4KeepSeal() {", "// pc #56436 [Spirit] FastThrow"),
    source[_fcc:source.index("void FormHideDirectTick(", _fcc)],  # FormHide4Tick + its helpers
]
setup = Path("tools/msvc/setup_x64.bat")
with tempfile.TemporaryDirectory(prefix="formhide4-offline-") as tmp:
    root = Path(tmp)
    (root / "formhide4_extracted.cpp").write_text("\n".join(parts), encoding="utf-8")
    exe = root / "fixture.exe"
    cmd = (f'call "{setup}" >nul && cl /nologo /EHsc /std:c++17 /W4 /WX /UNDEBUG /I"{root}" /I"{here}" '
           f'/Fo"{root / "fixture.obj"}" /Fe"{exe}" "{here / "formhide4_fixture.cpp"}"')
    r = subprocess.run('cmd /s /c "' + cmd + '"', capture_output=True, text=True)
    print(r.stdout, end=""); print(r.stderr, end=""); r.check_returncode()
    subprocess.run([str(exe)], check=True, timeout=60)
    print("formhide4_offline: PASS")
