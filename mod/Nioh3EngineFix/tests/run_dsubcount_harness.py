r"""run_dsubcount_harness.py - DSC DrawSubmit counter offline tests (../perf/dsubcount.cpp, #169579). Not a game test.

    py -I tests/run_dsubcount_harness.py [path/to/Nioh3.dump.exe]

1. Builds tests/dsubcount_harness.cpp + ../perf/dsubcount.cpp (MSVC, no warnings) and runs it: the command-stream classifier
   (nothing / only whole 0x3C tokens / anything else), default off, refusal on differing bytes and on an unknown build.
2. Dump: 1EAA5C is the only call of DrawSubmit 1D2F60 in the executable sections, it is E8 -> 1D2F60, r8 at the call is the
   material or the null of the cmove (4C 0F 44 C7), and DrawSubmit starts with the bytes dsubcount.cpp checks.
3. The 0x3C token is 16 bytes: 1D44F8 advances the stream pointer by 4 + 4 + 8.
Must end ALL PASSED.
"""
import sys as _efs_sys, pathlib as _efs_pl; _efs_sys.path.insert(0, str(_efs_pl.Path(__file__).resolve().parents[1] / "tools")); from ef_src import EfSrc  # src/ + feature folders (TASK #186944)
import pathlib
import re
import struct
import subprocess
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
REPO = ROOT.parent.parent
DUMP = pathlib.Path(sys.argv[1]) if len(sys.argv) > 1 else pathlib.Path(r"re\Nioh3.dump.exe")
OUT = ROOT / "build" / "dsubcounttest"
OUT.mkdir(parents=True, exist_ok=True)
fails = []


def check(c, msg):
    if not c:
        fails.append(msg)
    return c


setup = REPO / "tools" / "msvc" / "setup_x64.bat"
if not setup.exists():
    setup = pathlib.Path(r"tools\msvc\setup_x64.bat")
pre = ('call "%s" >nul && ' % setup) if setup.exists() else ""
cmd = pre + (
    'cl /nologo /O2 /MT /EHsc /std:c++17 /W4 /permissive- /DUNICODE /D_UNICODE "{t}\\dsubcount_harness.cpp" "{s}\\..\\..\\perf\\dsubcount.cpp" '
    '/Fo"{o}\\\\" /Fe"{o}\\dsubcount_harness.exe" /link kernel32.lib user32.lib'
).format(o=OUT, t=ROOT / "tests", s=EfSrc(ROOT))
r = subprocess.run('cmd /s /c "' + cmd + '"', capture_output=True, text=True)
if r.returncode:
    print(r.stdout[-4000:], r.stderr[-2000:])
    sys.exit("compile failed")
check(not [l for l in r.stdout.splitlines() if "warning" in l], "compiler warnings:\n" + r.stdout)
r = subprocess.run([str(OUT / "dsubcount_harness.exe")], capture_output=True, text=True, timeout=120)
print(r.stdout[-4000:])
check(r.returncode == 0 and "ALL OK" in r.stdout, "harness failed")

d = DUMP.read_bytes()
SITE, SUBMIT, VBSET = 0x1EAA5C, 0x1D2F60, 0x1D44F8
src = (ROOT / ".." / "perf" / "dsubcount.cpp").read_text(encoding="utf-8")
head = bytes(int(x, 16) for x in re.findall(r"0x([0-9A-F]{2})", src.split("kSubmitHead[] = {")[1].split("};")[0]))
check(len(head) == 29 and d[SUBMIT:SUBMIT + len(head)] == head, "DrawSubmit head bytes differ from the dump")
rel = struct.unpack_from("<i", d, SITE + 1)[0]
check(d[SITE] == 0xE8 and SITE + 5 + rel == SUBMIT, "1EAA5C is not E8 -> 1D2F60")
check(d[0x1EAA4D:0x1EAA51] == bytes.fromhex("4D0F44C7"), "cmove r8, r15 (material or null) not at 1EAA4D")
check(d[0x1EAA2F:0x1EAA32] == bytes.fromhex("4D8BC5"), "mov r8, r13 (material) not at 1EAA2F")
pe = struct.unpack_from("<I", d, 0x3C)[0]
nsec = struct.unpack_from("<H", d, pe + 6)[0]
sec = pe + 24 + struct.unpack_from("<H", d, pe + 20)[0]
calls = []
for i in range(nsec):
    s = sec + 40 * i
    vs, va = struct.unpack_from("<II", d, s + 8)
    if not struct.unpack_from("<I", d, s + 36)[0] & 0x20000000:
        continue
    j = d.find(b"\xE8", va, va + vs)
    while 0 <= j < va + vs - 5:
        if j + 5 + struct.unpack_from("<i", d, j + 1)[0] == SUBMIT:
            calls.append(j)
        j = d.find(b"\xE8", j + 1, va + vs)
check(calls == [SITE], "calls of 1D2F60: %s" % [hex(c) for c in calls])
# 1D44F8 emit: add qword [reg+3C40h], 4 ; ... 4 ; ... 8  (three advances of the stream pointer = 16 bytes per 0x3C token)
body = d[VBSET:VBSET + 219]
adv = [m for m in re.finditer(rb"[\x48\x49]\x83[\x80-\x87]\x40\x3C\x00\x00(.)", body, re.S)]
check([m.group(1)[0] for m in adv] == [4, 4, 8], "0x3C token advances in 1D44F8: %s" % [m.group(1)[0] for m in adv])

if fails:
    print("FAILED (%d):" % len(fails))
    for f in fails:
        print("  -", f)
    sys.exit(1)
print("ALL PASSED")
