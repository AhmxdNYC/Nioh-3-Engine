"""Offline build+run of menu_anybuild_test.cpp (#anybuild: the menu's own address check on the real menu code: Frame Gen rows, FreezeGame, pause detection, prompt sample). No game needed."""
import sys, pathlib; sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent)); import menu_src  # where the menu is
import pathlib, shutil, subprocess, sys
ROOT = pathlib.Path(__file__).resolve().parent.parent
REPO = ROOT.parent.parent
OUT = ROOT / "build" / "menutest-menu_anybuild"  # own folder: parallel runs shared menutest and broke each other's build (#165770)
OUT.mkdir(parents=True, exist_ok=True)
setup = None if shutil.which("cl") else next(  # cl already on PATH (a Developer prompt / pmsvc): use it as is
    (p for p in (REPO / "tools/msvc/setup_x64.bat", pathlib.Path(r"D:/nioh3-wt/rc-187/tools/msvc/setup_x64.bat")) if p.exists()), None)
src = ROOT / "tests/menu_anybuild_test.cpp"
exe = OUT / "menu_anybuild_test.exe"
batch = OUT / "build.cmd"
batch.write_text('@echo off\n' + (f'call "{setup}" >nul\nif errorlevel 1 exit /b 1\n' if setup else '') +
    f'cl /nologo /LD /MT /W4 /D_CRT_SECURE_NO_WARNINGS /std:c11 "{ROOT / "tests/fake_core.c"}" /Fo"{OUT}\\\\" /Fe"{OUT / "fake_core.dll"}"\nif errorlevel 1 exit /b 1\n'  # stand-in Core.dll
    f'cl /nologo /O2 /MT /Gy /EHsc /D_CRT_SECURE_NO_WARNINGS /std:c++17 {menu_src.CL} /W4 /permissive- /DUNICODE /D_UNICODE "{src}" /Fo"{OUT}\\\\" /Fe"{exe}" /link /OPT:REF kernel32.lib user32.lib\nexit /b %errorlevel%\n')
r = subprocess.run(["cmd.exe", "/d", "/c", str(batch)], capture_output=True, text=True)
if r.returncode:
    print(r.stdout[-6000:], r.stderr[-2000:]); sys.exit("build failed")
r = subprocess.run([str(exe)], capture_output=True, text=True, timeout=30)
print(r.stdout.strip(), r.stderr.strip())
sys.exit(r.returncode)
