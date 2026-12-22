"""Offline build+run of layer_tex_test.cpp (overlay layer textures on a WARP device). No game needed."""
import pathlib, subprocess, sys
ROOT = pathlib.Path(__file__).resolve().parent.parent
REPO = ROOT.parent.parent
OUT = ROOT / "build" / "menutest-layer_tex"
OUT.mkdir(parents=True, exist_ok=True)
setup = next((p for p in (REPO / "tools/msvc/setup_x64.bat", pathlib.Path(r"D:/nioh3-wt/rc-187/tools/msvc/setup_x64.bat")) if p.exists()), None)
exe = OUT / "layer_tex_test.exe"
batch = OUT / "layer_tex_build.cmd"
batch.write_text('@echo off\n' + (f'call "{setup}" >nul\nif errorlevel 1 exit /b 1\n' if setup else '') +
    f'cl /nologo /O2 /MT /EHsc /std:c++17 /W4 /WX /permissive- /DUNICODE /D_UNICODE /DNOMINMAX "{ROOT / "tests/layer_tex_test.cpp"}" /Fo"{OUT}\\\\" /Fe"{exe}" /link\nexit /b %errorlevel%\n')
r = subprocess.run(["cmd.exe", "/d", "/c", str(batch)], capture_output=True, text=True)
if r.returncode:
    print(r.stdout[-6000:], r.stderr[-2000:]); sys.exit("build failed")
r = subprocess.run([str(exe)], capture_output=True, text=True, timeout=60)
print(r.stdout.strip(), r.stderr.strip())
sys.exit(r.returncode)
