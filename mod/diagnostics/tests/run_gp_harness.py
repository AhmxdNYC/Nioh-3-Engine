"""run_gp_harness.py - GP (GPU pass profiler) on a real D3D12 device of this PC. Not a game test.

    py -I tests/run_gp_harness.py

Build mod/tools/pso first. Builds tests/gp_harness.cpp with the real ../gpuprof.cpp, ../mlprobe.cpp, ../mpccheck.cpp and
../dg_feed.cpp (MSVC through tools/msvc/setup_x64.bat) into build/gptest and runs it. See gp_harness.cpp for the checks.
"""
import pathlib
import shutil
import subprocess
import sys

ROOT = pathlib.Path(__file__).resolve().parents[1]
OUT = ROOT / "build" / "gptest"
OUT.mkdir(parents=True, exist_ok=True)
PSO = ROOT.parent / "tools/pso/build/Nioh3Pso.dll"
if not PSO.exists():
    sys.exit("missing %s: build that tool first" % PSO)
shutil.copy(PSO, OUT)
setup = ROOT.parents[1] / "tools" / "msvc" / "setup_x64.bat"
pre = ('call "%s" >nul && ' % setup) if setup.exists() else ""
src = " ".join('"%s"' % p for p in (ROOT / "tests/gp_harness.cpp", ROOT / "gpuprof.cpp", ROOT / "mlprobe.cpp", ROOT / "mpccheck.cpp",
                                     ROOT / "dg_feed.cpp"))
cmd = pre + ('cl /nologo /O2 /MT /EHsc /std:c++17 /W4 /DUNICODE /D_UNICODE %s /Fo"%s\\\\" /Fe"%s" '
             '/link d3d12.lib d3dcompiler.lib dxgi.lib kernel32.lib user32.lib' % (src, OUT, OUT / "gp_harness.exe"))
r = subprocess.run('cmd /s /c "' + cmd + '"', capture_output=True, text=True)
if r.returncode:
    print(r.stdout[-4000:], r.stderr[-2000:])
    sys.exit("compile failed")
rc = 0
for mode in ("1", "2", "3", "4", "5"):   # 1 = marker profiler, 2 = GP2 per-PSO attribution, 3 = GP2 sampled + coarse, 4 = GQ gap census, 5 = MLP + MpcCheck
    rc |= subprocess.run([str(OUT / "gp_harness.exe"), mode], cwd=str(OUT)).returncode
sys.exit(rc)
