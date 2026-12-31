r"""run_vrr_floor_harness.py - [VRR] Tier120Floor offline test (src/caves.asm caveFps, GitHub #98). Not a game test.

    py -I tests/run_vrr_floor_harness.py      (from an MSVC x64 prompt; must end ALL PASSED)
Assembles src/caves.asm + tests/vrr_floor_shim.asm, builds tests/vrr_floor_harness.cpp and runs it: floor off keeps VRR 120,
2 s below the floor switches to the 60 tier (cap 60, fps 60, ticks 2/1), 30 s later it re-measures, a fast PC with dips and the
60 tier are untouched.
"""
import json, pathlib, subprocess, sys
ROOT = pathlib.Path(__file__).resolve().parent.parent
OUT = ROOT / "build" / "vrrfloortest"
OUT.mkdir(parents=True, exist_ok=True)
for src, obj in [(ROOT / "src/caves.asm", "caves.obj"), (ROOT / "tests/vrr_floor_shim.asm", "shim.obj")]:
    subprocess.run(["ml64", "/nologo", "/c", "/Fo" + str(OUT / obj), str(src)], check=True, stdout=subprocess.DEVNULL)
# P1 replaces `mov [rdi+off], r8d` (44 89 87 off32): the cave must write the field the game's own instruction writes
p1 = next(p for p in json.loads((ROOT / "patches.json").read_text(encoding="utf-8"))["sites"] if p["id"] == "P1")
orig = bytes.fromhex(p1["orig"])
if len(orig) != 7 or orig[:3] != b"\x44\x89\x87":
    sys.exit("P1 is no longer mov [rdi+off32], r8d: " + p1["orig"])
exe = OUT / "vrr_floor_harness.exe"
subprocess.run(["cl", "/nologo", "/O2", "/EHsc", "/DSTEP_FPS_OFF=" + str(int.from_bytes(orig[3:], "little")), "/Fo" + str(OUT) + "\\", "/Fe" + str(exe), str(ROOT / "tests/vrr_floor_harness.cpp"),
                str(OUT / "caves.obj"), str(OUT / "shim.obj")], check=True, stdout=subprocess.DEVNULL)
r = subprocess.run([str(exe)], capture_output=True, text=True)
print(r.stdout, end="")
sys.exit(r.returncode)
