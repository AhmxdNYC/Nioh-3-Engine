r"""run_loadstats_harness.py - LoadStats (loadstats.cpp) live-patch logic on synthetic call sites. Not a game test.

    py -I tests/run_loadstats_harness.py      -> "LOADSTATS HARNESS: ALL OK"

Builds tests/loadstats_harness.cpp (it #includes ../loading/loadstats.cpp; MSVC: cl on PATH or ..\..\tools\msvc\setup_x64.bat,
same flags as build.bat) into build/lstest and runs it (_harness.py). Site bytes against the real exe: py -I re\scripts_load\ls_sites.py.
"""

import pathlib
import sys

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
from _harness import build_and_run  # noqa: E402

sys.exit(build_and_run('loadstats_harness', 'lstest'))
