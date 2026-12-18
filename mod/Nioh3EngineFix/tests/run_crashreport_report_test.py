r"""run_crashreport_report_test.py - menu Report snapshot of crashreport.cpp (M3 I-F15: it had no runner). Not a game test.

    py -I tests/run_crashreport_report_test.py      -> "ALL PASSED"

Builds tests/crashreport_report_test.cpp with crashreport.cpp and the crash-path units it links in a temp folder, copies
the shipped Nioh3EngineFix.ini (temp ini: the report reads and redacts it) and Nioh3Training.ini beside the exe (the
report reads the .ini files beside its module) and runs it. MSVC: cl on PATH, tools\msvc\setup_x64.bat or N3_MSVC_SETUP.
"""
import pathlib
import shutil
import subprocess
import sys
import tempfile

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
from _harness import ROOT, msvc_prefix  # noqa: E402

SRCS = ["tests/crashreport_report_test.cpp", "../crash_guards/crashreport.cpp", "../crash_guards/crashupload.cpp", "../crash_guards/crashblame.cpp",
        "../crash_guards/devremoved.cpp", "../input/inputlog.cpp"]
LIBS = "kernel32.lib user32.lib shell32.lib ole32.lib dxgi.lib psapi.lib version.lib bcrypt.lib winhttp.lib advapi32.lib"


def main(t: pathlib.Path) -> int:
    shutil.copyfile(ROOT / "Nioh3EngineFix.ini", t / "Nioh3EngineFix.ini")
    shutil.copyfile(ROOT.parent / "Nioh3Training" / "Nioh3Training.ini", t / "Nioh3Training.ini")
    exe = t / "crashreport_report_test.exe"
    cmd = msvc_prefix() + 'cl /nologo /O2 /MT /EHsc /std:c++17 /W4 /DUNICODE /D_UNICODE {s} /Fo"{o}\\\\" /Fe"{e}" /link {l}'.format(
        s=" ".join('"%s"' % (ROOT / s) for s in SRCS), o=t, e=exe, l=LIBS)
    r = subprocess.run('cmd /s /c "' + cmd + '"', capture_output=True, text=True, cwd=t)
    if r.returncode:
        print(r.stdout[-6000:], r.stderr[-2000:])
        sys.exit("compile failed")
    r = subprocess.run([str(exe), str(t / "Nioh3EngineFix.ini")], capture_output=True, text=True, cwd=t, timeout=120)
    print(r.stdout[-6000:], r.stderr[-3000:])
    print(f"exit code {r.returncode:#x}")
    return 0 if r.returncode == 0 and "ALL PASSED" in r.stdout else 1


if len(sys.argv) > 1:  # keep the build folder for debugging
    pathlib.Path(sys.argv[1]).mkdir(parents=True, exist_ok=True)
    sys.exit(main(pathlib.Path(sys.argv[1]).resolve()))
with tempfile.TemporaryDirectory(prefix="n3-crashreport-") as d:
    sys.exit(main(pathlib.Path(d)))
