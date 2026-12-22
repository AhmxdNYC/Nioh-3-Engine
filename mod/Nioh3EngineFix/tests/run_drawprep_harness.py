"""run_drawprep_harness.py - DQ / P1E7 caves (../perf/drawprep.asm) against the original game instructions. Not a game test.

    py -I tests/run_drawprep_harness.py [dump ...]     must end ALL PASSED

The original bytes come from patches.json and are compared with every game image that is there (_gamedump.py). The caves use the
registers of the 3.00 code, so 2.02 has no P1E7 site (drawprep.cpp skips it there). See drawprep_harness.cpp.
"""
import pathlib
import sys

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
from _gamedump import SITES, dumps
from _harness import build_and_run_caves

orig = {sid: bytes.fromhex(SITES[sid]["orig"].replace(" ", "")) for sid in ("DQ", "P1E7")}
bad = 0
for img in dumps(sys.argv[1:]):
    for sid, want in orig.items():
        if img.version == "2.02" and sid == "P1E7":
            if img[0x1E72C6:0x1E72C6 + len(want)] == want:  # where drawprep.cpp looks on 2.02
                bad += 1
                print("FAIL 2.02: the old texture loop passes for the 3.00 one")
            continue
        at = img.site(sid)
        if img[at:at + len(want)] != want:
            bad += 1
            print(f"FAIL {img.version}: {sid} at {at:X} is {img[at:at + len(want)].hex(' ')}, not {want.hex(' ')}")
rc = build_and_run_caves("drawprep_harness", "dptest", "drawprep", [orig["DQ"].hex(), orig["P1E7"].hex()])
sys.exit(1 if bad else rc)
