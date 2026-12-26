"""Builds and runs input_calc_test.cpp: the rules of the Input tool. No game, no controller, no key.   py -I mod/tools/input/tests/run_input_calc.py"""
import pathlib
import shutil
import subprocess
import sys
import tempfile

HERE = pathlib.Path(__file__).resolve().parent
with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as tmp:
    exe = pathlib.Path(tmp) / "input_calc_test.exe"
    cxx = [shutil.which("g++")] if sys.platform != "win32" and shutil.which("g++") else [sys.executable, "-m", "ziglang", "c++"]
    r = subprocess.run([*cxx, "-std=c++17", "-O1", "-UNDEBUG", "-Wall", "-Wextra", "-Wno-unused-function", str(HERE / "input_calc_test.cpp"), "-o", str(exe)])
    sys.exit(r.returncode or subprocess.run([str(exe)], timeout=120).returncode)
