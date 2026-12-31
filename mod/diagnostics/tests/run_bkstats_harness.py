"""run_bkstats_harness.py - BKS back-end census offline test (../bkstats.cpp). Not a game test.

    py -I tests/run_bkstats_harness.py

Builds tests/bkstats_harness.cpp + ../bkstats.cpp into build/bktest and runs it against a fake v2.02 image (the three layout-check
byte runs) and a fake GfxDevice driven by a fake engine thread (25 ms frames, 19 ms recording with the dispatcher starved half of
it, 6 ms drain, known per-frame engine timers). The report lines must give back the known values, with and without Engine Fix's
kick limit; the freeze log's readers work with the census off. Source wiring: build file, start, ini default. Must end ALL PASSED.
"""
import pathlib
import subprocess
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
OUT = ROOT / "build" / "bktest"
OUT.mkdir(parents=True, exist_ok=True)
setup = ROOT.parent.parent / "tools" / "msvc" / "setup_x64.bat"
pre = ('call "%s" >nul && ' % setup) if setup.exists() else ""
cmd = pre + (
    'cl /nologo /O2 /MT /EHsc /std:c++17 /W4 /permissive- /DUNICODE /D_UNICODE "{s}\\tests\\bkstats_harness.cpp" "{s}\\bkstats.cpp" '
    '/Fo"{o}\\\\" /Fe"{o}\\bkstats_harness.exe" /link kernel32.lib user32.lib'
).format(o=OUT, s=ROOT)
r = subprocess.run('cmd /s /c "' + cmd + '"', capture_output=True, text=True)
if r.returncode:
    print(r.stdout[-4000:], r.stderr[-2000:])
    sys.exit("compile failed")
warn = [l for l in r.stdout.splitlines() if "warning" in l]
r = subprocess.run([str(OUT / "bkstats_harness.exe")], capture_output=True, text=True, timeout=120)
print("\n".join(l for l in r.stdout.splitlines() if not l.startswith("  log:") or "BKS: " in l))
rd = lambda n: (ROOT / n).read_text(encoding="utf-8").replace("\r\n", "\n")  # noqa: E731
bb = rd("build.bat")
bad = [m for ok, m in (
    (" bkstats.cpp" in bb and "build\\bkstats.obj" in bb.split("link /nologo")[1], "build.bat compiles and links bkstats"),
    ("bkstats::Start(GameInfo<bkstats::StartInfo>(known));" in rd("diagnostics.cpp"), "diagnostics.cpp starts bkstats"),
    ("\nBackend = 0\n" in rd("Nioh3Diagnostics.ini"), "the ini documents Backend = 0")) if not ok]
if bad:
    sys.exit("FAILED: " + "; ".join(bad))
if warn or r.returncode or "ALL PASSED" not in r.stdout:
    sys.exit("FAILED %s" % warn[:3])
