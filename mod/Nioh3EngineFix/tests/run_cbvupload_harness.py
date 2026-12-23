"""run_cbvupload_harness.py - CBU (../perf/cbvupload.cpp: CBS / CBN / CBT) against the real v2.02 SynUploadCbvTable 118E28 +
ShaderVisibleDescRingAlloc 1192B0 bytes from the 2.02 dump (_gamedump.py), relocated into the test process. Not a game test.

    py -I tests/run_cbvupload_harness.py [trace.bin ...]

trace.bin = a CbvRecord capture (Nioh3EngineFix_cbvtrace.bin from a game run with [Profiler] CbvRecord = N). Builds
tests/cbvupload_harness.cpp + ../perf/cbvupload.cpp (MSVC: cl on PATH or ..\\..\\tools\\msvc\\setup_x64.bat) into
build/cbutest and runs it. Must end ALL PASSED. See cbvupload_harness.cpp.
"""
import sys as _efs_sys, pathlib as _efs_pl; _efs_sys.path.insert(0, str(_efs_pl.Path(__file__).resolve().parents[1] / "tools")); from ef_src import EfSrc  # src/ + feature folders (TASK #186944)
import pathlib
import subprocess
import sys

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
from _harness import dump_202, msvc_prefix  # noqa: E402

ROOT = pathlib.Path(__file__).resolve().parent.parent
OUT = ROOT / "build" / "cbutest"
OUT.mkdir(parents=True, exist_ok=True)
DUMP = dump_202()  # the stock side is the 2.02 machine code; 3.00.x has other code here
cmd = msvc_prefix() + (
    'cl /nologo /O2 /MT /EHsc /std:c++17 /W4 /DCBU_HARNESS "{t}\\cbvupload_harness.cpp" "{s}\\..\\..\\perf\\cbvupload.cpp" "{s}\\..\\..\\perf\\cbvstage.cpp" '
    '/Fo"{o}\\\\" /Fe"{o}\\cbvupload_harness.exe" /link kernel32.lib'
).format(o=OUT, s=EfSrc(ROOT), t=ROOT / "tests")
r = subprocess.run('cmd /s /c "' + cmd + '"', capture_output=True, text=True)
if r.returncode:
    print(r.stdout[-6000:], r.stderr[-2000:])
    sys.exit("compile failed")
sys.exit(subprocess.run([str(OUT / "cbvupload_harness.exe"), DUMP] + sys.argv[1:]).returncode)
