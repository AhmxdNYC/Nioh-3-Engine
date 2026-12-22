"""run_bootio_wccap_test.py - TSY's pool weight follows the WorkerCap really in force, and TSY / SH wait for unpacked code. Not a game test.

    py -I tests/run_bootio_wccap_test.py   -> "BOOTIO WCCAP: ALL OK"

Builds tests/bootio_wccap_test.cpp (it #includes ../bootio.cpp) into build/wccaptest and runs it (_harness.py).
"""
import pathlib
import sys

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
from _harness import build_and_run  # noqa: E402

sys.exit(build_and_run("bootio_wccap_test", "wccaptest"))
