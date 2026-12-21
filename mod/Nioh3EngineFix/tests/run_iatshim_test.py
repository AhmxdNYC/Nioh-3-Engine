r"""run_iatshim_test.py - IATS (src/iatshim.h, #180786) offline test on a fake PE image. Not a game test.

    py -I tests/run_iatshim_test.py

Builds tests/iatshim_test.cpp with MSVC at /Od (no NDEBUG, no warnings allowed) and runs it. Must end ALL PASSED.
"""
import pathlib
import subprocess
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
REPO = ROOT.parent.parent
OUT = ROOT / "build" / "iatshimtest"
OUT.mkdir(parents=True, exist_ok=True)
setup = REPO / "tools" / "msvc" / "setup_x64.bat"
pre = ('call "%s" >nul && ' % setup) if setup.exists() else ""
cmd = pre + ('cl /nologo /Od /MT /EHsc /std:c++17 /W4 /permissive- /UNDEBUG /DUNICODE /D_UNICODE "{t}\\iatshim_test.cpp" '
             '/Fo"{o}\\\\" /Fe"{o}\\iatshim_test.exe" /link kernel32.lib user32.lib').format(o=OUT, t=ROOT / "tests")
r = subprocess.run('cmd /s /c "' + cmd + '"', capture_output=True, text=True)
if r.returncode:
    print(r.stdout[-4000:], r.stderr[-2000:])
    sys.exit("compile failed")
if [l for l in r.stdout.splitlines() if "warning" in l]:
    print(r.stdout)
    sys.exit("compiler warnings")
r = subprocess.run([str(OUT / "iatshim_test.exe")], capture_output=True, text=True, timeout=60)
print(r.stdout[-4000:])
if r.returncode or "ALL OK" not in r.stdout:
    sys.exit("test failed")
print("ALL PASSED")
