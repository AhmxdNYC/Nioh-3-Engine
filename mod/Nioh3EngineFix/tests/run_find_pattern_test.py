r"""run_find_pattern_test.py - FindPattern on an unparsed pattern (tests/find_pattern_test.cpp). Not a game test.

    py -I tests/run_find_pattern_test.py   -> "FIND PATTERN TEST: ALL OK"
"""
import pathlib
import subprocess
import sys

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
from _harness import ROOT, msvc_prefix  # noqa: E402

od = ROOT / "build" / "findpattern"
od.mkdir(parents=True, exist_ok=True)
exe = od / "find_pattern_test.exe"
cmd = msvc_prefix() + 'cl /nologo /O2 /MT /EHsc /std:c++17 /W4 /permissive- "{t}" "{p}" /Fo"{o}\\\\" /Fe"{e}" /link kernel32.lib'.format(
    t=ROOT / "tests" / "find_pattern_test.cpp", p=ROOT / "src" / "patcher.cpp", o=od, e=exe)
r = subprocess.run('cmd /s /c "' + cmd + '"', capture_output=True, text=True)
if r.returncode:
    print(r.stdout[-6000:], r.stderr[-2000:])
    sys.exit("compile failed")
sys.exit(subprocess.run([str(exe)]).returncode)
