r"""run_hidpoll_harness.py - HidPollOnChange offline test (../input/hidpoll.cpp, board #747). Not a game test.

    py -I tests/run_hidpoll_harness.py [dump ...]

Builds the harness: finds the pad-thread sites by signature in every game dump,
refuses a changed image, and checks the wait logic (device wake, exit flag, pending slot, Sony open failure =
stock cadence, safety rescan, count-only mode), a real CM_Register_Notification, and Start() patching a copy.
Must end ALL PASSED.
"""
import pathlib
import sys

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
from _harness import run_on_dumps  # noqa: E402

run_on_dumps("hidpoll_harness", ["input/hidpoll.cpp"], "hidpolltest", libs="cfgmgr32.lib")
