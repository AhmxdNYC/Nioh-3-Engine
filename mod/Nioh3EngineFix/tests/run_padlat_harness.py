"""run_padlat_harness.py - PadLatency offline tests (../input/padlat_core.h, ../input/padlat.cpp). Not a game test.

    py -I tests/run_padlat_harness.py [dump ...]        (default: every dump _gamedump.py finds)

1. Builds tests/padlat_harness.cpp + ../input/padlat.cpp (MSVC: cl on PATH or ..\\..\\tools\\msvc\\setup_x64.bat) into build/pltest and
   runs it: change classes, synthetic 60 Hz frame timeline (stock + IK order) through the real tracker / ring / matcher with exact
   expected input->present and input->GPU-done, poll interval, expiry, ring under 4 producers, the real XInputGetState hook on a fake
   IAT slot (pass-through identical, counters, cost per call).
2. Each dump (3.00.02, 3.00.01, 2.02): the game's pad APIs are XINPUT1_4 #2 (XInputGetState, the hooked slot) + #3 (SetState), DINPUT8 (keyboard / mouse) and
   HID.DLL (Sony pads on the game's own reader threads); no RawInput / GameInput / Windows.Gaming.Input import or name string.
3. Source wiring: PadLatency turns the TS probes on, padlat::Start gets the TS ring before osd::Start, osd feeds OnPresent and
   keeps its Present hook for PadLatency, build.bat / CMakeLists build padlat.cpp, ini documents the keys.
Must end ALL PASSED.
"""
import sys, pathlib; sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent)); import menu_src  # where the menu is
import sys as _efs_sys, pathlib as _efs_pl; _efs_sys.path.insert(0, str(_efs_pl.Path(__file__).resolve().parents[1] / "tools")); from ef_src import EfSrc  # src/ + feature folders (TASK #186944)
import pathlib
import re
import subprocess
import sys

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent)); from _gamedump import RVAS, dumps  # noqa: E402

ROOT = pathlib.Path(__file__).resolve().parent.parent
REPO = ROOT.parent.parent
OUT = ROOT / "build" / "pltest"
OUT.mkdir(parents=True, exist_ok=True)
fails = []


def check(c, msg):
    if not c:
        fails.append(msg)
    return c


# ---- 1. harness ----
setup = REPO / "tools" / "msvc" / "setup_x64.bat"
if not setup.exists():  # git worktree: tools\ is not tracked, use the main checkout's portable MSVC
    setup = pathlib.Path(r"tools\msvc\setup_x64.bat")
pre = ('call "%s" >nul && ' % setup) if setup.exists() else ""
cmd = pre + (
    'cl /nologo /O2 /MT /EHsc /std:c++17 /W4 /permissive- /DUNICODE /D_UNICODE "{t}\\padlat_harness.cpp" "{s}\\..\\..\\input\\padlat.cpp" '
    '/Fo"{o}\\\\" /Fe"{o}\\padlat_harness.exe" /link kernel32.lib'
).format(o=OUT, t=ROOT / "tests", s=EfSrc(ROOT))
r = subprocess.run('cmd /s /c "' + cmd + '"', capture_output=True, text=True)
if r.returncode:
    print(r.stdout[-4000:], r.stderr[-2000:])
    sys.exit("compile failed")
warn = [l for l in r.stdout.splitlines() if "warning" in l]
check(not warn, "compiler warnings: %s" % warn[:3])
r = subprocess.run([str(OUT / "padlat_harness.exe")], capture_output=True, text=True, timeout=300)
print(r.stdout.strip())
check(r.returncode == 0 and "ALL PASSED" in r.stdout, "harness failed")

