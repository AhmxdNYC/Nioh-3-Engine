"""Builds and runs skip_loader_lock_test.c. An argument = another pattern_skip.h to test (the one before the fix must fail)."""
from pathlib import Path
import subprocess
import sys
import tempfile

HERE = Path(__file__).resolve().parent
with tempfile.TemporaryDirectory() as d:
    exe = Path(d) / "skip_loader_lock_test.exe"
    other = [f'-DPATTERN_SKIP_H="{Path(sys.argv[1]).resolve().as_posix()}"'] if len(sys.argv) > 1 else []
    r = subprocess.run([sys.executable, "-m", "ziglang", "cc", "-target", "x86_64-windows-gnu", "-O1", "-Wall", "-Wextra", "-Werror", *other,
                        str(HERE / "skip_loader_lock_test.c"), "-o", str(exe)], capture_output=True, text=True, errors="replace")
    if r.returncode == 0:
        r = subprocess.run([str(exe)], capture_output=True, text=True, errors="replace", timeout=60)
    print((r.stdout + r.stderr).strip())
sys.exit(r.returncode != 0)
