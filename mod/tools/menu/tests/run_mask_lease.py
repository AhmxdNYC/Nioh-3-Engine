"""Builds and runs mask_lease_test.cpp: who hides which pad button from the game. No game.   py -I mod/tools/menu/tests/run_mask_lease.py"""
import pathlib
import shutil
import subprocess
import sys
import tempfile

HERE = pathlib.Path(__file__).resolve().parent
with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as tmp:
    exe = pathlib.Path(tmp) / "mask_lease_test.exe"
    cxx = [shutil.which("g++")] if sys.platform != "win32" and shutil.which("g++") else [sys.executable, "-m", "ziglang", "c++"]
    r = subprocess.run([*cxx, "-std=c++17", "-O1", "-Wall", "-Wextra", str(HERE / "mask_lease_test.cpp"), "-o", str(exe)])
    sys.exit(r.returncode or subprocess.run([str(exe)], timeout=60).returncode)
