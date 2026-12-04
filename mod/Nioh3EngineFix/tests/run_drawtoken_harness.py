r"""run_drawtoken_harness.py - offline "same draw token stream" test for draw-walk cuts (#169543). Not a game test.

    py -I tests/run_drawtoken_harness.py [seeds] [frames]

Builds tests/drawtoken_harness.cpp (MSVC: cl on PATH or ..\..\tools\msvc\setup_x64.bat, /W4, warnings fail) into
build/drawtoken and runs it. Must end ALL PASSED: drawtoken. See drawtoken_model.h for the contract and model assumptions.
"""
import pathlib
import subprocess
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
REPO = ROOT.parent.parent
OUT = ROOT / "build" / "drawtoken"
OUT.mkdir(parents=True, exist_ok=True)
setup = next((p for p in (REPO / "tools/msvc/setup_x64.bat",
    pathlib.Path(r"C:\nioh3-engine\tools\msvc\setup_x64.bat")) if p.exists()), None)
src = ROOT / "tests/drawtoken_harness.cpp"
exe = OUT / "drawtoken_harness.exe"
cmd = (f'cl /nologo /O2 /MT /EHsc /std:c++17 /W4 /permissive- "{src}" /Fo"{OUT}\\\\" /Fe"{exe}" /link kernel32.lib')
batch = OUT / "build.cmd"
batch.write_text('@echo off\n' + (f'call "{setup}" >nul\n' if setup else '') + cmd + '\nexit /b %errorlevel%\n')
r = subprocess.run(["cmd.exe", "/d", "/c", str(batch)], capture_output=True, text=True)
if r.returncode or any("warning" in l for l in r.stdout.splitlines()):
    print(r.stdout[-4000:], r.stderr[-2000:])
    sys.exit("drawtoken harness build failed or warned")
r = subprocess.run([str(exe), *sys.argv[1:3]], capture_output=True, text=True, timeout=600)
print(r.stdout.strip())
if r.returncode or "ALL PASSED: drawtoken" not in r.stdout:
    sys.exit("drawtoken harness failed")
