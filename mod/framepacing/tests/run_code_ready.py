r"""run_code_ready.py - Frame Pacing starts only once the game's code is unpacked (shared/code_ready.h). Not a game test.

    py -I mod/framepacing/tests/run_code_ready.py [SOURCE]     SOURCE: another framepacing.cpp, to test its WaitDecrypted() instead
"""
import pathlib
import sys

HERE = pathlib.Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent.parent / "shared" / "tests"))
from _code_ready import run  # noqa: E402

sys.exit(run(HERE.parent, sys.argv[1] if len(sys.argv) > 1 else HERE.parent / "framepacing.cpp"))
