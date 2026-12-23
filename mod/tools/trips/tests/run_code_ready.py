r"""run_code_ready.py - the Trips tool looks game addresses up for good only once the game's code is unpacked. Not a game test.

    py -I mod/tools/trips/tests/run_code_ready.py [FOLDER]     FOLDER: another copy of mod/tools/trips, to test its start instead
"""
import pathlib
import sys

HERE = pathlib.Path(__file__).resolve().parent
MOD = HERE.parents[2]
sys.path.insert(0, str(MOD / "shared" / "tests"))
from _code_ready import run_start  # noqa: E402

run_start(HERE, HERE.parent, "trips_tip.h", "static DWORD WINAPI TtWorker(LPVOID p) {", "if (!TtInstall())",
          [*HERE.parent.glob("*.*"), MOD / "common/rvas_gen.h"], test="tip_ready_test.cpp")
sys.exit(run_start(HERE, HERE.parent, "trips_svc.h", "static DWORD WINAPI TpWorker(LPVOID p) {", "g_tp_api.caps = TpCaps();",
                   [*HERE.parent.glob("*.*"), MOD / "common/rvas_gen.h"],
                   helpers=r"^static void TpTickInstall\(void\) \{\n.*?^\}\n"))
