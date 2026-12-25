"""run_stagewait_harness.py - SJW (the stage worker sleeps on its flag), offline. Not a game test.

    py -I tests/run_stagewait_harness.py [dump ...]

Builds stagewait_harness.cpp with the real ../perf/stagewait.* and runs it. With dumps it also checks in each version that the four places name
one flag byte, that nothing else writes 0 to it, and that the game's own wait reads the worker count where SjwWait does.
"""
import pathlib
import re
import struct
import subprocess
import sys

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
from _gamedump import dumps

ROOT = pathlib.Path(__file__).resolve().parent.parent
PERF = ROOT.parent / "perf"
OUT = ROOT / "build" / "sjwtest"
OUT.mkdir(parents=True, exist_ok=True)
setup = ROOT.parent.parent / "tools" / "msvc" / "setup_x64.bat"
pre = f'call "{setup}" >nul && ' if setup.exists() else ""
cmd = (pre + f'ml64 /nologo /c /Fo"{OUT}\\caves.obj" "{PERF}\\stagewait.asm" && ml64 /nologo /c /Fo"{OUT}\\regs.obj" "{ROOT}\\tests\\stagewait_regs.asm" && '
       f'cl /nologo /O2 /MT /EHsc /std:c++17 /W4 /DSJW_TEST "{ROOT}\\tests\\stagewait_harness.cpp" "{PERF}\\stagewait.cpp" "{OUT}\\caves.obj" "{OUT}\\regs.obj" '
       f'/Fo"{OUT}\\\\" /Fe"{OUT}\\stagewait_harness.exe"')
r = subprocess.run('cmd /s /c "' + cmd + '"', capture_output=True, text=True)
if r.returncode:
    sys.exit("compile failed\n" + r.stdout + r.stderr)
bad = subprocess.run([str(OUT / "stagewait_harness.exe")], timeout=300).returncode != 0

for img in dumps(sys.argv[1:]):
    try:
        w, *clears = [img.site(s) for s in ("SJW1", "SJW2", "SJW3", "SJW4")]
    except LookupError as e:
        print(f"== {img.version}: SJW stays off ({e})")
        continue
    target = lambda end: end + img.i32(end - 4)
    flag = target(w + 12)
    run = target(w + 5)
    same = all(target(c + 6) == flag for c in clears)
    layout = (img[run + 0x16:run + 0x1A] == b"\x48\x8B\x71\x08" and img[run + 0x6B:run + 0x72] == b"\x4C\x8B\x86\x40\x04\x00\x00"
              and img[run + 0x83:run + 0x87] == b"\x41\x8B\x68\x28")
    # every xchg / mov of a byte at [flag]
    writes = set()
    for lo, hi in img.code:
        code = img[lo:hi]
        for m in re.finditer(rb"\x86[\x05\x0D\x15\x1D\x25\x2D\x35\x3D]|\x88[\x05\x0D\x15\x1D\x25\x2D\x35\x3D]|\xC6\x05", code, re.S):
            a, tail = lo + m.start(), 1 if m[0][0] == 0xC6 else 0
            if m.end() + 4 <= len(code) and a + 6 + tail + struct.unpack_from("<i", code, m.end())[0] == flag:
                writes.add(a)
    others = sorted(writes - set(clears))
    # the one other write is the set: xchg [flag],dil with edi = 1 (lea edi,[rbp+1], ebp = 0); 2.02: xchg [flag],bl with ebx = 1
    at = others[0] if len(others) == 1 else None
    one = {b"\x86\x3D": b"\x8D\x7D\x01", b"\x86\x1D": b"\x8D\x5D\x01"}.get(at and img[at:at + 2])
    good = same and layout and one is not None and one in img[at - 0x80:at] and (one[1] == 0x5D or img[at - 1:at] == b"\x40")
    print(f"{'ok  ' if good else 'FAIL'} {img.version}: wait {w:X}, flag {flag:X}, cleared at {', '.join(f'{c:X}' for c in clears)}, set at {', '.join(f'{a:X}' for a in others)}, worker count {layout}")
    bad |= not good
sys.exit(1 if bad else 0)
