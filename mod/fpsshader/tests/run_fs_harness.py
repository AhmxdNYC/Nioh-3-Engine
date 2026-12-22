"""run_fs_harness.py - the built Nioh3FpsShaders.dll on the built Nioh3Pso.dll and a real D3D12 device of this PC. Not a game test.

    py -I mod/fpsshader/tests/run_fs_harness.py

Build mod/tools/pso and mod/fpsshader first. Checks: see fs_harness.cpp. Must end "ALL FS CHECKS OK".
"""
import pathlib
import shutil
import subprocess
import sys

ROOT = pathlib.Path(__file__).resolve().parents[1]
MOD = ROOT.parent
OUT = ROOT / "build" / "harness"
PSO, DLL = MOD / "tools/pso/build/Nioh3Pso.dll", ROOT / "build/Nioh3FpsShaders.dll"
for f in (PSO, DLL):
    if not f.exists():
        sys.exit("missing %s: build that module first" % f)
shutil.rmtree(OUT, ignore_errors=True)
(OUT / "mod").mkdir(parents=True)
shutil.copy(DLL, OUT / "mod")
shutil.copy(ROOT / "Nioh3FpsShaders.ini", OUT / "mod")
cmd = OUT / "build.cmd"
cmd.write_text(
    '@echo off\ncall "%s" >nul\nif errorlevel 1 exit /b 1\n' % (MOD.parent / "tools/msvc/setup_x64.bat")
    + 'cl /nologo /Od /EHsc /std:c++17 /W4 /DUNICODE /D_UNICODE "%s" /Fo"%s\\\\" /Fe"%s" /link d3d12.lib d3dcompiler.lib kernel32.lib\nexit /b %%errorlevel%%\n'
    % (ROOT / "tests/fs_harness.cpp", OUT, OUT / "fs_harness.exe"))
r = subprocess.run(["cmd.exe", "/d", "/c", str(cmd)], capture_output=True, text=True)
if r.returncode:
    print(r.stdout[-6000:], r.stderr[-2000:])
    sys.exit("build failed")
sys.exit(subprocess.run([str(OUT / "fs_harness.exe"), str(PSO), str(OUT / "mod" / DLL.name)], timeout=120).returncode)
