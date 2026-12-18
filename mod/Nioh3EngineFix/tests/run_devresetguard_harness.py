r"""run_devresetguard_harness.py - DeviceResetGuard offline test (../crash_guards/devresetguard.cpp + .asm, GitHub #215). Not a game test.

    py -I tests/run_devresetguard_harness.py [path/to/Nioh3.dump.exe]

Builds the harness and checks the guard installs only on the v2.02 watcher / RenderFrameBegin bytes, then runs the
patched sites: a failed display reset re-arms the game's own retry, frames with a torn-down device take the frame's
own exits, a later successful reset logs the recovery, and the give-up restores the frame sites.
Must end ALL PASSED.
"""
import os
import pathlib
import subprocess
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
REPO = ROOT.parent.parent
DUMP = sys.argv[1] if len(sys.argv) > 1 else str(REPO / "re" / "Nioh3.dump.exe")
OUT = ROOT / "build" / "devresetguardtest"
OUT.mkdir(parents=True, exist_ok=True)

setup = pathlib.Path(os.environ.get("N3_MSVC_SETUP", str(REPO / "tools" / "msvc" / "setup_x64.bat")))
pre = ('call "%s" >nul && ' % setup) if setup.exists() else ""
cmd = pre + (
    'ml64 /nologo /c /W3 /Fo"{o}\\devresetguard_caves.obj" "{s}\\..\\..\\crash_guards\\devresetguard.asm" && '
    'cl /nologo /O2 /MT /EHsc /std:c++17 /W4 /permissive- /DUNICODE /D_UNICODE "{t}\\devresetguard_harness.cpp" "{s}\\..\\..\\crash_guards\\devresetguard.cpp" '
    '/Fo"{o}\\\\" "{o}\\devresetguard_caves.obj" /Fe"{o}\\devresetguard_harness.exe" /link kernel32.lib user32.lib'
).format(o=OUT, t=ROOT / "tests", s=ROOT / "src")
r = subprocess.run('cmd /s /c "' + cmd + '"', capture_output=True, text=True)
if r.returncode:
    print(r.stdout[-4000:], r.stderr[-2000:])
    sys.exit("compile failed")
fails = []
# GH #224 (#190421): RfbSwapContext accepts WL's form at 4A5338 = `E8 rel32; 90`. WL must stay a 6-byte Kind::Call with
# callAt 0 (dllmain.cpp pads 1 byte with 90), or the guard is refused on every default install again.
import re as _re
_gen = (ROOT / "src" / "patches_gen.h").read_text(encoding="utf-8")
_wl = _re.search(r'\{ "WL", "WL", 0x[0-9A-Fa-f]+, (\d+), orig_WL, "[^"]*", \d+, Kind::Call, nullptr, Target::caveWL, (\d+),', _gen)
if not _wl or _wl.group(1) != "6" or _wl.group(2) != "0":
    fails.append("WL site is no longer a 6-byte call at 4A5338 with callAt 0: update RfbSwapContext's WL form (GH #224)")
if [ln for ln in r.stdout.splitlines() if "warning" in ln.lower()]:
    fails.append("compiler warnings:\n" + r.stdout)
r = subprocess.run([str(OUT / "devresetguard_harness.exe"), DUMP], capture_output=True, text=True, timeout=60)
print(r.stdout[-4000:])
if r.stderr:
    print(r.stderr[-2000:])
if not (r.returncode == 0 and "ALL OK" in r.stdout):
    fails.append("harness failed (exit %s)" % r.returncode)
if fails:
    print("FAILED:")
    for item in fails:
        print("  - " + item)
    sys.exit(1)
print("ALL PASSED")
