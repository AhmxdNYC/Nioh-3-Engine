"""run_shortdeath_harness.py - ShortDeath and SkipStartLogos installed by their own code into every game image that is there. ShortDeath's patched
wait then runs frame by frame: 0.5 s after the player's own defeat, the game's 2.0 s in every other case. Of SkipStartLogos: the one call it
changes and nothing else. Not a game test.

    py -I mod/skiploadprompt/tests/run_shortdeath_harness.py [dump ...]
"""
import pathlib
import sys

HOME = pathlib.Path(__file__).resolve().parents[1]
sys.path.insert(0, str(HOME.parent / "Nioh3EngineFix" / "tests"))
from _harness import run_on_dumps  # noqa: E402

run_on_dumps("shortdeath_harness", ["skiploadprompt/shortdeath.asm", "skiploadprompt/startskip.cpp"], "sdtest", home=HOME, gamerva="slp_gamerva.cpp")
