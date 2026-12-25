"""run_uimirror_harness.py - UQ (the UI quad builder works on a cached copy of its vertex buffer) on the game's own code, offline. Not a game test.

    py -I tests/run_uimirror_harness.py [dump ...]

Loads each local 3.00 dump twice, puts the real uimirror::Start on one of them while a thread runs that builder, and compares what the two
write into a write-combined buffer (uimirror_harness.cpp). No dumps = SKIP.
"""
import pathlib
import subprocess
import sys

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
from _gamedump import dumps

ROOT = pathlib.Path(__file__).resolve().parent.parent
OUT = ROOT / "build" / "uqtest"
OUT.mkdir(parents=True, exist_ok=True)
setup = ROOT.parent.parent / "tools" / "msvc" / "setup_x64.bat"
pre = f'call "{setup}" >nul && ' if setup.exists() else ""
src = " ".join(f'"{p}"' for p in (ROOT / "tests" / "uimirror_harness.cpp", ROOT.parent / "perf" / "uimirror.cpp", ROOT / "src" / "gamerva.cpp"))
cmd = pre + f'cl /nologo /O2 /MT /EHsc /std:c++17 /W4 /DUNICODE /D_UNICODE {src} /Fo"{OUT}\\\\" /Fe"{OUT}\\uimirror_harness.exe" advapi32.lib user32.lib'
r = subprocess.run('cmd /s /c "' + cmd + '"', capture_output=True, text=True)
if r.returncode:
    sys.exit("compile failed\n" + r.stdout + r.stderr)
ini = OUT / "on.ini"
ini.write_text("[Patches]\nUQ = 1\n", encoding="ascii")
bad = 0
for img in dumps(sys.argv[1:]):
    if img.version == "2.02":
        continue
    print(f"== {img.version}", flush=True)
    bad += subprocess.run([str(OUT / "uimirror_harness.exe"), str(img.path), str(ini)], timeout=300).returncode != 0
sys.exit(1 if bad else 0)
