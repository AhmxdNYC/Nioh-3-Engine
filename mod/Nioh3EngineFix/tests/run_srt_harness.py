r"""run_srt_harness.py - SRT (../perf/cbvupload.cpp SrtCall) against the game's own SynFlushSrvTables (v2.02 118C10) and
ShaderVisibleDescRingAlloc (v2.02 1192B0) from every game dump, relocated into the test process. Not a game test. Must end ALL PASSED.

    py -I tests/run_srt_harness.py [dump ...]
"""
import pathlib
import sys

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
from _harness import run_on_dumps  # noqa: E402

run_on_dumps("srt_harness", ["perf/cbvupload.cpp", "perf/cbvstage.cpp"], "srttest", defines="/DCBU_HARNESS")