# ---- 2. the game's input imports ----
XINPUT_IAT = 0x38E2C50  # rvas.json key (the 2.02 address); the hook finds the slot by its import name on every version
XINPUT_SLOT = {"3.00.02": 0x3BF0C50, "3.00.01": 0x3BEFC50, "2.02": 0x38E2C50}
check(RVAS[XINPUT_IAT]["kind"] == "iat" and RVAS[XINPUT_IAT]["iat"].upper() == "XINPUT1_4.DLL!#2", "rvas.json 38E2C50 is not the XInputGetState import")
check(re.search(r"kRvaXInputIat\s*=\s*0x%X\b" % XINPUT_IAT, menu_src.all_text()), "the menu's kRvaXInputIat is not 0x%X" % XINPUT_IAT)
for img in dumps(sys.argv[1:]):
    v = img.version
    dlls, slots = img.imports()
    xin = {k: names for k, names in dlls.items() if k.startswith("XINPUT")}
    check(list(xin) == ["XINPUT1_4.DLL"] and sorted(xin["XINPUT1_4.DLL"]) == ["#2", "#3"], "%s: XInput imports %s" % (v, xin))
    slot = slots.get("XINPUT1_4.DLL!#2", 0)
    check(slot == XINPUT_SLOT[v] == img.grva(XINPUT_IAT), "%s: XInputGetState IAT slot %X, want %X" % (v, slot, XINPUT_SLOT[v]))
    allnames = {n for names in dlls.values() for n in names}
    for bad in ("GetRawInputData", "GetRawInputBuffer", "RegisterRawInputDevices", "RoGetActivationFactory", "GameInputCreate"):
        check(bad not in allnames, "%s: the game imports %s - PadLatency would miss that path" % (v, bad))
    for s in ("GameInput", "Windows.Gaming.Input", "GetRawInputData", "RegisterRawInputDevices"):
        check(img.data.find(s.encode()) < 0 and img.data.find(s.encode("utf-16le")) < 0, "%s: name string %s in the dump (dynamic load?)" % (v, s))
    check("DirectInput8Create" in dlls.get("DINPUT8.DLL", []) and "HidD_GetAttributes" in dlls.get("HID.DLL", []), v + ": DInput8 / HID imports")
    print("%s: pad APIs = XINPUT1_4 #2/#3 (IAT %X), DINPUT8 (kb/mouse), HID.DLL (Sony pads); no RawInput / GameInput / WGI" % (v, slot))

# ---- 3. wiring ----
sys.path.insert(0, str(ROOT / "tools")); import unit_source  # noqa: E402  (a .cpp with its src/<stem>/ parts inlined, rewrite M4)
src = lambda n: unit_source.read(EfSrc(ROOT) / n) if n.endswith(".cpp") else (EfSrc(ROOT) / n).read_text(encoding="utf-8")  # noqa: E731
dm, efp = src("dllmain.cpp"), src("ef_present.cpp")
lat = (ROOT.parent / "perf" / "latency.cpp").read_text(encoding="utf-8")
check("lc.padLatency = [](const wchar_t* iniPath) { return padlat::Wanted(iniPath); };" in dm and
      'if (!set.ts && c.controllerFeatures && c.padLatency(c.iniPath)) set.ts = 1, set.tsForPad = true;' in lat, "PadLatency does not turn TS on")
i_pl, i_efp = dm.find("padlat::Start(li)"), dm.find("efpresent::Start(pr)")
check(0 < i_pl < i_efp, "dllmain: padlat::Start must run before efpresent::Start")
check("li.tsRing = reinterpret_cast<const volatile int64_t*>(lat_ring);" in dm and "if (latency::TsInstalled())" in dm[dm.find("PadLatency (padlat.cpp"):i_pl],
      "dllmain: TS ring handed over only when TS is installed")
check("padlat::OnPresent(static_cast<ID3D12CommandQueue*>(f->queue), f->qpc);" in efp and "padlat::WantsPresentHook()" in efp,
      "ef_present: OnPresent feed / Present hook gate")
bb = (ROOT / "build.bat").read_text(encoding="utf-8")
check("..\\input\\padlat.cpp" in bb and "build\\padlat.obj" in bb.split("link /nologo")[1], "build.bat")
check("../input/padlat.cpp" in (ROOT / "CMakeLists.txt").read_text(encoding="utf-8"), "CMakeLists.txt")
ini = (ROOT / "Nioh3EngineFix.ini").read_text(encoding="utf-8")
check(re.search(r"^PadLatency = 0$", ini, re.M) and re.search(r"^PadLatencyReportSec = 30$", ini, re.M), "ini keys")
core = src("padlat_core.h")
check("kTriggerThreshold = 30" in core and "kLeftDeadzone = 7849, kRightDeadzone = 8689" in core, "XInput thresholds")
print("wiring: TS on for PadLatency, start order, TS ring hand-off, ef_present feed + hook gate, build files, ini keys")

if fails:
    print("FAILED (%d):" % len(fails))
    for f in fails:
        print("  - " + f)
    sys.exit(1)
print("PADLAT: ALL PASSED")
