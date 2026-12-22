r"""run_dsubcount_harness.py - DSC DrawSubmit counter offline tests (../dsubcount.cpp, #169579). Not a game test.

    py -I tests/run_dsubcount_harness.py [dump ...]    (default: every dump _gamedump.py finds; none = SKIP)

1. Builds tests/dsubcount_harness.cpp + ../dsubcount.cpp (MSVC, no warnings) and runs it: the command-stream classifier
   (nothing / only whole 0x3C tokens / anything else), default off, refusal on differing bytes and on an unknown build.
2. Each dump, both addresses found by their rvas.json pattern (on 2.02 the table's own): the site is E8 -> DrawSubmit and its only call in the executable
   sections, r8 at the call is the material or the null of the cmove (4D 0F 44 Cx), DrawSubmit starts with the bytes checked.
Must end ALL PASSED.
"""
import json
import pathlib
import re
import struct
import subprocess
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT.parent / "Nioh3EngineFix" / "tests")); from _gamedump import dumps  # noqa: E401,E402
OUT = ROOT / "build" / "dsubcounttest"
OUT.mkdir(parents=True, exist_ok=True)
fails = []


def check(c, msg):
    if not c:
        fails.append(msg)
    return c


setup = ROOT.parent.parent / "tools" / "msvc" / "setup_x64.bat"
pre = ('call "%s" >nul && ' % setup) if setup.exists() else ""
cmd = pre + (
    'cl /nologo /O2 /MT /EHsc /std:c++17 /W4 /permissive- /DUNICODE /D_UNICODE "{s}\\tests\\dsubcount_harness.cpp" "{s}\\dsubcount.cpp" '
    '/Fo"{o}\\\\" /Fe"{o}\\dsubcount_harness.exe" /link kernel32.lib user32.lib'
).format(o=OUT, s=ROOT)
r = subprocess.run('cmd /s /c "' + cmd + '"', capture_output=True, text=True)
if r.returncode:
    print(r.stdout[-4000:], r.stderr[-2000:])
    sys.exit("compile failed")
check(not [l for l in r.stdout.splitlines() if "warning" in l], "compiler warnings:\n" + r.stdout)
r = subprocess.run([str(OUT / "dsubcount_harness.exe")], capture_output=True, text=True, timeout=120)
print(r.stdout[-4000:])
check(r.returncode == 0 and "ALL OK" in r.stdout, "harness failed")

src = (ROOT / "dsubcount.cpp").read_text(encoding="utf-8")
HEAD = bytes(int(x, 16) for x in re.findall(r"0x([0-9A-F]{2})", src.split("kSubmitHead[] = {")[1].split("};")[0]))
RVAS = {int(e["rva"], 16): e for e in json.loads((ROOT / "rvas.json").read_text(encoding="utf-8"))["rvas"]}


def code_sections(d):
    pe = struct.unpack_from("<I", d, 0x3C)[0]
    sec = pe + 24 + struct.unpack_from("<H", d, pe + 20)[0]
    for i in range(struct.unpack_from("<H", d, pe + 6)[0]):
        s = sec + 40 * i
        vs, va = struct.unpack_from("<II", d, s + 8)
        if struct.unpack_from("<I", d, s + 36)[0] & 0x20000000:
            yield va, va + vs


def find(d, rva, version):
    if version == "2.02":
        return rva  # the table's keys are its addresses; the bytes there are checked below
    e = RVAS[rva]
    rx = re.compile(b"".join(b"." if t == "??" else re.escape(bytes.fromhex(t)) for t in e["pattern"].split()), re.S)
    hits = [m.start() + e.get("offset", 0) for lo, hi in code_sections(d) for m in rx.finditer(d, lo, hi)]
    return hits[0] if check(len(hits) == 1, "%X: %d matches" % (rva, len(hits))) else 0


for img in dumps(sys.argv[1:]):
    d = img.data[:]
    site, submit = find(d, 0x1EAA5C, img.version), find(d, 0x1D2F60, img.version)
    if not site or not submit:
        continue
    check(len(HEAD) == 29 and d[submit:submit + len(HEAD)] == HEAD, "%s: DrawSubmit head bytes differ" % img.version)
    check(d[site] == 0xE8 and site + 5 + struct.unpack_from("<i", d, site + 1)[0] == submit, "%s: the site is not E8 -> DrawSubmit" % img.version)
    check(re.search(rb"\x4D\x0F\x44[\xC0-\xC7]", d[site - 32:site]), "%s: cmove r8, reg (material or null) not before the call" % img.version)
    calls = []
    for lo, hi in code_sections(d):
        j = d.find(b"\xE8", lo, hi)
        while 0 <= j < hi - 5:
            if j + 5 + struct.unpack_from("<i", d, j + 1)[0] == submit:
                calls.append(j)
            j = d.find(b"\xE8", j + 1, hi)
    check(calls == [site], "%s: calls of DrawSubmit: %s" % (img.version, [hex(c) for c in calls]))
    print("%s: site %X, DrawSubmit %X" % (img.version, site, submit))

if fails:
    print("FAILED (%d):" % len(fails))
    for f in fails:
        print("  -", f)
    sys.exit(1)
print("ALL PASSED")
