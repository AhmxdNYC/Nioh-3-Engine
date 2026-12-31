"""Builds and runs card_pad_test.cpp: a result card gives A and the D-pad back when a fight begins. No game.   py -I mod/shared/tests/run_card_pad.py"""
import pathlib
import shutil
import subprocess
import sys
import tempfile

HERE = pathlib.Path(__file__).resolve().parent
with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as tmp:
    exe = pathlib.Path(tmp) / "card_pad_test.exe"
    cxx = [shutil.which("g++")] if sys.platform != "win32" and shutil.which("g++") else [sys.executable, "-m", "ziglang", "c++"]
    r = subprocess.run([*cxx, "-std=c++17", "-O1", "-Wall", "-Wextra", str(HERE / "card_pad_test.cpp"), "-o", str(exe)])
    sys.exit(r.returncode or subprocess.run([str(exe)], timeout=60).returncode)
