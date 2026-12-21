r"""run_sentinel_test.py - decrypt-wait sentinels + FindPattern on an unparsed pattern (M3 behaviour change 3). Not a game test.

    py -I tests/run_sentinel_test.py [--source PATCHER_CPP]   -> "SENTINEL TEST: ALL OK"

Builds tests/sentinel_test.cpp with src/patcher.cpp (or --source, e.g. the pre-fix patcher.cpp: then only the
FindPattern part, NO_SENTINELS) into build/senttest and runs it.
"""
import sys as _efs_sys, pathlib as _efs_pl; _efs_sys.path.insert(0, str(_efs_pl.Path(__file__).resolve().parents[1] / "tools")); from ef_src import EfSrc  # src/ + feature folders (TASK #186944)
import argparse
import pathlib
import subprocess
import sys

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
from _harness import ROOT, msvc_prefix  # noqa: E402

ap = argparse.ArgumentParser(description=__doc__)
ap.add_argument("--source", type=pathlib.Path)
a = ap.parse_args()
od = ROOT / "build" / "senttest"
od.mkdir(parents=True, exist_ok=True)
patcher = a.source or EfSrc(ROOT) / "patcher.cpp"
if a.source:  # the old file next to the current headers
    cp = EfSrc(ROOT) / "_sentinel_old_patcher.cpp"
    cp.write_bytes(a.source.read_bytes())
    patcher = cp
exe = od / "sentinel_test.exe"
cmd = msvc_prefix() + 'cl /nologo /O2 /MT /EHsc /std:c++17 /W4 /permissive- {d} "{t}" "{p}" /Fo"{o}\\\\" /Fe"{e}" /link kernel32.lib'.format(
    d="/DNO_SENTINELS" if a.source else "", t=ROOT / "tests" / "sentinel_test.cpp", p=patcher, o=od, e=exe)
try:
    r = subprocess.run('cmd /s /c "' + cmd + '"', capture_output=True, text=True)
finally:
    if a.source:
        (EfSrc(ROOT) / "_sentinel_old_patcher.cpp").unlink()
if r.returncode:
    print(r.stdout[-6000:], r.stderr[-2000:])
    sys.exit("compile failed")
sys.exit(subprocess.run([str(exe)]).returncode)
