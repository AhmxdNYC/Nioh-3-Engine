r"""run_readprobe_harness.py - ReadProbe + EP (readprobe.cpp) on a fake image: save thunk, cache thunk, event pool. Not a game test.

    py -I tests/run_readprobe_harness.py      -> "READPROBE HARNESS: ALL OK"

Builds tests/readprobe_harness.cpp (it #includes ../loading/readprobe.cpp; MSVC: cl on PATH or ..\..\tools\msvc\setup_x64.bat,
same flags as build.bat) into build/rptest and runs it (_harness.py). Site bytes against the real exe: py -I re\scripts_load\ls_sites.py.
"""

import pathlib
import sys

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
from _harness import build_and_run  # noqa: E402

sys.exit(build_and_run('readprobe_harness', 'rptest'))
