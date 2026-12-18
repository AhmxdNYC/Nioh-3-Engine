r"""run_hidpoll_harness.py - HidPollOnChange offline test (../input/hidpoll.cpp, board #747). Not a game test.

    py -I tests/run_hidpoll_harness.py [path/to/Nioh3.dump.exe]

Builds the harness: finds the pad-thread sites by signature in the real game image (expected v2.02 RVAs),
refuses a changed image, and checks the wait logic (device wake, exit flag, pending slot, Sony open failure =
stock cadence, safety rescan, count-only mode), a real CM_Register_Notification, and Start() patching a copy.
Must end ALL PASSED.
"""
import sys as _efs_sys, pathlib as _efs_pl; _efs_sys.path.insert(0, str(_efs_pl.Path(__file__).resolve().parents[1] / "tools")); from ef_src import EfSrc  # src/ + feature folders (TASK #186944)
import os
import pathlib
import subprocess
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
REPO = ROOT.parent.parent
DUMP = sys.argv[1] if len(sys.argv) > 1 else r"re\Nioh3.dump.exe"
OUT = ROOT / "build" / "hidpolltest"
OUT.mkdir(parents=True, exist_ok=True)

setup = pathlib.Path(os.environ.get("N3_MSVC_SETUP", str(REPO / "tools" / "msvc" / "setup_x64.bat")))
if not setup.exists():
    setup = pathlib.Path(r"tools/msvc/setup_x64.bat")
pre = ('call "%s" >nul && ' % setup) if setup.exists() else ""
cmd = pre + (
    'cl /nologo /O2 /MT /EHsc /std:c++17 /W4 /permissive- /DUNICODE /D_UNICODE "{t}\\hidpoll_harness.cpp" "{s}\\..\\..\\input\\hidpoll.cpp" '
    '/Fo"{o}\\\\" /Fe"{o}\\hidpoll_harness.exe" /link kernel32.lib user32.lib cfgmgr32.lib'
).format(o=OUT, t=ROOT / "tests", s=EfSrc(ROOT))
r = subprocess.run('cmd /s /c "' + cmd + '"', capture_output=True, text=True)
if r.returncode:
    print(r.stdout[-4000:], r.stderr[-2000:])
    sys.exit("compile failed")
fails = []
if [ln for ln in r.stdout.splitlines() if "warning" in ln.lower()]:
    fails.append("compiler warnings:\n" + r.stdout)
r = subprocess.run([str(OUT / "hidpoll_harness.exe"), DUMP], capture_output=True, text=True, timeout=120)
print(r.stdout[-4000:])
if r.stderr:
    print(r.stderr[-2000:])
if not (r.returncode == 0 and "ALL PASSED" in r.stdout):
    fails.append("harness failed (exit %s)" % r.returncode)
if fails:
    print("FAILED:")
    for item in fails:
        print("  - " + item)
    sys.exit(1)
print("ALL PASSED")
