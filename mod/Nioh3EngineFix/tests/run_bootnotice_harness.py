r"""run_bootnotice_harness.py - SkipBootNotice offline tests (../loading/bootnotice.cpp). Not a game test.

    py -I tests/run_bootnotice_harness.py [dump ...]        (default: every dump _gamedump.py finds)

1. Builds tests/bootnotice_harness.cpp + ../loading/bootnotice.cpp (MSVC) and runs it for the code of 2.02, 3.00.01 and 3.00.02:
   ini modes (off by default, explicit 0/1/2), only the two 5-byte sites change, the BN1
   thunk resets the string instead of queueing the notice (log-only mode calls the original), the BN2 thunk turns "too heavy"
   into 0 and passes 0 through, refusal when the bytes or the call targets differ.
2. Each dump: the harness's addresses and bytes for that version equal the dump, BN1/BN2 call SystemMessageAdd /
   GfxSettingsTooHeavy, the notice text id 0x3C4ABF1 is used only at the start of the sequence (the notice has no other caller),
   and SystemMessageAdd calls StringReset on its string argument (what the skip does instead).
Must end ALL PASSED.
"""
import sys as _efs_sys, pathlib as _efs_pl; _efs_sys.path.insert(0, str(_efs_pl.Path(__file__).resolve().parents[1] / "tools")); from ef_src import EfSrc  # src/ + feature folders (TASK #186944)
import os
import pathlib
import re
import subprocess
import sys

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent)); from _gamedump import SITES, dumps  # noqa: E402

ROOT = pathlib.Path(__file__).resolve().parent.parent
REPO = ROOT.parent.parent
OUT = ROOT / "build" / "bootnoticetest"
OUT.mkdir(parents=True, exist_ok=True)
fails = []


def check(c, msg):
    if not c:
        fails.append(msg)
    return c


setup = pathlib.Path(os.environ.get("N3_MSVC_SETUP", str(REPO / "tools" / "msvc" / "setup_x64.bat")))
if not setup.exists():  # worktrees have no tools/msvc; use the main checkout's
    setup = pathlib.Path(r"tools/msvc/setup_x64.bat")
pre = ('call "%s" >nul && ' % setup) if setup.exists() else ""
cmd = pre + (
    'cl /nologo /O2 /MT /EHsc /std:c++17 /W4 /permissive- /DUNICODE /D_UNICODE "{t}\\bootnotice_harness.cpp" "{s}\\..\\..\\loading\\bootnotice.cpp" '
    '/Fo"{o}\\\\" /Fe"{o}\\bootnotice_harness.exe" /link kernel32.lib user32.lib'
).format(o=OUT, t=ROOT / "tests", s=EfSrc(ROOT))
r = subprocess.run('cmd /s /c "' + cmd + '"', capture_output=True, text=True)
if r.returncode:
    print(r.stdout[-4000:], r.stderr[-2000:])
    sys.exit("compile failed")
check(not [l for l in r.stdout.splitlines() if "warning" in l], "compiler warnings:\n" + r.stdout)
r = subprocess.run([str(OUT / "bootnotice_harness.exe")], capture_output=True, text=True, timeout=120)
print(r.stdout[-2500:])
check(r.returncode == 0 and "ALL OK" in r.stdout, "harness failed")

src = (ROOT / "tests" / "bootnotice_harness.cpp").read_text(encoding="utf-8")
FIELDS = {"seqAt": 0x1C35372, "site1": 0x1C35393, "site2": 0x1C353A2, "free": 0x310C18, "show": 0xE6DA30, "check": 0x1FE3D38, "saveMgr": 0x45C8480}
builds = {m[1]: ([int(x, 16) for x in m[2].split(",")], bytes(int(x, 16) for x in re.findall(r"0x(\w\w)", m[3])))
          for m in re.finditer(r'\{"([\d.]+)", ((?:0x\w+, ){6}0x\w+),\s*\{([^}]*)\}\}', src)}
check(set(builds) == {"2.02", "3.00.01", "3.00.02", "3.01.01"}, "the harness no longer has the code of all four versions: %s" % sorted(builds))
TEXT_ID = bytes.fromhex("F1ABC403")
SHOW_LEN = 2974  # SystemMessageAdd
for img in dumps(sys.argv[1:]):
    v = img.version
    have, seq = builds[v]
    at = dict(zip(FIELDS, have))
    for name, key in FIELDS.items():
        check(img.grva(key) == at[name], "%s: %s is %X in the game, %X in the harness" % (v, name, img.grva(key), at[name]))
    if v != "2.02":  # patches.json has the DLC2 patterns
        check(img.site("BN1") == at["site1"] and img.site("BN2") == at["site2"], v + ": patches.json BN1 / BN2 are other places than bootnotice.cpp's")
    if v == "3.00.02":
        for sid in ("BN1", "BN2"):
            s, a = SITES[sid], img.site(sid)
            check(int(s["rva"], 16) == a and img[a:a + s["len"]] == bytes.fromhex(s["orig"]), sid + ": patches.json rva / orig differ from the dump")
    check(img[at["seqAt"]:at["seqAt"] + len(seq)] == seq, v + ": sequencer bytes differ from the dump")
    check(seq.startswith(b"\xB9" + TEXT_ID), v + ": harness lost the sequencer bytes")
    for site, callee in (("site1", "show"), ("site2", "check")):
        check(img[at[site]] == 0xE8 and img.callee(at[site]) == at[callee], "%s: site %X does not call %X" % (v, at[site], at[callee]))
    hits = [m.start() for m in re.finditer(re.escape(TEXT_ID), img.data)]
    check(hits == [at["seqAt"] + 1], "%s: text id 0x3C4ABF1 immediates: %s" % (v, [hex(h) for h in hits]))
    calls = [a for a in range(at["show"], at["show"] + SHOW_LEN - 5) if img[a] == 0xE8 and img.callee(a) == at["free"]]
    check(len(calls) >= 1, "%s: SystemMessageAdd %X never calls StringReset %X" % (v, at["show"], at["free"]))
    print("%s: boot notice %X, notice call %X, warning call %X" % (v, at["seqAt"], at["site1"], at["site2"]))

if fails:
    print("FAILED:\n  " + "\n  ".join(fails))
    sys.exit(1)
print("ALL PASSED")
