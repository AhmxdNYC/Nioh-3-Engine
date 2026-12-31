r"""run_aichainguard_harness.py - AiChainGuard offline test (../fps120/aichainguard.cpp, GitHub #95 / #30). Not a game test.

    py -I tests/run_aichainguard_harness.py [dump ...]

Builds tests/aichainguard_harness.cpp + ../fps120/aichainguard.cpp (MSVC) and runs it: the game's own vector<ptr>::assign (v2.02
310698..31075A) in every game dump, source list ending at a PAGE_NOACCESS page (#95: 190 rows, 114 readable).
Stock faults at v2.02 +31074A (child process); guard installs only on matching bytes and ini != 0; with the guard the copy ends
after 114 rows with the rows intact; intact lists and other faults are untouched. Must end ALL PASSED.
"""
import pathlib
import sys

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
from _harness import run_on_dumps  # noqa: E402

run_on_dumps("aichainguard_harness", ["fps120/aichainguard.cpp"], "aichainguardtest")
