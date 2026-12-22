"""Offline build+run of ef_rows_preset_test.cpp: leaving a preset that stands in the ini keeps what it had turned on at the next start.
No game needed."""
import pathlib, subprocess, sys, tempfile
HERE = pathlib.Path(__file__).resolve().parent
SRC, PERF = HERE.parent / "src", HERE.parents[1] / "perf"
setup = HERE.parents[2] / "tools/msvc/setup_x64.bat"
with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as tmp:
    out = pathlib.Path(tmp)
    files = [HERE / "ef_rows_preset_test.cpp", PERF / "extraperf.cpp", SRC / "ef_rows.cpp", *sorted(SRC.glob("ef_rows_*.cpp"))]
    batch = out / "build.cmd"
    batch.write_text('@echo off\n' + (f'call "{setup}" >nul\nif errorlevel 1 exit /b 1\n' if setup.exists() else '') +
                     f'ml64 /nologo /c /Fo"{out / "caves.obj"}" "{PERF / "extraperf.asm"}"\nif errorlevel 1 exit /b 1\n'
                     'cl /nologo /EHsc /std:c++17 /W4 /permissive- /DUNICODE /D_UNICODE /D_CRT_SECURE_NO_WARNINGS ' + ' '.join(f'"{p}"' for p in files) +
                     f' /Fo"{out}\\\\" /Fe"{out / "preset.exe"}" /link "{out / "caves.obj"}"\nexit /b %errorlevel%\n')
    r = subprocess.run(["cmd.exe", "/d", "/c", str(batch)], capture_output=True, text=True)
    if r.returncode:
        print('\n'.join(l for l in r.stdout.splitlines() if 'error' in l)[:6000], r.stderr[-2000:])
        sys.exit("build failed")
    r = subprocess.run([str(out / "preset.exe"), str(out)], capture_output=True, text=True, timeout=400)
    print(r.stdout.strip(), r.stderr.strip())
sys.exit(r.returncode)
