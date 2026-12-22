r"""run_wkgate_harness.py - WK wake gate offline tests (src/wkgate.asm, #183411 lost-wake fix). Not a game test.

    py -I tests/run_wkgate_harness.py [path/to/Nioh3.dump.exe]

1. Builds tests/wkgate_harness.cpp + src/wkgate.asm + tests/wkgate_regs.asm (MSVC, no warnings) and runs it. Must print ALL OK.
2. Dump (game 3.00.02, the build patches.json is written for): the encodings the re-check relies on are still there (all three
   pushes: head CAS before the bit CAS, head array at worker+418h, bitmap at worker+448h; pop: empty head = qword 0 via
   `test rcx,rcx`, the bit cleared before the head is re-checked) and the WK site bytes match patches.json. Must end ALL PASSED.
   Without the dump it prints "SKIP: dumps not found" (fastrel: SKIP).
"""
import json
import os
import pathlib
import subprocess
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
REPO = ROOT.parent.parent
DUMP = pathlib.Path(sys.argv[1]) if len(sys.argv) > 1 else pathlib.Path(
    os.environ.get("NIOH3_DUMP_30002") or r"D:\nioh3-re\exe-dlc2-30002\Nioh3.dump.exe")
OUT = ROOT / "build" / "wkgatetest"
OUT.mkdir(parents=True, exist_ok=True)
fails = []


def check(c, msg):
    if not c:
        fails.append(msg)
    return c


setup = REPO / "tools" / "msvc" / "setup_x64.bat"
pre = ('call "%s" >nul && ' % setup) if setup.exists() else ""
cmd = pre + (
    r'ml64 /nologo /c /W3 /Fo"{o}\wkgate.obj" "{s}\wkgate.asm" && '
    r'ml64 /nologo /c /W3 /Fo"{o}\wkregs.obj" "{t}\wkgate_regs.asm" && '
    r'cl /nologo /O2 /MT /EHsc /std:c++17 /W4 /permissive- "{t}\wkgate_harness.cpp" '
    r'"{o}\wkgate.obj" "{o}\wkregs.obj" /Fo"{o}\\" /Fe"{o}\wkgate_harness.exe" /link kernel32.lib'
).format(o=OUT, t=ROOT / "tests", s=ROOT / "src")
r = subprocess.run('cmd /s /c "' + cmd + '"', capture_output=True, text=True)
if r.returncode:
    print(r.stdout[-4000:], r.stderr[-2000:])
    sys.exit("compile failed")
check(not [l for l in r.stdout.splitlines() if "warning" in l], "compiler warnings:\n" + r.stdout)
r = subprocess.run([str(OUT / "wkgate_harness.exe")], capture_output=True, text=True, timeout=300)
print(r.stdout[-4000:])
check(r.returncode == 0 and "ALL OK" in r.stdout, "harness failed")

try:
    import capstone
    import pefile
except ImportError as e:
    capstone = None
    print("SKIP dump checks: Python module '%s' not installed (py -m pip install capstone pefile, without --user: py -I does not see user packages)" % e.name)

if DUMP.exists() and capstone:
    pe = pefile.PE(str(DUMP), fast_load=True)
    md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_64)

    def ins(rva, n):
        return {i.address: "%s %s" % (i.mnemonic, i.op_str) for i in md.disasm(pe.get_data(rva, n), rva)}

    # (bitmap load, heads load, head CAS, bit CAS): JobPushLocal / JobPushToOwner and the finish chain that pushes inline
    for bm, hd, hc, bc, slot, new, bit in ((0x3721D, 0x3723B, 0x3727D, 0x37299, "rdi", "rsi", "ecx"), (0x9AEBB, 0x9AED9, 0x9AF1B, 0x9AF37, "rdi", "rsi", "ecx"),
                                           (0x36D85, 0x36D98, 0x36DE1, 0x36E06, "r15", "r13", "ecx")):
        push = ins(bm, 0x90)
        check(push.get(bm) == "mov r10, qword ptr [r8 + 0x448]", "push %X bitmap ptr: %s" % (bm, push.get(bm)))
        check(push.get(hd) == "mov rax, qword ptr [r8 + 0x418]", "push %X heads ptr: %s" % (bm, push.get(hd)))
        check(push.get(hc) == "lock cmpxchg qword ptr [%s], %s" % (slot, new), "push %X head CAS: %s" % (bm, push.get(hc)))
        check(push.get(bc) == "lock cmpxchg dword ptr [r10 + r9*4], %s" % bit, "push %X bit CAS: %s" % (bm, push.get(bc)))
    pop = ins(0x9BA9D, 0xA0)
    check(pop.get(0x9BA9D) == "mov rax, qword ptr [r14 + 0x418]", "pop heads ptr: %s" % pop.get(0x9BA9D))
    check(pop.get(0x9BAD0) == "test rcx, rcx", "pop empty test: %s" % pop.get(0x9BAD0))
    check(pop.get(0x9BB10) == "lock cmpxchg dword ptr [r9], ecx", "pop bit clear: %s" % pop.get(0x9BB10))
    check(pop.get(0x9BB20) == "lock cmpxchg qword ptr [r10], rcx", "pop head re-check: %s" % pop.get(0x9BB20))
    doc = json.loads((ROOT / "patches.json").read_text(encoding="utf-8"))
    wk = [s for s in doc["sites"] if s.get("id") == "WK"]
    check(len(wk) == 1, "WK site count %d" % len(wk))
    if wk:
        orig = wk[0].get("orig", "").upper()
        got = pe.get_data(int(wk[0]["rva"], 16), int(wk[0]["len"])).hex(" ").upper()
        check(orig and orig == got, "WK site bytes: patches.json %r vs dump %s" % (orig, got))
elif capstone:
    print("SKIP: dumps not found - the game-code checks did NOT run (%s)" % DUMP)

if fails:
    print("FAILED:\n" + "\n".join(fails))
    sys.exit(1)
print("ALL PASSED")
