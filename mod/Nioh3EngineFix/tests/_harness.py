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


def build_and_run_caves(name: str, out: str, asm: str, args: list[str]) -> int:
    """tests/<name>.cpp with the real ../perf/<asm>.asm and drawprep_harness.asm (RunCave). A crash returns 1, with a line that says
    so: as an exit code it is negative for cmd, which a test for '1 or more' takes for a pass."""
    od = ROOT / "build" / out
    od.mkdir(parents=True, exist_ok=True)
    exe = od / (name + ".exe")
    objs = []
    cmd = msvc_prefix()
    for src in (ROOT.parent / "perf" / (asm + ".asm"), ROOT / "tests" / "drawprep_harness.asm"):
        objs.append(od / (src.stem + "_asm.obj"))
        cmd += f'ml64 /nologo /c /W3 /Fo"{objs[-1]}" "{src}" && '
    cmd += f'cl /nologo /O2 /MT /EHsc /std:c++17 /W4 "{ROOT / "tests" / (name + ".cpp")}" ' + " ".join(f'"{o}"' for o in objs)
    cmd += f' /Fo"{od}\\\\" /Fe"{exe}" /link kernel32.lib'
    r = subprocess.run('cmd /s /c "' + cmd + '"', capture_output=True, text=True)
    if r.returncode:
        print(r.stdout[-6000:], r.stderr[-2000:])
        sys.exit("compile failed")
    sys.stdout.flush()
    rc = subprocess.run([str(exe)] + args).returncode & 0xFFFFFFFF
    if rc >= 0x80000000:
        print(f"FAILED: {name} CRASHED ({rc:08X})")
        return 1
    return rc


def dump_202() -> str:
    """The path of the 2.02 dump, for a test whose stock side is 2.02 machine code; without it the SKIP line and the end of the process."""
    from _gamedump import dumps

    for img in dumps(sys.argv[1:] if all(pathlib.Path(a).is_file() and a.lower().endswith(".exe") for a in sys.argv[1:]) else []):
        if img.version == "2.02":
            sys.stdout.flush()
            return str(img.path)
    print("SKIP: dumps not found: this test needs the 2.02 one")
    sys.exit(0)


def run_on_dumps(name: str, sources: list[str], out: str, libs: str = "", defines: str = "", skip: dict[str, str] | None = None, timeout: int = 180,
                 fails: list[str] | None = None, home: pathlib.Path = ROOT, gamerva: str = "src/gamerva.cpp") -> None:
    """tests/<name>.cpp (it uses dump_image.h) + the mod sources under mod/ (.cpp / .asm), run on every private game dump _gamedump.py
    finds, or on those named on the command line. skip: version -> why that version is left out. fails: what the runner found
    itself. home: the folder of another mod with its own tests/<name>.cpp, gamerva: its pattern table's .cpp in there. Ends the process: 'ALL PASSED', 'FAILED:' or, without a dump, only the SKIP line of dumps()."""
    from _gamedump import dumps

    fails = list(fails or [])
    imgs = dumps(sys.argv[1:])
    od = home / "build" / out
    od.mkdir(parents=True, exist_ok=True)
    exe = od / (name + ".exe")
    cmd = msvc_prefix()
    objs = []
    cpps = [home / "tests" / (name + ".cpp"), home / gamerva]
    for src in (ROOT.parent / s for s in sources):
        if src.suffix == ".asm":
            objs.append(od / (src.stem + "_asm.obj"))
            cmd += f'ml64 /nologo /c /W3 /Fo"{objs[-1]}" "{src}" && '
        else:
            cpps.append(src)
    files = " ".join(f'"{p}"' for p in cpps + objs)
    cmd += (f'cl /nologo /O2 /MT /EHsc /std:c++17 /W4 /permissive- /DUNICODE /D_UNICODE {defines} {files} /Fo"{od}\\\\" /Fe"{exe}" '
            f'/link kernel32.lib user32.lib {libs}')
    r = subprocess.run('cmd /s /c "' + cmd + '"', capture_output=True, text=True)
    if r.returncode:
        print(r.stdout[-6000:], r.stderr[-2000:])
        sys.exit("compile failed")
    if [ln for ln in r.stdout.splitlines() if "warning" in ln.lower()]:
        fails.append("compiler warnings:\n" + r.stdout)
    ran = 0
    for img in imgs:
        if img.version in (skip or {}):
            print("%s: left out (%s)" % (img.version, skip[img.version]))
            continue
        ran += 1
        r = subprocess.run([str(exe), str(img.path)], capture_output=True, text=True, errors="replace", timeout=timeout)
        print("== %s\n%s%s" % (img.version, r.stdout[-8000:], r.stderr[-2000:]))
        if r.returncode or not ("ALL OK" in r.stdout or "ALL PASSED" in r.stdout):
            fails.append("%s: harness failed (exit %s)" % (img.version, r.returncode))
    if fails:
        print("FAILED:")
        for f in fails:
            print("  - " + f)
        sys.exit(1)
    if ran:
        print("ALL PASSED")
    elif imgs:
        print("SKIP: dumps not found: none of a version this test is for")
    sys.exit(0)
