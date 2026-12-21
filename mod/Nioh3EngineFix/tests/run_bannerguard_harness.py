r"""run_bannerguard_harness.py - BannerGuard offline test (../crash_guards/bannerguard.cpp, GitHub #213). Not a game test.

    py -I tests/run_bannerguard_harness.py [path/to/Nioh3.dump.exe]

Builds the harness and checks the v2.02 area banner call (3A291E) is retargeted to the guard only when the
site, text builder and area lookup bytes match, and that id 0 / unknown ids skip the text build.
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
OUT = ROOT / "build" / "bannerguardtest"
OUT.mkdir(parents=True, exist_ok=True)

setup = pathlib.Path(os.environ.get("N3_MSVC_SETUP", str(REPO / "tools" / "msvc" / "setup_x64.bat")))
if not setup.exists():
    setup = pathlib.Path(r"tools/msvc/setup_x64.bat")
pre = ('call "%s" >nul && ' % setup) if setup.exists() else ""
cmd = pre + (
    'cl /nologo /O2 /MT /EHsc /std:c++17 /W4 /permissive- /DUNICODE /D_UNICODE "{t}\\bannerguard_harness.cpp" "{s}\\..\\..\\crash_guards\\bannerguard.cpp" '
    '/Fo"{o}\\\\" /Fe"{o}\\bannerguard_harness.exe" /link kernel32.lib user32.lib'
).format(o=OUT, t=ROOT / "tests", s=EfSrc(ROOT))
r = subprocess.run('cmd /s /c "' + cmd + '"', capture_output=True, text=True)
if r.returncode:
    print(r.stdout[-4000:], r.stderr[-2000:])
    sys.exit("compile failed")
fails = []
if [ln for ln in r.stdout.splitlines() if "warning" in ln.lower()]:
    fails.append("compiler warnings:\n" + r.stdout)
r = subprocess.run([str(OUT / "bannerguard_harness.exe"), DUMP], capture_output=True, text=True, timeout=60)
print(r.stdout[-4000:])
if r.stderr:
    print(r.stderr[-2000:])
if not (r.returncode == 0 and "ALL OK" in r.stdout):
    fails.append("harness failed (exit %s)" % r.returncode)
if fails:
    print("FAILED:")
    for item in fails:
        print("  - " + item)
    sys.exit(1)
print("ALL PASSED")
