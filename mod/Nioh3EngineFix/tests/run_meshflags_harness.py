"""run_meshflags_harness.py - C419 (../perf/meshflags_core.h) against the stock and MA-patched v2.02 bytes of 419A8. Not a game test.

    py -I tests/run_meshflags_harness.py

Builds tests/meshflags_harness.cpp with MSVC (cl on PATH or ..\\..\\tools\\msvc\\setup_x64.bat) into build/mftest and
runs it. Must end PASS. On Linux: zig c++ -target x86_64-windows-gnu -mcx16 + Proton wine (see the .cpp header).
"""
import pathlib
import subprocess
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
OUT = ROOT / "build" / "mftest"
OUT.mkdir(parents=True, exist_ok=True)
setup = ROOT.parent.parent / "tools" / "msvc" / "setup_x64.bat"
pre = ('call "%s" >nul && ' % setup) if setup.exists() else ""
cmd = pre + (
    'cl /nologo /O2 /MT /EHsc /std:c++17 /W4 "{t}\\meshflags_harness.cpp" /Fo"{o}\\\\" /Fe"{o}\\meshflags_harness.exe" '
    '/link kernel32.lib'
).format(o=OUT, t=ROOT / "tests")
r = subprocess.run('cmd /s /c "' + cmd + '"', capture_output=True, text=True)
if r.returncode:
    print(r.stdout[-4000:], r.stderr[-2000:])
    sys.exit("compile failed")
sys.exit(subprocess.run([str(OUT / "meshflags_harness.exe")]).returncode)
