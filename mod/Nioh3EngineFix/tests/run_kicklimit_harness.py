"""run_kicklimit_harness.py - KL kick limit ([Tuning] KL_Div) offline test (../../perf/kicklimit.cpp). Not a game test.

    py -I tests/run_kicklimit_harness.py

Builds tests/kicklimit_harness.cpp + kicklimit.cpp into build/kltest and runs it against a fake image and GfxDevice: KL must write
stock/n, clamp at 16, re-assert after an engine rewrite, restore the engine value on 0, refuse out-of-range values, a build whose
addresses or bytes do not match, and do nothing by default. Source wiring: build files, start, live value, ini default, settings catalog. Must end ALL PASSED.
"""
import pathlib
import subprocess
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
REPO = ROOT.parent.parent
OUT = ROOT / "build" / "kltest"
OUT.mkdir(parents=True, exist_ok=True)
setup = REPO / "tools" / "msvc" / "setup_x64.bat"
pre = ('call "%s" >nul && ' % setup) if setup.exists() else ""
cmd = pre + (
    'cl /nologo /O2 /MT /EHsc /std:c++17 /W4 /permissive- /DUNICODE /D_UNICODE "{t}\\kicklimit_harness.cpp" '
    '"{p}\\kicklimit.cpp" /Fo"{o}\\\\" /Fe"{o}\\kicklimit_harness.exe" /link kernel32.lib user32.lib'
).format(o=OUT, t=ROOT / "tests", p=ROOT.parent / "perf")
r = subprocess.run('cmd /s /c "' + cmd + '"', capture_output=True, text=True)
if r.returncode:
    print(r.stdout[-4000:], r.stderr[-2000:])
    sys.exit("compile failed")
bad = [l for l in r.stdout.splitlines() if "warning" in l]
r = subprocess.run([str(OUT / "kicklimit_harness.exe")], capture_output=True, text=True, timeout=120)
print(r.stdout[-4000:])
rd = lambda n: (ROOT / n).read_text(encoding="utf-8", errors="replace").replace("\r\n", "\n")  # noqa: E731
bb, dm, lt = rd("build.bat"), rd("src/ef_start.cpp"), rd("src/ef_live.cpp")
row = next((l for l in rd("src/ef_catalog_gen.h").splitlines() if l.strip().startswith('{"Tuning", "KL_Div",')), "")
bad += [m for ok, m in (
    ("..\\perf\\kicklimit.cpp" in bb and "build\\kicklimit.obj" in bb, "build.bat compiles and links kicklimit"),
    ("../perf/kicklimit.cpp" in rd("CMakeLists.txt"), "CMakeLists lists kicklimit.cpp"),
    ("kicklimit::Start(" in dm, "ef_start.cpp starts kicklimit"),
    ("&kicklimit::SetTuning," in lt and "for (lever::TuningFn f : kLeverTuning)" in lt, "eflive::Tuning routes KL_Div"),
    ("\nKL_Div = 0\n" in rd("Nioh3EngineFix.ini"), "the ini documents KL_Div = 0"),
    ('setting_ui::Apply::TuningLive, "KL_Div"' in row, "ef_catalog_gen.h: [Tuning] KL_Div is not marked as applied live")) if not ok]
sys.exit("FAILED: %s" % bad if bad or r.returncode or "ALL PASSED" not in r.stdout else 0)
