r"""run_gadgetlistguard_harness.py - GadgetListGuard offline test (../src/gadgetlistguard.cpp). Not a game test.

    py -I tests/run_gadgetlistguard_harness.py [dump ...]

Runs the game's own loops over a stage object's part list from every game dump with a part missing: without the guard each one crashes, with
it only that part is passed over. Must end ALL PASSED.
"""
import concurrent.futures
import pathlib
import subprocess
import sys

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
from _gamedump import dumps  # noqa: E402
from _harness import ROOT, msvc_prefix  # noqa: E402

imgs = dumps(sys.argv[1:])
od = ROOT / "build" / "gadgetlistguardtest"
od.mkdir(parents=True, exist_ok=True)
exe = od / "gadgetlistguard_harness.exe"
cmd = msvc_prefix() + (f'cl /nologo /O2 /MT /EHsc /std:c++17 /W4 /permissive- /DUNICODE /D_UNICODE "{ROOT}\\tests\\gadgetlistguard_harness.cpp" '
                       f'"{ROOT}\\src\\patcher.cpp" /Fo"{od}\\\\" /Fe"{exe}" /link kernel32.lib')
r = subprocess.run('cmd /s /c "' + cmd + '"', capture_output=True, text=True)
if r.returncode or "warning" in r.stdout.lower():
    print(r.stdout[-6000:], r.stderr[-2000:])
    sys.exit("FAILED: compile failed or warned")
fails = []
with concurrent.futures.ThreadPoolExecutor(4) as ex:
    runs = [(i.version, ex.submit(subprocess.run, [str(exe), str(i.path)], capture_output=True, text=True, errors="replace", timeout=120)) for i in imgs]
    for ver, fut in runs:
        r = fut.result()
        print(f"== {ver}\n{r.stdout[-6000:]}{r.stderr[-1000:]}")
        if r.returncode or "ALL OK" not in r.stdout:
            fails.append(f"{ver}: exit {r.returncode & 0xFFFFFFFF:X}")
if fails:
    sys.exit("FAILED: " + ", ".join(fails))
print("ALL PASSED")
