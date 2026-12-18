r"""run_bootio_wccap_test.py - TSY's pool weight follows the WorkerCap really in force (M3 behaviour change 2). Not a game test.

    py -I tests/run_bootio_wccap_test.py [--source BOOTIO_CPP]   -> "BOOTIO WCCAP: ALL OK"

Builds tests/bootio_wccap_test.cpp (it #includes ../loading/bootio.cpp; with --source, e.g. the pre-fix bootio.cpp, that file
instead and PRE_FIX: no WcSettled) into build/wccaptest and runs it.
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
od = ROOT / "build" / "wccaptest"
od.mkdir(parents=True, exist_ok=True)
old = EfSrc(ROOT) / "_wccap_old_bootio.cpp"
if a.source:  # the old file next to the current headers
    old.write_bytes(a.source.read_bytes())
exe = od / "bootio_wccap_test.exe"
cmd = msvc_prefix() + 'cl /nologo /O2 /MT /EHsc /std:c++17 /W4 /permissive- {d} "{t}" /Fo"{o}\\\\" /Fe"{e}" /link kernel32.lib'.format(
    d="/DPRE_FIX" if a.source else "", t=ROOT / "tests" / "bootio_wccap_test.cpp", o=od, e=exe)
try:
    r = subprocess.run('cmd /s /c "' + cmd + '"', capture_output=True, text=True)
finally:
    if a.source:
        old.unlink()
if r.returncode:
    print(r.stdout[-6000:], r.stderr[-2000:])
    sys.exit("compile failed")
sys.exit(subprocess.run([str(exe)]).returncode)
