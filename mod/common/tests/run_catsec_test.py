"""Offline build+run of catsec_test.cpp (common/catsec.h: catalog rows as a page section, the provider side). No game needed."""
import pathlib, subprocess, sys, tempfile
HERE = pathlib.Path(__file__).resolve().parent
setup = HERE.parents[2] / "tools/msvc/setup_x64.bat"
with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as tmp:
    out = pathlib.Path(tmp)
    exe, batch = out / "catsec_test.exe", out / "build.cmd"
    batch.write_text('@echo off\n' + (f'call "{setup}" >nul\nif errorlevel 1 exit /b 1\n' if setup.exists() else '') +
                     f'cl /nologo /EHsc /std:c++17 /W4 /WX /DUNICODE /D_UNICODE "{HERE / "catsec_test.cpp"}" /Fo"{out}\\\\" /Fe"{exe}"\nexit /b %errorlevel%\n')
    r = subprocess.run(["cmd.exe", "/d", "/c", str(batch)], capture_output=True, text=True)
    if r.returncode:
        print(r.stdout[-6000:], r.stderr[-2000:])
        sys.exit("build failed")
    r = subprocess.run([str(exe)], capture_output=True, text=True, timeout=60)
    print(r.stdout.strip(), r.stderr.strip())
sys.exit(r.returncode)
