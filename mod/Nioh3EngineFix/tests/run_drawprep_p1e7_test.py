r"""run_drawprep_p1e7_test.py - the texture-loop prefetch (P1E7, perf/drawprep.cpp) installs itself on every 3.00 game image that is there.
Not a game test.

    py -I tests/run_drawprep_p1e7_test.py [dump ...]     each image must end ALL PASSED

2.02 has other code there; the cave does not fit it and the mod leaves it alone.
"""
import pathlib
import subprocess
import sys

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
from _gamedump import dumps  # noqa: E402
from _harness import ROOT, msvc_prefix  # noqa: E402

od = ROOT / "build" / "p1e7"
od.mkdir(parents=True, exist_ok=True)
exe = od / "drawprep_p1e7_test.exe"
cmd = msvc_prefix() + ('ml64 /nologo /c /W3 /Fo"{o}\\caves.obj" "{a}" && cl /nologo /O2 /MT /EHsc /std:c++17 /W4 /permissive- /DUNICODE '
                       '/D_UNICODE "{t}" "{o}\\caves.obj" /Fo"{o}\\\\" /Fe"{e}" /link kernel32.lib user32.lib').format(
    o=od, a=ROOT.parent / "perf" / "drawprep.asm", t=ROOT / "tests" / "drawprep_p1e7_test.cpp", e=exe)
r = subprocess.run('cmd /s /c "' + cmd + '"', capture_output=True, text=True)
if r.returncode:
    print(r.stdout[-6000:], r.stderr[-2000:])
    sys.exit("compile failed")
bad = 0
for img in dumps(sys.argv[1:]):
    if img.version == "2.02":
        continue
    sys.stdout.flush()
    rc = subprocess.run([str(exe), str(img.path)]).returncode
    if rc not in (0, 1):
        print(f"FAILED: {img.version}: crashed ({rc & 0xFFFFFFFF:08X})")
    bad += rc != 0
sys.exit(1 if bad else 0)
