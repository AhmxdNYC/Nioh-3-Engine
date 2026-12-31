r"""run_code_ready.py - The Combat tool starts only once the game's code is unpacked (shared/code_ready.h). Not a game test.

    py -I mod/tools/combat/tests/run_code_ready.py [FOLDER]     FOLDER: another copy of mod/tools/combat, to test its start instead
"""
import pathlib
import sys

HERE = pathlib.Path(__file__).resolve().parent
MOD = HERE.parents[2]
sys.path.insert(0, str(MOD / "shared" / "tests"))
from _code_ready import run_start  # noqa: E402

sys.exit(run_start(HERE, HERE.parent, "combat.c", "static DWORD WINAPI CbReadyThread(LPVOID p) {", "GrVerify();",
                   [*HERE.parent.rglob("*.h"), *HERE.parent.glob("*.c*"), MOD / "common/rvas_gen.h"]))
