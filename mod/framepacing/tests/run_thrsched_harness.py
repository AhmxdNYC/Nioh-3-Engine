"""run_thrsched_harness.py - TSTATE census + RTP offline test (thrsched.cpp). Not a game test.

    py -I tests/run_thrsched_harness.py

1. Builds tests/thrsched_harness.cpp + thrsched.cpp into build/thrtest and runs it: 5 named busy threads share ONE logical
   processor; the census must see ~1/5 CPU and >= 50 % READY for [App]Game with RTP off, RTP on must raise [App]Game and the
   dispatcher to ABOVE_NORMAL (they then take the CPU, the workers starve), RTP off must restore the old priorities.
2. Source wiring: build.bat builds thrsched.cpp, framepacing.cpp starts it, logs the RTP line and owns the RTP row, and the
   present thread comes from the Present tool.
Must end ALL PASSED.
"""
import pathlib
import subprocess
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
REPO = ROOT.parent.parent
OUT = ROOT / "build" / "thrtest"
OUT.mkdir(parents=True, exist_ok=True)
fails = []


def check(c, msg):
    if not c:
        fails.append(msg)
    return c


setup = REPO / "tools" / "msvc" / "setup_x64.bat"
if not setup.exists():  # git worktree: tools\ is not tracked, use the main checkout's portable MSVC
    setup = pathlib.Path(r"tools\msvc\setup_x64.bat")
pre = ('call "%s" >nul && ' % setup) if setup.exists() else ""
cmd = pre + (
    'cl /nologo /O2 /MT /EHsc /std:c++17 /W4 /permissive- /DUNICODE /D_UNICODE "{t}\\thrsched_harness.cpp" "{s}\\thrsched.cpp" "{s}\\thrsched_rtp.cpp" "{s}\\thrsched_flp.cpp" "{s}\\thrsched_fpw.cpp" '
    '/Fo"{o}\\\\" /Fe"{o}\\thrsched_harness.exe" /link kernel32.lib'
).format(o=OUT, t=ROOT / "tests", s=ROOT)
r = subprocess.run('cmd /s /c "' + cmd + '"', capture_output=True, text=True)
if r.returncode:
    print(r.stdout[-4000:], r.stderr[-2000:])
    sys.exit("compile failed")
warn = [l for l in r.stdout.splitlines() if "warning" in l]
check(not warn, "compiler warnings: %s" % warn[:3])
busy = subprocess.run(["tasklist", "/fi", "imagename eq Nioh3.exe"], capture_output=True, text=True).stdout
if "Nioh3.exe" in busy:  # 5 spinners on one CPU for ~40 s would disturb a running game measurement
    sys.exit("Nioh3 is running - run this harness when the game is closed")
r = subprocess.run([str(OUT / "thrsched_harness.exe")], capture_output=True, text=True, timeout=300)
print(r.stdout.strip())
check(r.returncode == 0 and "ALL PASSED" in r.stdout, "harness failed")

module = (ROOT / "framepacing.cpp").read_text(encoding="utf-8")
build = (ROOT / "build.bat").read_text(encoding="utf-8")
catalog = (ROOT / "fp_catalog_gen.h").read_text(encoding="utf-8")
for unit in ("thrsched", "thrsched_rtp", "thrsched_flp", "thrsched_fpw"):
    check(unit + ".cpp" in build and unit + ".obj" in build, "FramePacing compiles and links " + unit)
check("thrsched::Start(ti)" in module and "thrsched::RtpStatusLine" in module, "standalone scheduling starts and reports status")
check("thrsched::RtpSwitch()" in module and '"RTP"' in catalog, "FramePacing owns the RTP switch")
check("g_present->present_tid" in module, "thread census reads the present thread from the Present tool")
print("\n".join("FAIL: " + f for f in fails) if fails else "ALL PASSED")
sys.exit(1 if fails else 0)
