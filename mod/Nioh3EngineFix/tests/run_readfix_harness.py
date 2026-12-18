r"""run_readfix_harness.py - RC read cache + AQ async reads + TSY/SH (readfix.cpp) against the real ReadFile, 8 threads. Not a game test.

    py -I tests/run_readfix_harness.py      -> "READFIX HARNESS: ALL OK"

Builds tests/readfix_harness.cpp (it #includes ../loading/readprobe.cpp + ../loading/readfix.cpp; MSVC: cl on PATH or ..\..\tools\msvc\setup_x64.bat,
same flags as build.bat) into build/rftest and runs it (_harness.py). Site bytes against the real exe: py -I re\scripts_load\ls_sites.py.
"""

import pathlib
import sys

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
from _harness import build_and_run  # noqa: E402

sys.exit(build_and_run('readfix_harness', 'rftest'))
