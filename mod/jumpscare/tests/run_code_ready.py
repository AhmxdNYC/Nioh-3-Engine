r"""run_code_ready.py - Jumpscare starts only once the game's code is unpacked (shared/code_ready.h). Not a game test.

    py -I mod/jumpscare/tests/run_code_ready.py [FOLDER]     FOLDER: another copy of mod/jumpscare, to test its start instead
"""
import pathlib
import sys

HERE = pathlib.Path(__file__).resolve().parent
MOD = HERE.parents[1]
sys.path.insert(0, str(MOD / "shared" / "tests"))
from _code_ready import run_start  # noqa: E402

sys.exit(run_start(HERE, HERE.parent, "jumpscare.c", "            installed = 1;  // one try per process: a refusal is logged once and the mod stays off", "GrVerify();",
                   [*HERE.parent.rglob("*.h"), *HERE.parent.glob("*.c*"), MOD / "common/rvas_gen.h"]))
