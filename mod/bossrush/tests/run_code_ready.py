r"""run_code_ready.py - Boss Rush starts only once the game's code is unpacked (shared/code_ready.h). Not a game test.

    py -I mod/bossrush/tests/run_code_ready.py [FOLDER]     FOLDER: another copy of mod/bossrush, to test its start instead
"""
import pathlib
import sys

HERE = pathlib.Path(__file__).resolve().parent
MOD = HERE.parent.parent
sys.path.insert(0, str(MOD / "shared" / "tests"))
from _code_ready import run_start  # noqa: E402

sys.exit(run_start(HERE, HERE.parent, "bossrush.cpp", "DWORD WINAPI Worker(LPVOID) {", "GrVerify();",
                   [*HERE.parent.rglob("*.h"), *HERE.parent.glob("*.cpp"), MOD / "common/rvas_gen.h"]))
