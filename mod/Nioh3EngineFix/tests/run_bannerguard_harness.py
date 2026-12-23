r"""run_bannerguard_harness.py - BannerGuard offline test (../crash_guards/bannerguard.cpp, GitHub #213). Not a game test.

    py -I tests/run_bannerguard_harness.py [dump ...]

Builds the harness and checks on every 3.00 game dump that the area banner call (v2.02 3A291E) is retargeted to the guard only when the
site, text builder and area lookup bytes match, and that id 0 / unknown ids skip the text build.
Must end ALL PASSED.
"""
import pathlib
import sys

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
from _harness import run_on_dumps  # noqa: E402

run_on_dumps("bannerguard_harness", ["crash_guards/bannerguard.cpp"], "bannerguardtest", skip={"2.02": "the guard is written for the 3.00 code"})
