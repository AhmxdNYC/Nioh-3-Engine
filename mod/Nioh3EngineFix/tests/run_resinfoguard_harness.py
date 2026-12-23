r"""run_resinfoguard_harness.py - ResInfoGuard offline test (../crash_guards/resinfoguard.cpp, GitHub #145). Not a game test.

    py -I tests/run_resinfoguard_harness.py [dump ...]

Builds the harness and checks on every game dump that the header-mismatch branch (v2.02 2E0384) is retargeted onto the
reader's own false return (xor al, al at v2.02 1912378) only when the assert cold block is intact.
Must end ALL PASSED.
"""
import pathlib
import sys

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
from _harness import run_on_dumps  # noqa: E402

run_on_dumps("resinfoguard_harness", ["crash_guards/resinfoguard.cpp"], "resinfoguardtest")
