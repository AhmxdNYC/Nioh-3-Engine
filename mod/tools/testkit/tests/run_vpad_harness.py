r"""run_vpad_harness.py - VirtualPad offline tests (vpad_core.h, vpad.cpp). Not a game test.

    py -I tests/run_vpad_harness.py

Builds vpad_harness.cpp + vpad.cpp and runs it: parser, composer rounds rule, the real XInputGetState hook on fake IAT slots (exclusive
/ disarm / merge), a fake 60 Hz game thread + the real named-pipe server + pipe clients (press / hold / stick / key / menu / state /
errors / 2 clients), real keys hidden while unfocused. Where the hook sits among the mods' hooks, in both load orders, and the services
it uses: run_testkit_harness.py, which this script runs too when the DLL is built (its cases full and mod-hooked-first).
Must end ALL PASSED.
"""
import pathlib
import subprocess
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
REPO = ROOT.parents[2]
OUT = ROOT / "build" / "vptest"
OUT.mkdir(parents=True, exist_ok=True)
fails = []

setup = REPO / "tools" / "msvc" / "setup_x64.bat"
pre = ('call "%s" >nul && ' % setup) if setup.exists() else ""
cmd = pre + (
    'cl /nologo /O2 /MT /EHsc /std:c++17 /W4 /permissive- /DUNICODE /D_UNICODE "{r}\\tests\\vpad_harness.cpp" "{r}\\vpad.cpp" '
    '/Fo"{o}\\\\" /Fe"{o}\\vpad_harness.exe" /link kernel32.lib user32.lib winmm.lib'
).format(o=OUT, r=ROOT)
r = subprocess.run('cmd /s /c "' + cmd + '"', capture_output=True, text=True)
if r.returncode:
    print(r.stdout[-4000:], r.stderr[-2000:])
    sys.exit("compile failed")
warn = [ln for ln in r.stdout.splitlines() if "warning" in ln]
if warn:
    fails.append("compiler warnings: %s" % warn[:3])
r = subprocess.run([str(OUT / "vpad_harness.exe")], capture_output=True, text=True, timeout=300)
print(r.stdout.strip())
if r.returncode or "ALL PASSED" not in r.stdout:
    fails.append("harness failed")

if (ROOT / "build" / "Nioh3TestKit.dll").is_file():
    r = subprocess.run([sys.executable, "-I", str(ROOT / "tests" / "run_testkit_harness.py"), "full", "mod-hooked-first"], capture_output=True, text=True, timeout=600)
    print(r.stdout.strip())
    if r.returncode:
        fails.append("load orders")
else:
    print("load orders: not run (build.bat first)")

if fails:
    print("FAILED: " + "; ".join(fails))
    sys.exit(1)
print("VPAD: ALL PASSED")
