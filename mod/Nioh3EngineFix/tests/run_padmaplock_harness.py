r"""run_padmaplock_harness.py - PadMapLock offline tests (../input/padmaplock.cpp, GitHub #51 / #87 / #88). Not a game test.

    py -I tests/run_padmaplock_harness.py [path/to/Nioh3.dump.exe]

1. Dump check: padmaplock_core.h's sites on the decrypted v2.02 dump: 436792 / 43679E are `call 435454` / `call 4385B8`,
   the walk heads and both rebuild entries (134B174 / 134B304: `mov [rsp+10h],rbx`) are exact, the four hooked functions
   start at a .pdata entry (so the entry hooks replace a function's first instruction).
2. Builds tests/padmaplock_harness.cpp + ../input/padmaplock.cpp (MSVC, /W4, no warnings) and runs it: the stock race must
   reproduce the missing key, the locked race must show none (see the harness header).
Must end ALL PASSED.
"""
import sys as _efs_sys, pathlib as _efs_pl; _efs_sys.path.insert(0, str(_efs_pl.Path(__file__).resolve().parents[1] / "tools")); from ef_src import EfSrc  # src/ + feature folders (TASK #186944)
import os
import pathlib
import re
import struct
import subprocess
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
REPO = ROOT.parent.parent
DUMP = sys.argv[1] if len(sys.argv) > 1 else r"re\Nioh3.dump.exe"
OUT = ROOT / "build" / "padmaplocktest"
OUT.mkdir(parents=True, exist_ok=True)
fails = []


def check(c, msg):
    if not c:
        fails.append(msg)
    return c


core = (ROOT / ".." / "input" / "padmaplock_core.h").read_text(encoding="utf-8")


def const(name):
    return int(re.search(r"%s = (0x[0-9A-Fa-f]+);" % name, core).group(1), 16)


def arr(name):
    body = re.search(r"%s\[\w*\] = \{([^}]*)\}" % name, core).group(1)
    return bytes(int(x, 16) for x in body.replace(" ", "").split(","))


d = pathlib.Path(DUMP).read_bytes()
pe = struct.unpack_from("<I", d, 0x3C)[0]
nsec = struct.unpack_from("<H", d, pe + 6)[0]
optsz = struct.unpack_from("<H", d, pe + 20)[0]
secs = [struct.unpack_from("<8sIIII", d, pe + 24 + optsz + 40 * i) for i in range(nsec)]


def rd(rva, n):
    for _nm, vs, va, rs, rp in secs:
        if va <= rva < va + max(vs, rs):
            return d[rp + rva - va: rp + rva - va + n]
    return b""


pdata_rva, pdata_size = struct.unpack_from("<II", d, pe + 24 + 112 + 3 * 8)  # data directory 3 = exception
pdata = rd(pdata_rva, pdata_size)
starts = {struct.unpack_from("<I", pdata, i)[0] for i in range(0, len(pdata) - 11, 12)}

cw440, w440, cw4e0, w4e0 = const("kCallWalk440"), const("kWalk440"), const("kCallWalk4E0"), const("kWalk4E0")
r4e0, r440 = const("kRebuild4E0"), const("kRebuild440")
for site, target in ((cw440, w440), (cw4e0, w4e0)):
    b = rd(site, 5)
    ok = len(b) == 5 and b[0] == 0xE8 and site + 5 + struct.unpack("<i", b[1:5])[0] == target
    check(ok, "dump %X is not call %X (%s)" % (site, target, b.hex(" ")))
    print("dump %X: call %X %s" % (site, target, "ok" if ok else "MISMATCH"))
for rva, want in ((w440, arr("kWalk440Head")), (w4e0, arr("kWalk4E0Head")), (r4e0, arr("kEntryOrig")), (r440, arr("kEntryOrig"))):
    got = rd(rva, len(want))
    check(got == want, "dump %X head %s != %s" % (rva, got.hex(" "), want.hex(" ")))
    check(rva in starts, "dump %X is not a .pdata function start" % rva)
    print("dump %X: head %s, function start %s" % (rva, "ok" if got == want else "MISMATCH", rva in starts))
# the 4E0h / 440h objects: lea rcx,[rbx+440h] / [rbx+4E0h] right before each call (the walks get the binding objects the
# rebuilds clear, see padmaplock_core.h)
check(rd(cw440 - 7, 7) == bytes.fromhex("488d8b40040000"), "lea rcx,[rbx+440h] before %X" % cw440)
check(rd(cw4e0 - 7, 7) == bytes.fromhex("488d8be0040000"), "lea rcx,[rbx+4E0h] before %X" % cw4e0)

setup = pathlib.Path(os.environ.get("N3_MSVC_SETUP", str(REPO / "tools" / "msvc" / "setup_x64.bat")))
if not setup.exists():
    setup = pathlib.Path(r"tools/msvc/setup_x64.bat")
pre = ('call "%s" >nul && ' % setup) if setup.exists() else ""
cmd = pre + (
    'cl /nologo /O2 /MT /EHsc /std:c++17 /W4 /permissive- /DUNICODE /D_UNICODE "{t}\\padmaplock_harness.cpp" "{s}\\..\\..\\input\\padmaplock.cpp" '
    '/Fo"{o}\\\\" /Fe"{o}\\padmaplock_harness.exe" /link kernel32.lib user32.lib'
).format(o=OUT, t=ROOT / "tests", s=EfSrc(ROOT))
r = subprocess.run('cmd /s /c "' + cmd + '"', capture_output=True, text=True)
if r.returncode:
    print(r.stdout[-4000:], r.stderr[-2000:])
    sys.exit("compile failed")
check(not [l for l in r.stdout.splitlines() if "warning" in l], "compiler warnings:\n" + r.stdout)
r = subprocess.run([str(OUT / "padmaplock_harness.exe")], capture_output=True, text=True, timeout=180)
print(r.stdout[-8000:])
check(r.returncode == 0 and "ALL OK" in r.stdout, "harness failed")

if fails:
    print("FAILED:")
    for f in fails:
        print("  - " + f)
    sys.exit(1)
print("ALL PASSED")
