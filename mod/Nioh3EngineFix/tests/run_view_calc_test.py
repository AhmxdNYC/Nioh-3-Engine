"""Offline build+run of view_calc_test.cpp (new menu look: pure rules + paint thread with a fake painter). No game needed."""
import sys, pathlib; sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent)); import menu_src  # where the menu is
import pathlib, subprocess, sys
ROOT = pathlib.Path(__file__).resolve().parent.parent
REPO = ROOT.parent.parent
OUT = ROOT / "build" / "menutest-view_calc"
OUT.mkdir(parents=True, exist_ok=True)
setup = next((p for p in (REPO / "tools/msvc/setup_x64.bat", pathlib.Path(r"D:/nioh3-wt/rc-187/tools/msvc/setup_x64.bat")) if p.exists()), None)
exe = OUT / "view_calc_test.exe"
batch = OUT / "view_calc_build.cmd"
batch.write_text('@echo off\n' + (f'call "{setup}" >nul\nif errorlevel 1 exit /b 1\n' if setup else '') +
    f'cl /nologo /O2 /MT /EHsc /std:c++17 {menu_src.CL} /W4 /WX /permissive- /DUNICODE /D_UNICODE /DNOMINMAX "{ROOT / "tests/view_calc_test.cpp"}" /Fo"{OUT}\\\\" /Fe"{exe}" /link kernel32.lib\nexit /b %errorlevel%\n')
r = subprocess.run(["cmd.exe", "/d", "/c", str(batch)], capture_output=True, text=True)
if r.returncode:
    print(r.stdout[-6000:], r.stderr[-2000:]); sys.exit("build failed")
r = subprocess.run([str(exe)], capture_output=True, text=True, timeout=60)
print(r.stdout.strip(), r.stderr.strip())
sys.exit(r.returncode)
