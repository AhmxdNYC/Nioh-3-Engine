"""run_padscan_harness.py - X1 (the game asks XInput only for controller slots with a pad), offline. Not a game test.

    py -I tests/run_padscan_harness.py [dump ...]

1. perf/padslots.cpp with a stand-in XInput: pads plugged in, unplugged, swapped, asleep, awake; and that in doubt every call goes through.
2. Cuts the active-pad scan out of each local dump (places from the patches.json patterns), runs it stock and with the real hook on every
   set of connected slots and random pad states (padscan_harness.cpp) and compares result, state and active slot. Also the game's own
   search: its timer and its 2 s, which the hook cuts short. The code bytes stay in build/ and are deleted afterwards. No dumps = only 1.
"""
import pathlib
import struct
import subprocess
import sys

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
from _gamedump import dumps

ROOT = pathlib.Path(__file__).resolve().parent.parent
OUT = ROOT / "build" / "padscantest"
OUT.mkdir(parents=True, exist_ok=True)

setup = ROOT.parent.parent / "tools" / "msvc" / "setup_x64.bat"
pre = f'call "{setup}" >nul && ' if setup.exists() else ""
cmd = (pre + f'rc /nologo /fo "{OUT}\\version.res" "{ROOT.parent}\\shared\\nioh3_version.rc" && '
       'cl /nologo /O2 /MT /EHsc /std:c++17 /W4 /WX /DUNICODE /D_UNICODE '
       f'"{ROOT}\\tests\\padscan_harness.cpp" "{ROOT.parent}\\perf\\padslots.cpp" /Fo"{OUT}\\\\" /Fe"{OUT}\\padscan_harness.exe" /link "{OUT}\\version.res"')  # the hook knows our modules by the company name in it
r = subprocess.run('cmd /s /c "' + cmd + '"', capture_output=True, text=True)
if r.returncode:
    sys.exit("compile failed\n" + r.stdout + r.stderr)

bad = 0
for mode in ("plug", "stuck", "nowatch", "foreign", "boot", "real"):
    print(f"== {mode}", flush=True)
    bad += subprocess.run([str(OUT / "padscan_harness.exe"), mode], timeout=300).returncode != 0
for img in dumps(sys.argv[1:]):
    if img.version == "2.02":
        print("== 2.02: left out (the scan is compiled another way there, X1 does not install)")
        continue
    scan, active = img.site("X1"), img.site("X1A")
    fn = scan - 0x2B                               # 912A63 - 912A38
    assert img[fn:fn + 5] == b"\x48\x89\x5C\x24\x18" and active - scan == 0xCD, "the pad scan has another shape"
    rip = lambda at, n: at + n + img.i32(at + n - 4)     # noqa: E731
    probe = img.site("X1P") - 0x31EABD             # the game's own search and, before it, "timer + frame time >= 2 s?"
    at = probe + 0x31E8F9
    assert img[at:at + 11] == bytes.fromhex("F30F5887A09806000F2F") + b"\x05", "the search timer moved"
    assert struct.unpack("<f", img[rip(at + 8, 7):rip(at + 8, 7) + 4])[0] == 2.0, "the game's search is not every 2 s"
    cookie, end = fn + 0x0F, fn + 0x10B
    assert img[cookie:cookie + 3] == b"\x48\x8B\x05" and img[end:end + 1] == b"\xE8", "cookie code moved"
    masks = [fn + 0x39, fn + 0x46, fn + 0x60]      # movdqa xmm, [button masks]
    assert all(img[m:m + 3] == b"\x66\x0F\x6F" for m in masks), "button masks moved"
    blob = OUT / "scan.bin"
    blob.write_bytes(img[fn:fn + 0x122] + b"".join(img[rip(m, 8):rip(m, 8) + 16] for m in masks))
    print(f"== {img.version}: scan {fn:X}", flush=True)
    bad += subprocess.run([str(OUT / "padscan_harness.exe"), "scan", str(blob)], timeout=120).returncode != 0
    blob.unlink()
sys.exit(1 if bad else 0)
