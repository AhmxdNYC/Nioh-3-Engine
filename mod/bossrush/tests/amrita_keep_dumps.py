"""The place where a death costs the Amrita, on every game version there is a dump of: py -I amrita_keep_dumps.py AMRITA_KEEP_TEST_EXE [DUMP...]
The pattern in rvas.json finds it exactly once, and the real rm_amrita.cpp hooks it there and nothing else (amrita_keep_test.cpp Dump)."""
import pathlib
import subprocess
import sys

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[2] / "Nioh3EngineFix" / "tests"))
import _gamedump as gd  # noqa: E402

KEY = 0xE4993C
# the call, the game's question, the way past the penalty
WANT = {"2.02": "E49943 E45010 E4ABB4", "3.00.01": "F06923 F02B40 F07B94", "3.00.02": "F06923 F02B40 F07B94", "3.01.01": "F06B03 F02D20 F07D74"}

bad = 0
for img in gd.dumps(sys.argv[2:]):
    at = img.one(gd.RVAS[KEY]["pattern"], "death penalty")  # by its pattern on 2.02 too
    r = subprocess.run([sys.argv[1], str(img.path), "%X" % at], capture_output=True, text=True)
    ok = r.returncode == 0 and r.stdout.strip() == WANT[img.version] and at == img.grva(KEY)
    print(f"{img.version}: {'ok' if ok else 'FAILED'} {r.stdout.strip()}")
    bad += not ok
sys.exit(bad != 0)
