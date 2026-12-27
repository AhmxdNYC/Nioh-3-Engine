r"""run_coreguard_harness.py - CoreGuard offline test (../crash_guards/coreguard.cpp, GitHub #307). Not a game test.

    py -I tests/run_coreguard_harness.py [dump ...]

Runs the real patched game bytes with and without a soul core row on every local exe dump. Must end ALL PASSED.
"""
import os
import pathlib
import subprocess
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
REPO = ROOT.parent.parent
DUMPS = sys.argv[1:] or [
    r"D:\nioh3-re\exe-dlc2-30002\Nioh3.dump.exe",
    r"D:\nioh3-re\exe-dlc2-day1\Nioh3.dump.exe",
    r"D:\nioh3-re\exe-baseline-pre-dlc2-e22c4a63\Nioh3.dump.exe",
]
if not sys.argv[1:] and os.path.exists(r"D:\nioh3-re\exe-dlc3-30101\Nioh3.dump.exe"):
    DUMPS.insert(0, r"D:\nioh3-re\exe-dlc3-30101\Nioh3.dump.exe")
missing = [d for d in DUMPS if not os.path.exists(d)]
if missing:
    sys.exit("dump missing: " + ", ".join(missing))
OUT = ROOT / "build" / "coreguardtest"
OUT.mkdir(parents=True, exist_ok=True)
setup = pathlib.Path(os.environ.get("N3_MSVC_SETUP", str(REPO / "tools" / "msvc" / "setup_x64.bat")))
pre = ('call "%s" >nul && ' % setup) if setup.exists() else ""
src = [ROOT / "tests" / "coreguard_harness.cpp", REPO / "mod" / "crash_guards" / "coreguard.cpp", ROOT / "src" / "patcher.cpp"]
cmd = pre + 'cl /nologo /O2 /MT /EHsc /std:c++17 /W4 /permissive- /DUNICODE /D_UNICODE {s} /Fo"{o}\\\\" /Fe"{o}\\coreguard_harness.exe" /link kernel32.lib user32.lib'.format(
    s=" ".join('"%s"' % p for p in src), o=OUT)
r = subprocess.run('cmd /s /c "' + cmd + '"', capture_output=True, text=True)
if r.returncode or "warning" in r.stdout.lower():
    sys.exit("compile failed:\n" + r.stdout[-4000:] + r.stderr[-2000:])
r = subprocess.run([str(OUT / "coreguard_harness.exe"), *DUMPS], capture_output=True, text=True, timeout=300)
print(r.stdout[-6000:])
if r.returncode or "ALL OK" not in r.stdout:
    sys.exit("FAILED (exit %s)" % r.returncode)
print("ALL PASSED")
