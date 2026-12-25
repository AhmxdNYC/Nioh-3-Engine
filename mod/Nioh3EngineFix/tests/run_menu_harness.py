"""Offline regression of both real menu models and controller release handling. No game or hooks installed."""
import sys, pathlib; sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent)); import menu_src  # where the menu is
import pathlib
import subprocess
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
REPO = ROOT.parent.parent
OUT = ROOT / "build" / "menutest-menu_harness"
OUT.mkdir(parents=True, exist_ok=True)
setup = next((p for p in (REPO / "tools/msvc/setup_x64.bat",
    pathlib.Path(r"D:/nioh3-wt/rc-187/tools/msvc/setup_x64.bat")) if p.exists()), None)
ROWS = ' '.join(f'"{p}"' for p in sorted((ROOT / 'src').glob('ef_rows*.cpp')))  # Engine Fix's own menu rows (its section)
for source in (ROOT / "tests/menu_harness.cpp", ROOT / "tests/menu_boss_pause_test.cpp", REPO / "mod/bossrush/tests/ui_harness.cpp"):
    exe = OUT / (source.stem + ".exe")
    cmd = (f'cl /nologo /O2 /MT /Gy /EHsc /std:c++17 {menu_src.CL} /W4 /permissive- /DUNICODE /D_UNICODE '
        f'"{source}" {ROWS if source.stem.startswith("menu_") else ""} /Fo"{OUT}\\\\" /Fe"{exe}" /link /OPT:REF kernel32.lib user32.lib')
    batch = OUT / (source.stem + "_build.cmd")
    core = (f'cl /nologo /LD /MT /W4 /D_CRT_SECURE_NO_WARNINGS /std:c11 "{ROOT / "tests/fake_core.c"}" /Fo"{OUT}\\\\" /Fe"{OUT / "fake_core.dll"}" || exit /b 1\n'
            if source.stem.startswith("menu_") else '')  # stand-in Core.dll: Boss Rematch's Page Provider is published in it
    batch.write_text('@echo off\n' + (f'call "{setup}" >nul || exit /b 1\n' if setup else '')
        + core + cmd + '\nexit /b %errorlevel%\n')
    result = subprocess.run(["cmd.exe", "/d", "/c", str(batch)], capture_output=True, text=True)
    warnings = [line for line in result.stdout.splitlines() if "warning" in line]
    if result.returncode or warnings:
        print(result.stdout[-6000:], result.stderr[-2000:])
        sys.exit("menu harness build failed or warned")
    result = subprocess.run([str(exe)], capture_output=True, text=True, timeout=30)
    print(result.stdout.strip())
    if result.returncode or not ("ALL PASSED" in result.stdout or "PASS:" in result.stdout):
        sys.exit("menu harness failed")
print("ALL PASSED: both controller menus (offline; native game acceptance still required)")
