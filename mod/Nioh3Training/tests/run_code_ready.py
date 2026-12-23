r"""run_code_ready.py - Training starts only once the game's code is unpacked (shared/code_ready.h). Not a game test.

    py -I mod/Nioh3Training/tests/run_code_ready.py [FOLDER]     FOLDER: another copy of mod/training, to test its start instead
"""
import pathlib
import sys

HERE = pathlib.Path(__file__).resolve().parent
MOD = HERE.parents[1]
sys.path.insert(0, str(MOD / "shared" / "tests"))
from _code_ready import run_start  # noqa: E402

sys.exit(run_start(HERE, MOD / "training", "training_pump.h", "    if (GetModuleHandleW(L\"Core.dll\") && N3ToolCore()) TrSvcPublish(N3ToolCore());  // training_svc.h; else the pump does it", "GrVerify();",
                   [*(MOD / "training").rglob("*.h"), MOD / "common/rvas_gen.h"]))
