r"""run_srt_harness.py - SRT (../perf/cbvupload.cpp SrtCall) against the real v2.02 SynFlushSrvTables 118C10 +
ShaderVisibleDescRingAlloc 1192B0 bytes from a flat game image (re\Nioh3.dump.exe, or C:\nioh3-re\Nioh3.mem.bin on pc2),
relocated into the test process. Not a game test. Must end ALL PASSED.

    py -I tests/run_srt_harness.py [image]
"""
import sys as _efs_sys, pathlib as _efs_pl; _efs_sys.path.insert(0, str(_efs_pl.Path(__file__).resolve().parents[1] / "tools")); from ef_src import EfSrc  # src/ + feature folders (TASK #186944)
import pathlib
import subprocess
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
OUT = ROOT / "build" / "srttest"
OUT.mkdir(parents=True, exist_ok=True)
REPO = ROOT.parent.parent
cands = [pathlib.Path(a) for a in sys.argv[1:]] + [REPO / "re" / "Nioh3.dump.exe", pathlib.Path(r"C:\nioh3-re\Nioh3.mem.bin")]
img = next((p for p in cands if p.exists()), None)
if img is None:
    sys.exit(r"no game image (re\Nioh3.dump.exe or C:\nioh3-re\Nioh3.mem.bin)")
setups = [REPO / "tools" / "msvc" / "setup_x64.bat", pathlib.Path.home() / "pmsvc" / "msvc" / "setup_x64.bat"]
setup = next((p for p in setups if p.exists()), None)
pre = ('call "%s" >nul && ' % setup) if setup else ""
cmd = pre + (
    r'cl /nologo /O2 /MT /EHsc /std:c++17 /W4 /DCBU_HARNESS "{t}\srt_harness.cpp" "{s}\cbvupload.cpp" "{s}\cbvstage.cpp" '
    r'/Fo"{o}\\" /Fe"{o}\srt_harness.exe" /link kernel32.lib'
).format(o=OUT, s=EfSrc(ROOT), t=ROOT / "tests")
r = subprocess.run('cmd /s /c "' + cmd + '"', capture_output=True, text=True)
if r.returncode:
    print(r.stdout[-6000:], r.stderr[-2000:])
    sys.exit("compile failed")
sys.exit(subprocess.run([str(OUT / "srt_harness.exe"), str(img)]).returncode)
