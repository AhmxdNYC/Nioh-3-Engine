r"""run_wkgate_harness.py - WK wake gate offline tests (src/wkgate.asm, #183411 lost-wake fix). Not a game test.

    py -I tests/run_wkgate_harness.py [path/to/Nioh3.dump.exe]

1. Builds tests/wkgate_harness.cpp + src/wkgate.asm + tests/wkgate_regs.asm (MSVC, no warnings) and runs it. Must print ALL OK.
2. Dump: the encodings the re-check relies on are still there (push: head CAS at 3FB6B before the bit CAS at 3FB87, head
   array at worker+418h, bitmap at worker+448h; pop: empty head = qword 0 via `test rcx,rcx` at 40930) and the WK site
   bytes at 40A4C match patches.json. Must end ALL PASSED.
"""
import json
import pathlib
import subprocess
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
REPO = ROOT.parent.parent
DUMP = pathlib.Path(sys.argv[1]) if len(sys.argv) > 1 else pathlib.Path(r"C:\Users\Ahmad Hamza\nioh3-engine\re\Nioh3.dump.exe")
OUT = ROOT / "build" / "wkgatetest"
OUT.mkdir(parents=True, exist_ok=True)
fails = []


def check(c, msg):
    if not c:
        fails.append(msg)
    return c


setup = REPO / "tools" / "msvc" / "setup_x64.bat"
if not setup.exists():
    setup = pathlib.Path(r"C:\Users\Ahmad Hamza\nioh3-engine\tools\msvc\setup_x64.bat")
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

if DUMP.exists():
    import capstone
    import pefile

    pe = pefile.PE(str(DUMP), fast_load=True)
    md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_64)

    def ins(rva, n):
        return {i.address: "%s %s" % (i.mnemonic, i.op_str) for i in md.disasm(pe.get_data(rva, n), rva)}

    push = ins(0x3FAD8, 0xD0)
    check(push.get(0x3FB0B) == "mov r10, qword ptr [r8 + 0x448]", "push bitmap ptr: %s" % push.get(0x3FB0B))
    check(push.get(0x3FB29) == "mov rax, qword ptr [r8 + 0x418]", "push heads ptr: %s" % push.get(0x3FB29))
    check(push.get(0x3FB6B) == "lock cmpxchg qword ptr [rdi], rsi", "push head CAS: %s" % push.get(0x3FB6B))
    check(push.get(0x3FB87) == "lock cmpxchg dword ptr [r10 + r9*4], ecx", "push bit CAS: %s" % push.get(0x3FB87))
    pop = ins(0x408FD, 0xC0)
    check(pop.get(0x408FD) == "mov rax, qword ptr [r15 + 0x418]", "pop heads ptr: %s" % pop.get(0x408FD))
    check(pop.get(0x40930) == "test rcx, rcx", "pop empty test: %s" % pop.get(0x40930))
    check(pop.get(0x4097C) == "lock cmpxchg dword ptr [r9], ecx", "pop bit clear: %s" % pop.get(0x4097C))
    check(pop.get(0x4098C) == "lock cmpxchg qword ptr [r10], rcx", "pop head re-check: %s" % pop.get(0x4098C))
    doc = json.loads((ROOT / "patches.json").read_text(encoding="utf-8"))
    wk = [s for s in doc["sites"] if s.get("id") == "WK"]
    check(len(wk) == 1, "WK site count %d" % len(wk))
    if wk:
        orig = wk[0].get("orig", "").upper()
        got = pe.get_data(int(wk[0]["rva"], 16), int(wk[0]["len"])).hex(" ").upper()
        check(orig and orig == got, "WK site bytes: patches.json %r vs dump %s" % (orig, got))
else:
    print("dump not found, skipped the dump checks")

if fails:
    print("FAILED:\n" + "\n".join(fails))
    sys.exit(1)
print("ALL PASSED")
