r"""run_sonypad_test.py - SonyPad offline tests (the menu's sonypad.cpp, GitHub #223). Not a game test.

    py -I tests/run_sonypad_test.py [dump ...]        (default: every dump _gamedump.py finds)

1. Each dump (3.00.02, 3.00.01, 2.02), places found by pattern: SNY1 is an E8 to ScePadReadState and its ONLY E8/E9 caller, the
   bytes sonypad.cpp verifies (before / after the call, ScePadReadState head) match, and the game fills ScePadData with the
   layout sonypad_core.h uses (buttons at +0, sticks and triggers at +4..+9).
2. Builds tests/sonypad_test.cpp (MSVC, asserts on) and runs it: sonypad_core::Filter blank / latch / pass cases.
3. sonypad.cpp compiles on its own with /W4 and no warnings.
4. tests/sonypad_install_test.cpp on each dump, every address by pattern: Start() changes the four bytes of that call's target and nothing
   else, puts the page's protection back, writes nothing over changed code, and leaves 2.02 alone. (Engine Fix's install goldens held this
   write while the menu was part of it.)
Must end ALL PASSED.
"""
import os
import pathlib
import re
import subprocess
import sys

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[3] / "Nioh3EngineFix" / "tests")); from _gamedump import SITES, dumps  # noqa: E402

ROOT = pathlib.Path(__file__).resolve().parent.parent
REPO = ROOT.parents[2]
OUT = ROOT / "build" / "sonypadtest"
OUT.mkdir(parents=True, exist_ok=True)
fails = []


def check(c, msg):
    if not c:
        fails.append(msg)
    return c


# 1. dump checks
src = (ROOT / "sonypad.cpp").read_text(encoding="utf-8")


def arr(name):
    m = re.search(r"const uint8_t %s\[\] = \{([^}]*)\}" % name, src)
    return bytes(int(x, 16) for x in m.group(1).replace(",", " ").split())


SITE, CALLEE = 0x435016, 0xAE56F0  # rvas.json keys (the 2.02 addresses)
check(f"kSite = 0x{SITE:X};" in src, "kSite not in sonypad.cpp")
check(f"kCallee = 0x{CALLEE:X};" in src, "kCallee not in sonypad.cpp")
OLD_BEFORE, OLD_AFTER = bytes.fromhex("8B 4F E0 49 8D 57 08"), bytes.fromhex("85 C0 0F 85")
# the pad reader's copy into ScePadData: mov [rdi],eax (buttons), then source byte +18h.. -> mov [rdi+4..9],cl
WRITER = "89 07 4C 8B 44 24 50" + "".join(" 49 8B 80 ?? ?? 00 00 0F B6 48 %02X 88 4F %02X" % p
                                         for p in ((0x18, 4), (0x19, 5), (0x1A, 6), (0x1B, 7), (0x1D, 9), (0x1C, 8)))
images = list(dumps(sys.argv[1:]))
want = []
for d in images:
    v, site, callee = d.version, d.grva(SITE), d.grva(CALLEE)
    check(d.site("SNY1") == site, "%s: SNY1's pattern gives %X, sonypad.cpp patches %X" % (v, d.site("SNY1"), site))
    if v == "3.00.02":  # patches.json rva / orig / callee are this version's
        s = SITES["SNY1"]
        check((int(s["rva"], 16), int(s["callee"], 16)) == (site, callee), "SNY1 rva / callee in patches.json differ from the dump")
        check(d[site:site + s["len"]] == bytes.fromhex(s["orig"]), "SNY1 orig bytes differ from the dump")
    check(d[site] == 0xE8 and d.callee(site) == callee, v + ": SNY1 is not a call to the callee")
    callers = d.callers(callee, b"\xE8\xE9")
    check(callers == [site], "%s: ScePadReadState callers: %s (want only %X)" % (v, [hex(c) for c in callers], site))
    # 2.02 (before the DLC) keeps the pad in another register and jumps the other way, so sonypad.cpp leaves that version alone
    before, after = (OLD_BEFORE, OLD_AFTER) if v == "2.02" else (arr("kBefore"), arr("kAfter"))
    check(d[site - len(before):site] == before, v + ": kBefore differs from the dump")
    check(d[site + 5:site + 5 + len(after)] == after, v + ": kAfter differs from the dump")
    check(d[callee:callee + len(arr("kCalleeHead"))] == arr("kCalleeHead"), v + ": kCalleeHead differs from the dump")
    want.append((d, "none" if v == "2.02" else "%X" % site))
    writers = d.find(WRITER)
    check(len(writers) == 1, "%s: the game code that fills ScePadData (buttons +0, bytes +4..+9): %s, want one place" % (v, [hex(w) for w in writers]))
    print("%s: pad read call %X -> ScePadReadState %X, its only caller; ScePadData filled at %s" % (v, site, callee, " ".join("%X" % w for w in writers)))

# 2 + 3. builds
setup = next((p for p in (pathlib.Path(os.environ["N3_MSVC_SETUP"]) if os.environ.get("N3_MSVC_SETUP") else None, REPO / "tools/msvc/setup_x64.bat")
              if p and p.exists()), None)
batch = OUT / "build.cmd"
batch.write_text("@echo off\n" + (f'call "{setup}" >nul || exit /b 1\n' if setup else "") +
                 f'cl /nologo /Od /MT /EHsc /std:c++17 /W4 /WX /permissive- /UNDEBUG "{ROOT / "tests" / "sonypad_test.cpp"}" '
                 f'/Fo"{OUT}\\\\" /Fe"{OUT / "sonypad_test.exe"}" || exit /b 1\n'
                 f'cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /WX /permissive- /DNDEBUG /DUNICODE /D_UNICODE '
                 f'"{ROOT / "sonypad.cpp"}" /Fo"{OUT / "sonypad.obj"}" || exit /b 1\n'
                 f'cl /nologo /O2 /MT /EHsc /std:c++17 /W4 /WX /permissive- /DUNICODE /D_UNICODE "{ROOT / "tests" / "sonypad_install_test.cpp"}" '
                 f'"{ROOT / "menu_gamerva.cpp"}" "{OUT / "sonypad.obj"}" /Fo"{OUT}\\\\" /Fe"{OUT / "sonypad_install_test.exe"}" || exit /b 1\n')
r = subprocess.run(["cmd.exe", "/d", "/c", str(batch)], capture_output=True, text=True)
if not check(r.returncode == 0, "build failed"):
    print(r.stdout[-4000:], r.stderr[-2000:])
else:
    r = subprocess.run([str(OUT / "sonypad_test.exe")], capture_output=True, text=True, timeout=30)
    print(r.stdout.strip())
    check(r.returncode == 0 and "ALL OK" in r.stdout, "sonypad_test failed")
    for d, site in want:
        r = subprocess.run([str(OUT / "sonypad_install_test.exe"), str(d.path), site], capture_output=True, text=True, timeout=120)
        print(d.version + " install: " + r.stdout.strip())
        check(r.returncode == 0, d.version + ": sonypad_install_test failed")

if fails:
    print("FAILED:")
    for f in fails:
        print("  - " + f)
    sys.exit(1)
print("ALL PASSED")
