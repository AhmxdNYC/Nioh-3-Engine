r"""run_padguard_harness.py - PadListGuard offline tests (../crash_guards/padguard.cpp, GitHub #79 / #55). Not a game test.

    py -I tests/run_padguard_harness.py [dump ...]

1. tests/test_padguard.py against every 3.00 dump: table == dump == patches.json, `cmp node, head ; je exit` loop heads, no branch
   into the replaced bytes, node register dead at every exit, no walk of the five hosts missing.
2. Builds tests/padguard_harness.cpp + ../crash_guards/padguard.cpp (MSVC) and runs it: on copies of every 3.00 dump, Start() per ini /
   byte case; every site with node = 0 / head / other, stock vs patched (stop address, all GPRs, flags), counter + log line,
   rate limit, chained unwind from every jump of every cave.
Must end ALL PASSED.
"""
import pathlib
import subprocess
import sys

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
from _harness import ROOT, run_on_dumps  # noqa: E402

# -E -P, not -I: -I also drops the user site-packages, where capstone lives on machines that installed it with
# `pip install --user` (pc2), so test_padguard.py died on `import capstone` there. -E (no PYTHON* env) + -P (no script
# dir / cwd on sys.path) keep the planted-module protection that -I was for.
r = subprocess.run([sys.executable, "-E", "-P", str(ROOT / "tests" / "test_padguard.py")] + sys.argv[1:], capture_output=True, text=True)
print(r.stdout[-6000:], r.stderr[-2000:], flush=True)
run_on_dumps("padguard_harness", ["crash_guards/padguard.cpp"], "padguardtest", skip={"2.02": "the walk table holds the 3.00 code"},
             fails=["test_padguard.py failed"] if r.returncode else [])
