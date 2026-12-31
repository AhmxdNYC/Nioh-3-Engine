"""Builds and runs logprev_open_test.cpp (zig) in an empty folder."""
from pathlib import Path
import subprocess
import sys
import tempfile

HERE = Path(__file__).resolve().parent
with tempfile.TemporaryDirectory() as d:
    exe = Path(d) / "logprev_open_test.exe"
    r = subprocess.run([sys.executable, "-m", "ziglang", "c++", "-target", "x86_64-windows-gnu", "-O1", "-std=c++17", "-Wall", "-Werror",
                        str(HERE / "logprev_open_test.cpp"), "-o", str(exe)], capture_output=True, text=True, errors="replace")
    if r.returncode == 0:
        r = subprocess.run([str(exe)], cwd=d, capture_output=True, text=True, errors="replace")
    print((r.stdout + r.stderr).strip())
    sys.exit(r.returncode != 0)
