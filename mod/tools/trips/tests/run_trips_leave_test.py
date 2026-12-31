"""Builds and runs trips_leave_test.c: when an arena trip is over, and what that means for the player's items and gear. No game.
    py -I mod/tools/trips/tests/run_trips_leave_test.py"""
import subprocess
import sys
import tempfile
from pathlib import Path

SRC = Path(__file__).resolve().parent / 'trips_leave_test.c'
with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as d:
    exe = Path(d) / 'trips_leave_test.exe'
    subprocess.run([sys.executable, '-m', 'ziglang', 'cc', '-target', 'x86_64-windows-gnu', '-mcx16', '-fms-extensions', '-Xclang',
                    '-fasync-exceptions', '-Wall', '-Wno-unused-function', str(SRC), '-o', str(exe), '-lgdi32'], check=True)
    run = subprocess.run([str(exe)], capture_output=True, text=True, errors='replace', timeout=120)
lines = [line for line in run.stdout.splitlines() if line.startswith(('-- ', 'FAIL', 'PASS'))]
print('\n'.join(lines))
if run.returncode or not lines or not lines[-1].startswith('PASS trips_leave_test'):
    raise SystemExit(run.returncode or 1)
