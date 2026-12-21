"""run_thrsched_wine_test.py - TSTATE ([Profiler] ThreadState = 1) on a Wine/Proton-shaped OS (#157262). Not a game test.

    py -I tests/run_thrsched_wine_test.py          (Windows, MSVC)

On the Ally (Proton 11) ThreadState = 1 crashed the game at its first report: "Fatal error 0x80000100" = EXCEPTION_WINE_STUB,
because Wine exports no GetThreadSelectedCpuSets / GetProcessDefaultCpuSets and the static import called Wine's stub
("Call from 00006FFFFFF9C200 to unimplemented function KERNEL32.dll.GetThreadSelectedCpuSets"). Its rows also read
"other 100 %" (Wine's snapshot has thread state / wait reason / context switches 0) and "system -1.0 %".

1. Builds tests/thrsched_wine_test.cpp + ../perf/thrsched.cpp with THRSCHED_TEST_HOOKS and runs it twice:
   'sim'  = Wine's answer on this OS (state 0 snapshots, no CPU-set API): rows say n/a, never 'other 100.0', no crash;
   'real' = this OS's answer (Windows: states reported, rows carry run / READY). Both: real system CPU % in the first
   report, busy thread 40-110 % of a core, idle thread < 10 %.
   On the Ally the same exe runs under Proton wine ('real' there is Wine's real answer); see the test's header.
2. Source: no EngineFix file calls GetThreadSelectedCpuSets / GetProcessDefaultCpuSets directly (a static import of a
   function Wine lacks is a crash on its first call).
Must end ALL PASSED.
"""
import sys as _efs_sys, pathlib as _efs_pl; _efs_sys.path.insert(0, str(_efs_pl.Path(__file__).resolve().parents[1] / "tools")); from ef_src import EfSrc  # src/ + feature folders (TASK #186944)
import pathlib
import re
import subprocess
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
REPO = ROOT.parent.parent
OUT = ROOT / "build" / "thrwine"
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
    'cl /nologo /O2 /MT /EHsc /std:c++17 /W4 /permissive- /DUNICODE /D_UNICODE /DTHRSCHED_TEST_HOOKS "{t}\\thrsched_wine_test.cpp" '
    '"{s}\\..\\..\\perf\\thrsched.cpp" "{s}\\..\\..\\perf\\thrsched_rtp.cpp" "{s}\\..\\..\\perf\\thrsched_flp.cpp" "{s}\\..\\..\\perf\\thrsched_fpw.cpp" /Fo"{o}\\\\" /Fe"{o}\\thrsched_wine_test.exe" /link kernel32.lib'
).format(o=OUT, t=ROOT / "tests", s=EfSrc(ROOT))
r = subprocess.run('cmd /s /c "' + cmd + '"', capture_output=True, text=True)
if r.returncode:
    print(r.stdout[-4000:], r.stderr[-2000:])
    sys.exit("compile failed")
for mode in ("sim", "real"):
    r = subprocess.run([str(OUT / "thrsched_wine_test.exe"), mode], capture_output=True, text=True, timeout=120)
    print("\n".join(r.stdout.strip().splitlines()[:4]))
    check(r.returncode == 0 and "ALL PASSED" in r.stdout, "%s run failed:\n%s" % (mode, r.stdout[-1500:]))

direct = re.compile(r"(?<![\w>.])(GetThreadSelectedCpuSets|GetProcessDefaultCpuSets)\s*\(")
for f in sorted((EfSrc(ROOT)).rglob("*.[ch]*")):
    for n, line in enumerate(f.read_text(encoding="utf-8", errors="replace").splitlines(), 1):
        code = line.split("//")[0]
        if direct.search(code):
            check(False, "%s:%d calls a CPU-set API directly (Wine has no export): %s" % (f.name, n, line.strip()))

print("\n".join("FAIL: " + f for f in fails) if fails else "ALL PASSED")
sys.exit(1 if fails else 0)
