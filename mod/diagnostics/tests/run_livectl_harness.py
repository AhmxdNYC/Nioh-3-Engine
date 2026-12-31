r"""run_livectl_harness.py - LiveCtl ([Debug] LiveCtl control file) with fake callbacks. Not a game test.

    py -I tests/run_livectl_harness.py

Builds tests/livectl_harness.cpp with the real ../livectl.cpp into build/livectltest and runs it. Must end
"ALL LIVECTL CHECKS OK".
"""
import pathlib
import subprocess
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
OUT = ROOT / "build" / "livectltest"
OUT.mkdir(parents=True, exist_ok=True)
setup = ROOT.parent.parent / "tools" / "msvc" / "setup_x64.bat"
pre = ('call "%s" >nul && ' % setup) if setup.exists() else ""
cmd = pre + (
    r'cl /nologo /O2 /MT /EHsc /std:c++17 /W4 /DUNICODE /D_UNICODE "{t}" "{s}" /Fo"{o}\\" /Fe"{o}\livectl_harness.exe" /link kernel32.lib user32.lib'
).format(o=OUT, s=ROOT / "livectl.cpp", t=ROOT / "tests" / "livectl_harness.cpp")
r = subprocess.run('cmd /s /c "' + cmd + '"', capture_output=True, text=True)
if r.returncode or "warning" in r.stdout:
    print(r.stdout[-4000:], r.stderr[-2000:])
    if r.returncode:
        sys.exit("compile failed")
sys.exit(subprocess.run([str(OUT / "livectl_harness.exe")], timeout=120).returncode)
