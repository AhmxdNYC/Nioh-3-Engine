r"""test_tables_every_version.py - every game address of every mod is found on each 3.00 game version we have a dump of.

    py -I mod/tests/test_tables_every_version.py

Runs tools/dlc2check/dlc2check.py on each dump. A place that moved is fine, one that is missing, ambiguous or has other code is not.
"""
import pathlib
import subprocess
import sys

MOD = pathlib.Path(__file__).resolve().parents[1]
sys.path.insert(0, str(MOD / "Nioh3EngineFix" / "tests"))
from _gamedump import dumps  # noqa: E402

found = [i for i in dumps() if i.version.startswith("3.00")]
if not found:
    print("SKIP: dumps not found")
    raise SystemExit(0)
bad = 0
for i in found:
    r = subprocess.run([sys.executable, "-I", str(MOD.parent / "tools" / "dlc2check" / "dlc2check.py"), "--dump", str(i.path), "--allow-moved"],
                       capture_output=True, text=True)
    lines = r.stdout.splitlines()
    print("%s: %s" % (i.version, lines[-1] if lines else r.stderr[-300:]))
    if r.returncode:
        bad += 1
        print("\n".join(x for x in lines if any(" %s " % s in x for s in ("MISSING", "AMBIG", "BYTES"))))
print("FAILED" if bad else "ALL OK")
raise SystemExit(bool(bad))
