"""Offline test of the report top-5 sampler (sp.cpp light mode, #169553). No game. Builds with /W4 (a warning fails), runs the
test at the default 100 ms and at a 20 ms stress rate, prints the measured main-thread cost lines."""
import os
import pathlib
import subprocess
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
REPO = ROOT.parent.parent
OUT = ROOT / "build" / "sptoptest"
OUT.mkdir(parents=True, exist_ok=True)
setup = next((pathlib.Path(p) for p in (os.environ.get("N3_MSVC_SETUP", ""), REPO / "tools/msvc/setup_x64.bat",
    r"C:\nioh3-engine\tools\msvc\setup_x64.bat") if p and pathlib.Path(p).exists()), None)
exe = OUT / "sp_top_test.exe"
cmd = (f'cl /nologo /O2 /MT /EHsc /std:c++17 /W4 /permissive- /DUNICODE /D_UNICODE "{ROOT / "tests/sp_top_test.cpp"}" '
       f'"{ROOT / "src/sp.cpp"}" /Fo"{OUT}\\\\" /Fe"{exe}" /link kernel32.lib user32.lib')
batch = OUT / "build.cmd"
batch.write_text('@echo off\n' + (f'call "{setup}" >nul\n' if setup else '') + cmd + '\nexit /b %errorlevel%\n')
r = subprocess.run(["cmd.exe", "/d", "/c", str(batch)], capture_output=True, text=True)
if r.returncode or any("warning" in l for l in r.stdout.splitlines()):
    print(r.stdout[-4000:], r.stderr[-2000:])
    sys.exit("sp top test build failed or warned")
for ms in (100, 20):
    r = subprocess.run([str(exe), str(ms)], capture_output=True, text=True, timeout=120, cwd=str(OUT))
    print(r.stdout.strip())
    if r.returncode or "ALL PASSED" not in r.stdout:
        print(r.stderr)
        sys.exit(f"sp top test failed at {ms} ms")
print("SP TOP OK")
