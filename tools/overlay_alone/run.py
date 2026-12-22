r"""run.py - the overlay needs no Engine Fix and no menu: neither their source files nor what they publish.

    py -I tools/overlay_alone/run.py

1. Every file of mod/overlay includes only mod/overlay, mod/shared, mod/common and Core's API (core_api.h).
2. Copies only those (and the Present tool, whose fake game drives it) to an empty folder, compiles every overlay header by itself and
   builds and runs overlay_alone_test.cpp there. A file that is reached some other way is not there, so the build fails.
"""
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
FREE = ("mod/overlay/", "mod/shared/", "mod/common/")
CORE = "mod/n3engine/src/core_api.h"
# parts of osd.cpp / padviz.h, or data for one of them: they are compiled there
PART = re.compile(r"^(osd/(?!missing_tool)|inputhist_dpad|osd_font|osd_shaders|padviz_atlas|patchnotes_gen)")
INC = re.compile(r'^[ \t]*#[ \t]*include[ \t]+"([^"]+)"', re.M)


def outside() -> list:
    bad = []
    for f in sorted((ROOT / "mod/overlay").rglob("*")):
        if f.suffix not in (".h", ".cpp", ".inc"):
            continue
        for name in INC.findall(f.read_text(encoding="utf-8", errors="replace")):
            at = next((p for p in (f.parent / name, ROOT / "mod/overlay" / name) if p.is_file()), None)
            to = at.resolve().relative_to(ROOT).as_posix() if at else f"{name} (not found)"
            if to != CORE and not to.startswith(FREE):
                bad.append(f"{f.relative_to(ROOT).as_posix()} includes {to}")
    return bad


def main() -> int:
    bad = outside()
    for b in bad:
        print("FAIL", b)
    if bad:
        return 1
    setup = ROOT / "tools/msvc/setup_x64.bat"
    pre = f'call "{setup}" >nul && ' if setup.exists() else ""
    with tempfile.TemporaryDirectory(prefix="overlay_alone_") as t:
        top = Path(t)
        for d in ("mod/overlay", "mod/shared", "mod/common", "mod/tools/present"):
            shutil.copytree(ROOT / d, top / d, ignore=shutil.ignore_patterns("build", "*.pdb", "*.obj"))
        for f in (CORE, "tools/present_golden/tool_tu.c", "tools/overlay_alone/overlay_alone_test.cpp"):
            (top / f).parent.mkdir(parents=True, exist_ok=True)
            shutil.copy2(ROOT / f, top / f)
        ov = top / "mod/overlay"
        heads = [h for h in sorted(p.relative_to(ov).as_posix() for p in ov.rglob("*.h")) if not PART.match(h)]
        for i, h in enumerate(heads):
            (top / f"tools/overlay_alone/head_{i}.cpp").write_text(f'#define NOMINMAX\n#include <windows.h>\n#include "../../mod/overlay/{h}"\n', encoding="utf-8")
        flags = "/nologo /EHa /std:c++17 /W3 /wd4005 /D_CRT_SECURE_NO_WARNINGS /DUNICODE /D_UNICODE"
        steps = [f"cl {flags} /c /Fo.\\ tools\\overlay_alone\\head_*.cpp",
                 'cl /nologo /c /TC /std:c11 /O1 /W3 /Fotool_tu.obj tools\\present_golden\\tool_tu.c',
                 f"cl {flags} /O1 /Fealone.exe tools\\overlay_alone\\overlay_alone_test.cpp tool_tu.obj user32.lib gdi32.lib"]
        r = subprocess.run('cmd /s /c "' + pre + " && ".join(steps) + '"', capture_output=True, text=True, errors="replace", cwd=t)
        if r.returncode:
            print(r.stdout[-5000:], r.stderr[-2000:])
            print("FAIL overlay_alone: the overlay does not build without Engine Fix's source")
            return 1
        r = subprocess.run([str(top / "alone.exe")], capture_output=True, text=True, timeout=120, cwd=t)
        print(r.stdout.strip())
        if r.returncode:
            print(f"FAIL overlay_alone: exit code {r.returncode:#x}")
            return 1
    print(f"overlay_alone: OK, {len(heads)} headers and the overlay build and run without Engine Fix")
    return 0


if __name__ == "__main__":
    sys.exit(main())
