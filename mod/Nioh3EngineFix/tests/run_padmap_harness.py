r"""run_padmap_harness.py - PadListGuard map-miss cave offline test (../crash_guards/padguard_cave.h, GitHub #96). Not a game test.

    py -I tests/run_padmap_harness.py [dump ...]

Builds tests/padmap_harness.cpp (MSVC) and runs it on every 3.00 game dump (the patterns are made for those): checks of the at() miss path and its pad-walk calls, then the
map-miss cave from BuildMapMiss: a listed caller gets a zeroed value, any other caller reaches the original throw.
Must end ALL PASSED.
"""
import subprocess
import sys
import pathlib

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
from _gamedump import dumps  # noqa: E402
from _harness import ROOT, msvc_prefix  # noqa: E402

OUT = ROOT / "build" / "padmaptest"
OUT.mkdir(parents=True, exist_ok=True)
cmd = msvc_prefix() + (
    'cl /nologo /O2 /MT /EHsc /std:c++17 /W4 /permissive- /DUNICODE /D_UNICODE "{t}\\padmap_harness.cpp" "{r}\\src\\gamerva.cpp" '
    '/Fo"{o}\\\\" /Fe"{o}\\padmap_harness.exe" /link kernel32.lib user32.lib'
).format(o=OUT, t=ROOT / "tests", r=ROOT)
r = subprocess.run('cmd /s /c "' + cmd + '"', capture_output=True, text=True)
if r.returncode:
    print(r.stdout[-4000:], r.stderr[-2000:])
    sys.exit("compile failed")
fails = []
if [ln for ln in r.stdout.splitlines() if "warning" in ln]:
    fails.append("compiler warnings:\n" + r.stdout)
for img in dumps(sys.argv[1:]):
    if img.version == "2.02":
        continue
    r = subprocess.run([str(OUT / "padmap_harness.exe"), str(img.path)], capture_output=True, text=True, timeout=120)
    print(img.version + "\n" + r.stdout[-8000:])
    if not (r.returncode == 0 and "ALL OK" in r.stdout):
        fails.append("%s: harness failed (exit %s)" % (img.version, r.returncode))
if fails:
    print("FAILED:")
    for f in fails:
        print("  - " + f)
    sys.exit(1)
print("ALL PASSED")
