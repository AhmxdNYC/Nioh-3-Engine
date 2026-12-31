r"""run_asyncslots_gates_test.py - AS slot 0: the real join-gate check (perf/asyncslots.cpp) on the 3.00.02 and 3.00.01 dumps.
Not a game test.

    py -I tests/run_asyncslots_gates_test.py [DUMP_30002] [DUMP_30001]     must end ALL PASSED

Skips (exit 0) when no dump is there.
"""
import pathlib
import subprocess
import sys

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
from _harness import ROOT, msvc_prefix  # noqa: E402

dumps = sys.argv[1:] or [r"D:\nioh3-re\exe-dlc3-30101\Nioh3.dump.exe", r"D:\nioh3-re\exe-dlc2-30002\Nioh3.dump.exe", r"D:\nioh3-re\exe-dlc2-day1\Nioh3.dump.exe"]
have = [d for d in dumps if pathlib.Path(d).exists()]
if not have:
    print("SKIP: dumps not found (%s)" % ", ".join(dumps))
    sys.exit(0)
od = ROOT / "build" / "asgates"
od.mkdir(parents=True, exist_ok=True)
exe = od / "asyncslots_gates_test.exe"
cmd = msvc_prefix() + ('cl /nologo /O2 /MT /EHsc /std:c++17 /W4 /permissive- /DUNICODE /D_UNICODE "{t}" /Fo"{o}\\\\" /Fe"{e}" '
                       '/link kernel32.lib user32.lib').format(t=ROOT / "tests" / "asyncslots_gates_test.cpp", o=od, e=exe)
r = subprocess.run('cmd /s /c "' + cmd + '"', capture_output=True, text=True)
if r.returncode:
    print(r.stdout[-6000:], r.stderr[-2000:])
    sys.exit("compile failed")
# one process per dump: the mod looks its addresses up once per process
sys.exit(max(subprocess.run([str(exe), d]).returncode for d in have))
