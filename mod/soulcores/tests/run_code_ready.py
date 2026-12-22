r"""run_code_ready.py - Soul Cores looks its game code up only once the game's code is unpacked (shared/code_ready.h). Not a game test.

    py -I mod/soulcores/tests/run_code_ready.py [FOLDER]     FOLDER: another copy of mod/soulcores, to test its start instead
"""
import pathlib
import sys

HERE = pathlib.Path(__file__).resolve().parent
MOD = HERE.parent.parent
sys.path.insert(0, str(MOD / "shared" / "tests"))
from _code_ready import run_start  # noqa: E402

sys.exit(run_start(HERE, HERE.parent, "forms.cpp", "DWORD WINAPI FormsInit(void*) {", "ResolveAll();",
                   [*HERE.parent.glob("*.*"), MOD / "common/rvas_gen.h"]))
