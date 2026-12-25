"""run_clothsolve_harness.py - CLS (cloth solver, four numbers at a time) against the game's own code, offline. Not a game test.

    py -I tests/run_clothsolve_harness.py [dump ...]

Loads each local dump twice (stock, and with the real caves of ../perf/clothsolve.asm at the patches.json places), calls the game's three
functions on random bodies and compares every byte they write (clothsolve_harness.cpp). No dumps = SKIP.
"""
import pathlib
import subprocess
import sys

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
from _gamedump import dumps

ROOT = pathlib.Path(__file__).resolve().parent.parent
PERF = ROOT.parent / "perf"
OUT = ROOT / "build" / "clstest"
OUT.mkdir(parents=True, exist_ok=True)
setup = ROOT.parent.parent / "tools" / "msvc" / "setup_x64.bat"
pre = f'call "{setup}" >nul && ' if setup.exists() else ""
cmd = (pre + f'ml64 /nologo /c /Fo"{OUT}\\cls_asm.obj" "{PERF}\\clothsolve.asm" && cl /nologo /O2 /MT /EHsc /std:c++17 /W4 /DCLS_TEST '
       f'"{ROOT}\\tests\\clothsolve_harness.cpp" "{PERF}\\clothsolve.cpp" "{OUT}\\cls_asm.obj" /Fo"{OUT}\\\\" /Fe"{OUT}\\clothsolve_harness.exe"')
r = subprocess.run('cmd /s /c "' + cmd + '"', capture_output=True, text=True)
if r.returncode:
    sys.exit("compile failed\n" + r.stdout + r.stderr)

bad = 0
for img in dumps(sys.argv[1:]):
    try:
        at = [img.site(s) for s in ("CLS1", "CLS2", "CLS3")]
    except LookupError as e:                       # another version's solver: the feature stays off there
        print(f"== {img.version}: CLS stays off ({e})")
        continue
    fns = [at[0] - 0x166, at[1] - 0xB7, at[2] - 0x62]
    assert img[fns[0]:fns[0] + 3] == img[fns[1]:fns[1] + 3] == img[fns[2]:fns[2] + 3] == b"\x48\x8B\xC4", "the functions have another shape"
    print(f"== {img.version}: distance {fns[0]:X}, bend {fns[1]:X}, box {fns[2]:X}", flush=True)
    args = [f"{v:X}" for v in at + fns]
    bad += subprocess.run([str(OUT / "clothsolve_harness.exe"), str(img.path), *args], timeout=600).returncode != 0
sys.exit(1 if bad else 0)
