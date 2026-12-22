r"""run_code_ready.py - the menu looks its game addresses up only once the game's code is unpacked (shared/code_ready.h). Not a game test.

    py -I mod/tools/menu/tests/run_code_ready.py [SOURCE]     SOURCE: another menu_main.cpp, to test its WaitDecrypted() instead
"""
import pathlib
import sys

HERE = pathlib.Path(__file__).resolve().parent
MOD = HERE.parent.parent.parent
sys.path.insert(0, str(MOD / "shared" / "tests"))
from _code_ready import done, run_dumps, run_wait  # noqa: E402

MENU = HERE.parent
run_wait(MENU, sys.argv[1] if len(sys.argv) > 1 else MENU / "menu_main.cpp")
run_dumps("menu", [MENU / "rvas_gen.h", MENU / "menu.cpp", MENU / "sonypad.cpp", *MENU.glob("*.h"), *(MENU / "menu").glob("*.h"), *(MOD / "overlay").rglob("*.h")], 15)
sys.exit(done("menu"))
