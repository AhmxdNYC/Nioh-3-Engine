r"""run_applybatch_uncertain_test.py - ApplyBatch's failure line reads the group's own publication flag (M3 behaviour
change 7). Not a game test.

    py -I tests/run_applybatch_uncertain_test.py [--source DLLMAIN_CPP]   -> "APPLYBATCH UNCERTAIN: ALL OK"

Cuts struct MWInstallDiag and ApplyBatch out of src/ef_patch.cpp (or --source, e.g. the pre-fix file) into
tests/applybatch_uncertain_test.cpp (stub writers that fail with the publication uncertain or not), builds it into
build/abutest and runs it.
"""
import sys as _efs_sys, pathlib as _efs_pl; _efs_sys.path.insert(0, str(_efs_pl.Path(__file__).resolve().parents[1] / "tools")); from ef_src import EfSrc  # src/ + feature folders (TASK #186944)
import argparse
import pathlib
import subprocess
import sys

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
from _harness import ROOT, msvc_prefix  # noqa: E402

ap = argparse.ArgumentParser(description=__doc__)
ap.add_argument("--source", type=pathlib.Path, default=EfSrc(ROOT) / "ef_patch.cpp")
a = ap.parse_args()


def cut(text: str, start: str) -> str:
    i = text.index(start)
    return text[i:text.index("\n}", i) + 3]


src = a.source.read_text(encoding="utf-8").replace("\r\n", "\n")
diag = cut(src, "struct MWInstallDiag {")
batch = cut(src, "bool ApplyBatch(const char* name,")
tmpl = (ROOT / "tests" / "applybatch_uncertain_test.cpp").read_text(encoding="utf-8")
od = ROOT / "build" / "abutest"
od.mkdir(parents=True, exist_ok=True)
cpp = od / "applybatch_uncertain_test.cpp"
cpp.write_text(tmpl.replace("// MWINSTALLDIAG", diag).replace("// APPLYBATCH", batch), encoding="utf-8")
exe = od / "applybatch_uncertain_test.exe"
cmd = msvc_prefix() + 'cl /nologo /O2 /MT /EHsc /std:c++17 /W4 /permissive- /I"{inc}" "{c}" /Fo"{o}\\\\" /Fe"{e}" /link kernel32.lib'.format(
    inc=EfSrc(ROOT), c=cpp, o=od, e=exe)
r = subprocess.run('cmd /s /c "' + cmd + '"', capture_output=True, text=True)
if r.returncode:
    print(r.stdout[-6000:], r.stderr[-2000:])
    sys.exit("compile failed")
sys.exit(subprocess.run([str(exe)]).returncode)
