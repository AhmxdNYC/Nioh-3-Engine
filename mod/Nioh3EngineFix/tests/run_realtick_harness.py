r"""run_realtick_harness.py - [VRR] RealTick offline test (perf/realtick_calc.h). Not a game test.
    py -I tests/run_realtick_harness.py      (from an MSVC x64 prompt; must end all PASS)
"""
import pathlib, subprocess, sys
ROOT = pathlib.Path(__file__).resolve().parent.parent
OUT = ROOT / "build" / "realticktest"
OUT.mkdir(parents=True, exist_ok=True)
exe = OUT / "realtick_test.exe"
subprocess.run(["cl", "/nologo", "/O2", "/EHsc", "/W4", "/WX", "/std:c++17", "/Fo" + str(OUT) + "\\", "/Fe" + str(exe),
                str(ROOT / "tests/realtick_test.cpp")], check=True)
sys.exit(subprocess.run([str(exe)]).returncode)
