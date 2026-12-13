r"""run_sonypad_test.py - SonyPad offline tests (src/sonypad.cpp, GitHub #223). Not a game test.

    py -I tests/run_sonypad_test.py [path/to/Nioh3.dump.exe]

1. The dump: patches.json SNY1 bytes at 435016 = E8 -> AE56F0, it is AE56F0's ONLY E8/E9 caller, and the bytes sonypad.cpp
   verifies (before / after the call, ScePadReadState head) match the dump.
2. Builds tests/sonypad_test.cpp (MSVC, asserts on) and runs it: sonypad_core::Filter blank / latch / pass cases.
3. sonypad.cpp compiles on its own with /W4 and no warnings.
Must end ALL PASSED.
"""
import json
import pathlib
import re
import struct
import subprocess
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
REPO = ROOT.parent.parent
DUMP = pathlib.Path(sys.argv[1]) if len(sys.argv) > 1 else REPO / "re" / "Nioh3.dump.exe"
if not DUMP.exists():
    DUMP = pathlib.Path(r"C:/Users/Ahmad Hamza/nioh3-engine/re/Nioh3.dump.exe")
OUT = ROOT / "build" / "sonypadtest"
OUT.mkdir(parents=True, exist_ok=True)
fails = []


def check(c, msg):
    if not c:
        fails.append(msg)
    return c


def hexbytes(s):
    return bytes(int(x, 16) for x in s.split())


# 1. dump checks
d = DUMP.read_bytes()
site = next(s for s in json.loads((ROOT / "patches.json").read_text(encoding="utf-8"))["sites"] if s["id"] == "SNY1")
rva, callee = int(site["rva"], 16), int(site["callee"], 16)
check(d[rva:rva + 5] == hexbytes(site["orig"]), "SNY1 orig bytes differ from the dump")
check(d[rva] == 0xE8 and rva + 5 + struct.unpack_from("<i", d, rva + 1)[0] == callee, "SNY1 is not a call to the callee")
callers = [m.start() for m in re.finditer(rb"[\xE8\xE9]", d)
           if m.start() + 5 <= len(d) and m.start() + 5 + struct.unpack_from("<i", d, m.start() + 1)[0] == callee]
check(callers == [rva], "ScePadReadState callers: %s (want only %X)" % ([hex(c) for c in callers], rva))
pat = site["pattern"].split()
rx = b"".join(b"." if t == "??" else re.escape(bytes([int(t, 16)])) for t in pat)
hits = [m.start() + site["offset"] for m in re.finditer(rx, d, re.S)]
check(hits == [rva], "SNY1 pattern hits %s" % [hex(h) for h in hits])
src = (ROOT / "src" / "sonypad.cpp").read_text(encoding="utf-8")


def arr(name):
    m = re.search(r"const uint8_t %s\[\] = \{([^}]*)\}" % name, src)
    return bytes(int(x, 16) for x in m.group(1).replace(",", " ").split())


check(d[rva - len(arr("kBefore")):rva] == arr("kBefore"), "kBefore differs from the dump")
check(d[rva + 5:rva + 5 + len(arr("kAfter"))] == arr("kAfter"), "kAfter differs from the dump")
check(d[callee:callee + len(arr("kCalleeHead"))] == arr("kCalleeHead"), "kCalleeHead differs from the dump")
check("0x435016" in src, "kSite not in sonypad.cpp")
check("0xAE56F0" in src, "kCallee not in sonypad.cpp")
# AE4910 writes buttons at +0 and the stick / trigger bytes at +4..+9 (layout in sonypad_core.h)
body = d[0xAE49C7:0xAE4A22]
for off in (4, 5, 6, 7, 8, 9):
    check(bytes([0x88, 0x4F, off]) in body, "AE4910 does not write ScePadData+%d with mov [rdi+%d], cl" % (off, off))
check(d[0xAE49C7:0xAE49C9] == b"\x89\x07", "AE4910 does not write the buttons dword at +0")

# 2 + 3. builds
setup = next((p for p in (REPO / "tools/msvc/setup_x64.bat", pathlib.Path(r"C:/Users/Ahmad Hamza/nioh3-engine/tools/msvc/setup_x64.bat"))
              if p.exists()), None)
batch = OUT / "build.cmd"
batch.write_text("@echo off\n" + (f'call "{setup}" >nul\nif errorlevel 1 exit /b 1\n' if setup else "") +
                 f'cl /nologo /Od /MT /EHsc /std:c++17 /W4 /WX /permissive- /UNDEBUG "{ROOT / "tests" / "sonypad_test.cpp"}" '
                 f'/Fo"{OUT}\\\\" /Fe"{OUT / "sonypad_test.exe"}" || exit /b 1\n'
                 f'cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /WX /permissive- /DNDEBUG /DUNICODE /D_UNICODE '
                 f'"{ROOT / "src" / "sonypad.cpp"}" /Fo"{OUT / "sonypad.obj"}" || exit /b 1\n')
r = subprocess.run(["cmd.exe", "/d", "/c", str(batch)], capture_output=True, text=True)
if not check(r.returncode == 0, "build failed"):
    print(r.stdout[-4000:], r.stderr[-2000:])
else:
    r = subprocess.run([str(OUT / "sonypad_test.exe")], capture_output=True, text=True, timeout=30)
    print(r.stdout.strip())
    check(r.returncode == 0 and "ALL OK" in r.stdout, "sonypad_test failed")

if fails:
    print("FAILED:")
    for f in fails:
        print("  - " + f)
    sys.exit(1)
print("ALL PASSED")
