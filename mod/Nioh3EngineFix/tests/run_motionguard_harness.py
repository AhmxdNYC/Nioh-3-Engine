r"""run_motionguard_harness.py - MotionGuard offline test (../crash_guards/motionguard.cpp, GitHub #143 / #144). Not a game test.

    py -I tests/run_motionguard_harness.py [dump ...]

Builds tests/motionguard_harness.cpp + ../crash_guards/motionguard.cpp (MSVC) and runs it: the game's own root-motion track lookup
(v2.02 48A150) and motion key walk (v2.02 A0BA8 + cold chunk 1930AFC) in every game dump. Stock faults like #144 (track
in freed memory) and #143 (key entry data null) in child processes; with the guard both return the game's own 'nothing'
result; intact data runs unchanged with no hit; other faults pass; ini 0 / changed bytes = not installed. Must end ALL PASSED.
"""
import pathlib
import sys

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
from _harness import run_on_dumps  # noqa: E402

run_on_dumps("motionguard_harness", ["crash_guards/motionguard.cpp"], "motionguardtest")
