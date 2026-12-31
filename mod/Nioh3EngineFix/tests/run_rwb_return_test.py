r"""run_rwb_return_test.py - RWb never puts new code under a thread that comes back from a call (2.0.28 and before did). No game.

    py -I tests/run_rwb_return_test.py [EF_INSTALL_CPP PATCHES_JSON]     must end ALL PASSED; the two files: other versions to test

1. tests/rwb_return_test.cpp: the real installer while a thread is inside the called function; the old rewrite crashes there.
2. Engine Fix uses that installer, and the batch never writes RWb's bytes.
3. tools/patch_returns.py: no patch in patches.json breaks the rule, the old RWb patch does, and the decoder's edge cases.
"""
import json
import pathlib
import re
import sys

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
from _harness import ROOT, build_and_run  # noqa: E402
sys.path.insert(0, str(ROOT / "tools"))
import patch_returns as pr  # noqa: E402

bad = 0


def check(ok, msg):
    global bad
    if not ok:
        bad += 1
        print("FAIL:", msg)


installer, patches = (pathlib.Path(p) for p in (sys.argv[1:3] or [ROOT / "src" / "ef_install.cpp", ROOT / "patches.json"]))
code = re.sub(r"//[^\n]*", "", installer.read_text(encoding="utf-8"))
sites = json.loads(patches.read_text(encoding="utf-8"))["sites"]
rwb = [s for s in sites if s["group"] == "RWb"]
check(len(rwb) == 1 and rwb[0]["kind"] == "check", "patches.json: RWb is written by the batch, not only checked")
check("loadonly::InstallRwb(" in code and not re.search(r'(expOn|expGroup|\.on|\.group)\("RWb"', code), "ef_install.cpp installs RWb without the cave")
check(pr.check_sites(sites) == [], "patches.json: %s" % pr.check_sites(sites))

hx = lambda s: bytes.fromhex(s.replace(" ", ""))
OLD = {"id": "RWb", "kind": "bytes", "orig": "8B 95 A8 03 00 00 48 8B CD E8 0C 1E 47 FE FF C3 84 DB 75 08 33 C9",
       "new": "FF C3 84 DB 75 16 8B 95 A8 03 00 00 48 8B CD E8 06 1E 47 FE 33 C9"}
check(len(pr.check_sites([OLD])) == 1, "the old RWb patch is not refused")
check(len(pr.check_sites([dict(OLD, kind="jmp")])) == 1 and not pr.check_sites([dict(OLD, kind="check")]), "jmp over a call / check only")
check(not pr.check_sites([dict(OLD, new="90 90 90 90 90 90 90 90 90 E8 0C 1E 47 FE FF C3 84 DB 75 08 33 C9")]), "the same bytes after the call are fine")
for old, at in (("FF 15 00 00 00 00 85 C0", [6]), ("FF 90 00 01 00 00 90", [6]), ("41 FF 50 08 90", [4]), ("FF D0 90", [2]), ("E8 00 00 00 00", []),
                ("B8 E8 00 00 00 90", []), ("FF 25 00 00 00 00 90", []), ("48 8B 05 E8 00 00 00 FF 50 18 48 8B C8", [10]), ("90 FF 15 00 00", [])):
    check(pr.returns_inside(hx(old)) == at, "calls in %s: %s" % (old, pr.returns_inside(hx(old))))
try:
    pr.returns_inside(hx("06 90"))
    check(False, "an unknown instruction is guessed")
except pr.Unknown:
    pass

check(build_and_run("rwb_return_test", "rwbtest") == 0, "rwb_return_test")
print("FAILED (%d)" % bad if bad else "ALL PASSED")
sys.exit(1 if bad else 0)
