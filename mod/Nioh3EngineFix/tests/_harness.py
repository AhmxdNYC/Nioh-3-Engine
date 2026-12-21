r"""_harness.py - build-and-run helper shared by the single-.cpp harness runners (M3 I-F15).

    build_and_run("readfix_harness", "rftest")

Compiles tests/<name>.cpp (it #includes the module .cpp files it tests) with build.bat's flags into build/<out> and runs
it; returns the exit code (compile failure -> exit "compile failed"). MSVC: cl on PATH, or ..\..\tools\msvc\setup_x64.bat
in the repo, or the N3_MSVC_SETUP environment variable. Not a game test.
"""
import os
import pathlib
import subprocess
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent


def msvc_prefix() -> str:
    setup = ROOT.parent.parent / "tools" / "msvc" / "setup_x64.bat"
    if not setup.exists() and os.environ.get("N3_MSVC_SETUP"):
        setup = pathlib.Path(os.environ["N3_MSVC_SETUP"])
    return ('call "%s" >nul && ' % setup) if setup.exists() else ""


def build_and_run(name: str, out: str) -> int:
    od = ROOT / "build" / out
    od.mkdir(parents=True, exist_ok=True)
    exe = od / (name + ".exe")
    cmd = msvc_prefix() + (
        'cl /nologo /O2 /MT /GS /EHsc /std:c++17 /W4 /permissive- /DUNICODE /D_UNICODE "{t}" '
        '/Fo"{o}\\\\" /Fe"{e}" /link kernel32.lib'
    ).format(o=od, e=exe, t=ROOT / "tests" / (name + ".cpp"))
    r = subprocess.run('cmd /s /c "' + cmd + '"', capture_output=True, text=True)
    print(r.stdout[-6000:], r.stderr[-2000:])
    if r.returncode:
        sys.exit("compile failed")
    return subprocess.run([str(exe)]).returncode
