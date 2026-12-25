r"""run_replaycuts_harness.py - GCV (perf/replaycuts.*): the game's compute flush functions do exactly the same with and without it, on every
3.00 game image that is there. See replaycuts_harness.cpp. Not a game test.

    py -I tests/run_replaycuts_harness.py [dump ...]     each image must end ALL OK
"""
import pathlib
import subprocess
import sys

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
from _gamedump import dumps  # noqa: E402
from _harness import ROOT, msvc_prefix  # noqa: E402

od = ROOT / "build" / "replaycuts"
od.mkdir(parents=True, exist_ok=True)
exe = od / "replaycuts_harness.exe"
p = ROOT.parent / "perf"
cmd = msvc_prefix() + (f'ml64 /nologo /c /W3 /Fo"{od}\\caves.obj" "{p / "replaycuts.asm"}" && cl /nologo /O2 /MT /EHsc /std:c++17 /W4 /WX /permissive- '
                       f'"{ROOT / "tests" / "replaycuts_harness.cpp"}" "{p / "replaycuts.cpp"}" "{od}\\caves.obj" /Fo"{od}\\\\" /Fe"{exe}" /link kernel32.lib')
r = subprocess.run('cmd /s /c "' + cmd + '"', capture_output=True, text=True)
if r.returncode:
    print(r.stdout[-6000:], r.stderr[-2000:])
    sys.exit("compile failed")
bad = 0
for img in dumps(sys.argv[1:]):
    if img.version == "2.02":  # other code there
        continue
    r = subprocess.run([str(exe), str(img.path)] + ["%X" % img.site("GCV%d" % i) for i in range(1, 6)], capture_output=True, text=True)
    print(f"== {img.version}\n{r.stdout}")
    if r.returncode or "ALL OK" not in r.stdout:
        print(f"FAILED: {img.version} (exit {r.returncode & 0xFFFFFFFF:08X})")
        bad += 1
sys.exit(1 if bad else 0)
