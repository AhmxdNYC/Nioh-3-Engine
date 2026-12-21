"""Offline build+run of fgstamp3_harness.cpp (FgStamp = 3 per-list GPU split, #168566). Needs a D3D12 GPU; no game."""
import pathlib, subprocess, sys
ROOT = pathlib.Path(__file__).resolve().parent.parent
REPO = ROOT.parent.parent
OUT = ROOT / "build" / "menutest-fgstamp3"
OUT.mkdir(parents=True, exist_ok=True)
setup = next((p for p in (REPO / "tools/msvc/setup_x64.bat", pathlib.Path(r"D:/nioh3-wt/rc-187/tools/msvc/setup_x64.bat")) if p.exists()), None)
srcs = " ".join(f'"{ROOT / s}"' for s in ("tests/fgstamp3_harness.cpp", "../perf/fgstamp.cpp"))
exe = OUT / "fgstamp3_harness.exe"
batch = OUT / "fgstamp3_build.cmd"
batch.write_text('@echo off\n' + (f'call "{setup}" >nul\nif errorlevel 1 exit /b 1\n' if setup else '') +
    f'cl /nologo /O2 /MT /EHsc /std:c++17 /W4 /permissive- /DUNICODE /D_UNICODE {srcs} /Fo"{OUT}\\\\" /Fe"{exe}" /link d3d12.lib kernel32.lib\nexit /b %errorlevel%\n')
r = subprocess.run(["cmd.exe", "/d", "/c", str(batch)], capture_output=True, text=True)
if r.returncode:
    print(r.stdout[-6000:], r.stderr[-2000:]); sys.exit("build failed")
r = subprocess.run([str(exe)], capture_output=True, text=True, timeout=120, cwd=str(OUT))
print(r.stdout.strip()[-3000:], r.stderr.strip()[-1000:])
sys.exit(r.returncode)
