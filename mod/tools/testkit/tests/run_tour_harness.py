r"""run_tour_harness.py - Tour mode offline tests (tour_core.h, tour.cpp). Not a game test.

    py -I tests/run_tour_harness.py

1. Builds tour_harness.cpp + tour.cpp and runs it: TourList parsing, resume file (crash point / crash load / stall / second pass),
   farthest-point sampling, frame-time p50/p99, save-path match, and the real thunk bytes: SB1 blocked = al 1 + *err 0 + writer not
   called, SB2 blocked = al 1; switch off = the original runs with every argument.
2. The ini documents the keys (Tour = 0 by default); the built-in list has 15 missions, all in notes\missions.csv when that is there.
The tour from start to end, its save block on the game code and its services: run_testkit_harness.py. The addresses: test_tk_sites.py.
Must end ALL PASSED.
"""
import csv
import pathlib
import re
import subprocess
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
REPO = ROOT.parents[2]
OUT = ROOT / "build" / "tourtest"
OUT.mkdir(parents=True, exist_ok=True)
fails = []


def check(c, msg):
    if not c:
        fails.append(msg)
    return c


setup = REPO / "tools" / "msvc" / "setup_x64.bat"
pre = ('call "%s" >nul && ' % setup) if setup.exists() else ""
cmd = pre + (
    'cl /nologo /O2 /MT /EHsc /std:c++17 /W4 /permissive- /DUNICODE /D_UNICODE "{r}\\tests\\tour_harness.cpp" "{r}\\tour.cpp" '
    '/Fo"{o}\\\\" /Fe"{o}\\tour_harness.exe" /link kernel32.lib user32.lib'
).format(o=OUT, r=ROOT)
r = subprocess.run('cmd /s /c "' + cmd + '"', capture_output=True, text=True)
if r.returncode:
    print(r.stdout[-4000:], r.stderr[-2000:])
    sys.exit("compile failed")
warn = [ln for ln in r.stdout.splitlines() if "warning" in ln]
check(not warn, "compiler warnings: %s" % warn[:3])
r = subprocess.run([str(OUT / "tour_harness.exe")], capture_output=True, text=True, timeout=300)
print(r.stdout.strip())
check(r.returncode == 0 and "ALL PASSED" in r.stdout, "harness failed")

src = (ROOT / "tour.cpp").read_text(encoding="utf-8")
ini = (ROOT / "Nioh3TestKit.ini").read_text(encoding="utf-8")
for k in ["Tour"] + sorted(set(re.findall(r'L"(Tour\w+)"', src))):
    check(re.search(r"^%s =" % k, ini, re.M), "ini misses %s" % k)
check(re.search(r"^Tour = 0$", ini, re.M), "ini default is not Tour = 0")
builtin = [int(k) for k in re.findall(r'^\s*"(\d+)\s+#', src, re.M)]
check(len(builtin) == 15, "built-in list has %d entries (want 15)" % len(builtin))
mcsv = REPO / "notes" / "missions.csv"
if mcsv.is_file():
    keys = {int(x["mission_key_u16(+158)"]): x for x in csv.DictReader(mcsv.open(encoding="utf-8"))}
    for k in builtin:
        check(k in keys and keys[k]["class"] == "main", "built-in key %d is not a main mission" % k)
else:
    print("mission table: SKIP (notes\\missions.csv is not in this checkout)")

if fails:
    for f in fails:
        print("FAIL:", f)
    sys.exit(1)
print("ALL PASSED (harness + ini)")
