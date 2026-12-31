r"""run_one_code_ready.py - Boss Rematch looks its game code up only once the game's code is unpacked (shared/code_ready.h). Not a game test.

    py -I mod/bossrush/tests/run_one_code_ready.py [FOLDER]     FOLDER: another copy of mod/bossrush/one, to test its start instead
"""
import pathlib
import sys

HERE = pathlib.Path(__file__).resolve().parent
MOD = HERE.parent.parent
sys.path.insert(0, str(MOD / "shared" / "tests"))
from _code_ready import run_start  # noqa: E402

sys.exit(run_start(HERE, MOD / "bossrush" / "one", "main.cpp", "DWORD WINAPI Init(void*) {", "ResolveAll();",
                   [*(MOD / "bossrush" / "one").rglob("*.*")], test="one_code_ready_test.cpp"))
