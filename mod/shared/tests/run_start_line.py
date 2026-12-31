"""Builds and runs start_line_test.inc as C and as C++ (zig, as the small mods are built)."""
from pathlib import Path
import subprocess
import sys
import tempfile

HERE = Path(__file__).resolve().parent
bad = 0
for tool, ext, std in (("cc", "c", "-std=gnu11"), ("c++", "cpp", "-std=c++17")):
    with tempfile.TemporaryDirectory() as d:
        src, exe = Path(d) / f"t.{ext}", Path(d) / "start_line_test.exe"
        src.write_text(f'#include "{(HERE / "start_line_test.inc").as_posix()}"\n')
        r = subprocess.run([sys.executable, "-m", "ziglang", tool, "-target", "x86_64-windows-gnu", "-O1", std, "-Wall", "-Wextra", "-Werror", "-Wno-unused-function",
                            str(src), "-o", str(exe)], capture_output=True, text=True, errors="replace")
        if r.returncode == 0:
            r = subprocess.run([str(exe)], capture_output=True, text=True, errors="replace")
        print(ext, (r.stdout + r.stderr).strip())
        bad |= r.returncode != 0
sys.exit(bad)
