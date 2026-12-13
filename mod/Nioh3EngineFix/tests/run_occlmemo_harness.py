"""run_occlmemo_harness.py - occluder raycast memo table (src/occlmemo_core.h). Not a game test.

    py -I tests/run_occlmemo_harness.py
"""
import pathlib
import subprocess
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
REPO = ROOT.parent.parent
OUT = ROOT / "build" / "occltest"
OUT.mkdir(parents=True, exist_ok=True)

setup = REPO / "tools" / "msvc" / "setup_x64.bat"
if not setup.exists():
    setup = pathlib.Path(r"C:\Users\Ahmad Hamza\nioh3-engine\tools\msvc\setup_x64.bat")
if not setup.exists():
    setup = pathlib.Path(r"C:\nioh3-engine\tools\msvc\setup_x64.bat")
pre = ('call "%s" >nul && ' % setup) if setup.exists() else ""
cmd = pre + (
    'cl /nologo /O2 /MT /EHsc /std:c++17 /W4 /permissive- '
    '"{t}\\occlmemo_harness.cpp" /Fo"{o}\\\\" /Fe"{o}\\occlmemo_harness.exe"'
).format(o=OUT, t=ROOT / "tests")
r = subprocess.run('cmd /s /c "' + cmd + '"', capture_output=True, text=True)
if r.returncode:
    print(r.stdout[-4000:])
    print(r.stderr[-2000:])
    sys.exit("compile failed")
warn = [ln for ln in r.stdout.splitlines() if "warning" in ln.lower()]
if warn:
    print("\n".join(warn[:8]))
    sys.exit("compiler warnings")
r = subprocess.run([str(OUT / "occlmemo_harness.exe")], capture_output=True, text=True, timeout=60)
print(r.stdout.strip())
if r.returncode != 0 or "ALL PASSED" not in r.stdout:
    sys.exit("harness failed")

src = (ROOT / "src")
text = "\n".join((src / n).read_text(encoding="utf-8", errors="replace") for n in
                 ("occlmemo.cpp", "occlmemo.h", "dllmain.cpp"))
need = [
    "kSite = 0xFFF915",
    "kRay = 0x71C200",
    "Grva(kSite)",
    "Grva(kRay)",
    "info.base + Grva(kSite)",
    "info.base + Grva(kRay)",
    "OcclMemoVerify",
    "occlmemo::Start",
    "mismatch",
]
missing = [s for s in need if s not in text]
if missing:
    sys.exit("wiring missing: " + ", ".join(missing))
ini = (ROOT / "Nioh3EngineFix.ini").read_text(encoding="utf-8", errors="replace")
if "OcclMemo = 0" not in ini or "OcclMemoVerify = 1" not in ini:
    sys.exit("ini defaults missing")
cm = (ROOT / "CMakeLists.txt").read_text(encoding="utf-8", errors="replace")
if "src/occlmemo.cpp" not in cm:
    sys.exit("CMakeLists.txt does not build occlmemo.cpp")
print("wiring ok")
