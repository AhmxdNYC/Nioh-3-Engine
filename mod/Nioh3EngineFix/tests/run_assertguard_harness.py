r"""run_assertguard_harness.py - AssertGuard offline test (../crash_guards/assertguard.cpp, GitHub #153). Not a game test.

    py -I tests/run_assertguard_harness.py [dump ...]

Builds the harness and checks on every game dump that the assert logger's debug break (v2.02 int3 at 18CBDF7) is continued past only when the
logger bytes are intact, the game's message reaches the log, and every other breakpoint is passed on.
Must end ALL PASSED.
"""
import pathlib
import sys

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
from _harness import run_on_dumps  # noqa: E402

run_on_dumps("assertguard_harness", ["crash_guards/assertguard.cpp"], "assertguardtest")
