r"""run_code_ready.py - the GameState tool looks for its places only once the game's code is unpacked (shared/code_ready.h). Not a game test.

    py -I mod/tools/gamestate/tests/run_code_ready.py [FOLDER]     FOLDER: another copy of mod/tools/gamestate, to test it instead
"""
import pathlib
import sys

HERE = pathlib.Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parents[2] / "shared" / "tests"))
from _code_ready import run_start  # noqa: E402

sys.exit(run_start(HERE, HERE.parent, "gamestate.c", "static DWORD WINAPI SearchThread(LPVOID arg) {", "LogSearch(", HERE.parent.glob("*.*"), least=8,
                   whole_line=True, helpers=r"^static void GrLog\([^\n]*\}\n|^static (?:int FindSite|void GrLog)\(.*?^\}\n"))
