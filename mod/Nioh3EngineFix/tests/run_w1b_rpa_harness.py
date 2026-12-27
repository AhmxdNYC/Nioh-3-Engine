"""run_w1b_rpa_harness.py - W1B / RPA caves (../perf/drawprep.asm) against the original bytes of every 3.00 game image that is there
(_gamedump.py: NIOH3_DUMP_30002, NIOH3_DUMP_30001, else the usual folders; none = "SKIP: dumps not found"). Not a game test.

    py -I tests/run_w1b_rpa_harness.py [dump ...]            all checks, each image must end ALL PASSED
    py -I tests/run_w1b_rpa_harness.py --derive [dump]       print the RPA copy ranges (tools/gen_rpa_copy.py reads them)

2.02 has these functions at other addresses and is left out. See w1b_rpa_harness.cpp.
"""
import contextlib
import pathlib
import sys

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
from _gamedump import dumps
from _harness import build_and_run_caves

derive = "--derive" in sys.argv
with contextlib.redirect_stdout(sys.stderr if derive else sys.stdout):  # --derive: only the ranges on stdout
    found = dumps([a for a in sys.argv[1:] if a != "--derive"])
images = [i for i in found if i.version != "2.02"]
if found and not images:
    print("SKIP: dumps not found for 3.00 (only 2.02 is here)", file=sys.stderr if derive else sys.stdout)
if derive and not images:
    sys.exit("FAILED: --derive needs a 3.00 dump")
bad = 0
for img in images[:1] if derive else images:
    if not derive:
        print(f"{img.version}:")
    bad += build_and_run_caves("w1b_rpa_harness", "w1btest", "drawprep", [str(img.path), "--at", "%X" % img.site("W1"), "%X" % img.site("RPA")] + ["--derive"] * derive) != 0
sys.exit(1 if bad else 0)
