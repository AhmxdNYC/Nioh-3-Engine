"""Builds and runs menu_link_test.cpp (common/menu_link.h, perf/rebar_notice.h) and checks that the features which moved to Core's
services do not call the menu or its notice box directly again. No game needed."""
import sys, pathlib; sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent)); import menu_src  # where the menu is
import pathlib, re, subprocess, sys
ROOT = pathlib.Path(__file__).resolve().parent.parent
REPO = ROOT.parent.parent
OUT = ROOT / "build" / "menulinktest"
OUT.mkdir(parents=True, exist_ok=True)
FWARP = sorted(p.relative_to(REPO).as_posix() for p in (REPO / "mod/perf").glob("fwarp*.*"))
for f in (*FWARP, "mod/perf/rebar.cpp", "mod/tools/reports/src/heartbeat.cpp"):
    code = re.sub(r"//[^\n]*", "", (REPO / f).read_text(encoding="utf-8"))
    bad = re.findall(r"\bmenu::\w+|\bosd::(?:ShowNotice|NoticeDone)\b|namespace menu\b|#include \"[^\"]*\bmenu\.h\"", code)
    if bad:
        sys.exit(f"FAIL: {f} calls the menu directly ({', '.join(sorted(set(bad)))}): use common/menu_link.h")
setup = REPO / "tools/msvc/setup_x64.bat"
src = ROOT / "tests/menu_link_test.cpp"
cl = f"cl /nologo /O2 /MT /EHsc /std:c++17 /W4 /WX /permissive- /DUNICODE /D_UNICODE /D_CRT_SECURE_NO_WARNINGS {menu_src.CL}"
batch = OUT / "build.cmd"
batch.write_text("@echo off\n" + (f'call "{setup}" >nul\nif errorlevel 1 exit /b 1\n' if setup.exists() else "") +
                 f'{cl} "{src}" /Fo"{OUT}\\test.obj" /Fe"{OUT}\\menu_link_test.exe" || exit /b 1\n'
                 f'{cl} /DFAKE_CORE /LD "{src}" /Fo"{OUT}\\core.obj" /Fe"{OUT}\\Core.dll" || exit /b 1\n')
r = subprocess.run(["cmd.exe", "/d", "/c", str(batch)], capture_output=True, text=True)
if r.returncode:
    sys.exit(r.stdout[-6000:] + r.stderr[-2000:] + "\nbuild failed")
r = subprocess.run([str(OUT / "menu_link_test.exe"), str(OUT / "Core.dll")], capture_output=True, text=True, timeout=60)
print(r.stdout.strip(), r.stderr.strip())
sys.exit(r.returncode)
