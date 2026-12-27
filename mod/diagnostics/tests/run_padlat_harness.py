r"""run_padlat_harness.py - PadLatency offline tests (../padlat_core.h, ../padlat.cpp). Not a game test.

    py -I tests/run_padlat_harness.py [dump ...]    (default: every dump _gamedump.py finds)

1. Builds tests/padlat_harness.cpp + ../padlat.cpp (MSVC, no warnings) and runs it: change classes, synthetic 60 Hz frame timeline
   (stock + IK order) through the real tracker / ring / matcher with exact expected input->present and input->GPU-done, poll
   interval, expiry, ring under 4 producers, the real XInputGetState hook on a fake IAT slot (pass-through identical, counters,
   cost per call).
2. Each dump (3.00.02, 3.00.01, 2.02): the game's pad APIs are XINPUT1_4 #2 (XInputGetState, the hooked slot) + #3 (SetState), DINPUT8 (keyboard / mouse)
   and HID.DLL (Sony pads on the game's own reader threads); no RawInput / GameInput / Windows.Gaming.Input import or name string.
3. Source wiring: Engine Fix installs the TS probes for the sink's frame_stamps and hands their ring over only when they are in;
   Diagnostics asks for them, feeds OnPresent and keeps the Present hook; build file, ini keys.
Must end ALL PASSED.
"""
import pathlib
import re
import subprocess
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
EF = ROOT.parent / "Nioh3EngineFix"
sys.path.insert(0, str(EF / "tests")); import menu_src; from _gamedump import RVAS, dumps  # noqa: E401,E402
OUT = ROOT / "build" / "pltest"
OUT.mkdir(parents=True, exist_ok=True)
fails = []


def check(c, msg):
    if not c:
        fails.append(msg)
    return c


# ---- 1. harness ----
setup = ROOT.parent.parent / "tools" / "msvc" / "setup_x64.bat"
pre = ('call "%s" >nul && ' % setup) if setup.exists() else ""
cmd = pre + (
    'cl /nologo /O2 /MT /EHsc /std:c++17 /W4 /permissive- /DUNICODE /D_UNICODE "{s}\\tests\\padlat_harness.cpp" "{s}\\padlat.cpp" '
    '/Fo"{o}\\\\" /Fe"{o}\\padlat_harness.exe" /link kernel32.lib'
).format(o=OUT, s=ROOT)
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
XINPUT_SLOT = {"3.01.01": 0x3BF5C50, "3.00.02": 0x3BF0C50, "3.00.01": 0x3BEFC50, "2.02": 0x38E2C50}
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
sys.path.insert(0, str(EF / "tools")); import unit_source  # noqa: E402  (a .cpp with its src/<stem>/ parts inlined)
rd = lambda p: p.read_text(encoding="utf-8")  # noqa: E731
dm, lat = unit_source.read(EF / "src" / "dllmain.cpp"), rd(ROOT.parent / "perf" / "latency.cpp")
WAIT, BOOT, RUN = "Wait(t0, &ready)", "bootwait::Run(", "efinstall::Run("
ASK = "if (ControllerFeaturesOn() && diag::WantsFrameStamps()) latency::WantStamps();"


def ts_order(main, inst, feats):
    """main = the worker (dllmain.cpp) with bootwait::Run (bootwait.cpp) in place: it waits for the code, asks for the TS probes,
    then runs efinstall::Run (ef_install.cpp), whose InstallTo steps install the features in the order of kOrder (ef_features.cpp) and
    get as far as TS. "" = so, else what is wrong."""
    main, inst, feats = (re.sub(r"//[^\n]*", "", t) for t in (main, inst, feats))
    order = re.findall(r"&(\w+::k\w+)", feats.split("kOrder[] = {", 1)[1].split("};", 1)[0])
    if order.count("latency::kTS") != 1:
        return "TS is not once in kOrder"
    body = inst.split("\nResult Run(const Params& p) {", 1)[1].split("\n}\n", 1)[0]
    if main.count(RUN) != 1 or inst.count("InstallTo(") != body.count("InstallTo("):
        return "the install is not one efinstall::Run call"
    text = main.replace(RUN, RUN + body)  # the steps where the worker reaches them
    steps = [(m.start(), m[1]) for m in re.finditer(r"effeatures::InstallTo\(([\w:]+)", text)]
    if any(s not in order for _, s in steps):
        return "an InstallTo step is not in kOrder"
    install = next((at for at, s in steps if order.index(s) >= order.index("latency::kTS")), -1)
    if not 0 < text.find(WAIT) < text.find(ASK) < install:
        return "the TS probes are not switched on between the decrypt wait and their install"
    return ""


boot = rd(EF / "src" / "bootwait.cpp").split("\nvoid Run(const Settings& s, uint8_t* base, bool known) {", 1)[1].split("\n}\n", 1)[0]
check(dm.count(BOOT) == 1, "Engine Fix: the worker does not wait for the code exactly once")
worker = dm.replace(BOOT, boot + "\n" + BOOT)
src3 = worker, rd(EF / "src" / "ef_install.cpp"), rd(EF / "src" / "ef_features.cpp")
why = ts_order(*src3)
if check(not why, "Engine Fix: " + why):  # and the check itself sees each wrong order
    call = next(l for l in worker.splitlines() if RUN in l)
    wait = next(l for l in worker.splitlines() if WAIT in l)
    late, early = worker.replace(ASK, "").replace(call, call + "\n" + ASK), worker.replace(ASK, "").replace(wait, ASK + "\n" + wait)
    short = src3[1].replace("InstallTo(vrr::kVRRStart", "InstallTo(wcmem::kW2")
    first = worker.replace(ASK, "effeatures::InstallTo(latency::kTS, c);\n" + ASK)
    for what, bad in {"asked after the install": (late, *src3[1:]), "asked before the wait": (early, *src3[1:]), "never asked": (worker.replace(ASK, ""), *src3[1:]),
                      "install stops before TS": (worker, short, src3[2]), "TS installed before the question": (first, *src3[1:])}.items():
        check(bad != src3 and ts_order(*bad), "the TS order check misses: " + what)
check("if (!set.ts) set.ts = 1, set.tsForPad = true;" in lat, "latency.cpp: WantStamps does not turn TS on")
check("if (!latency::TsInstalled()) return 0;" in dm and "reinterpret_cast<const volatile int64_t*>(lat_ring), &lat_ringidx, &lat_ts, 4096" in dm,
      "Engine Fix: the TS ring is handed over only when TS is installed")
sink, dg = rd(ROOT / "dg_sink.cpp"), rd(ROOT / "diagnostics.cpp")
check("padlat::OnPresent(static_cast<ID3D12CommandQueue*>(f->queue), f->qpc);" in sink and "c.flags = N3PR_CF_HOOK;" in sink,
      "dg_sink: OnPresent feed / Present hook wanted")
check("s.frame_stamps = padlat::Wanted(ini) ? 1 : 0;" in sink and "if (dg::FrameStamps(s) && s.slots == 4096)" in dg and "padlat::Start(li);" in dg,
      "Diagnostics: asks for the stamps, takes the ring, starts")
bb = rd(ROOT / "build.bat")
check(" padlat.cpp" in bb and "build\\padlat.obj" in bb.split("link /nologo")[1], "build.bat")
ini = rd(ROOT / "Nioh3Diagnostics.ini")
check(re.search(r"^PadLatency = 0$", ini, re.M) and re.search(r"^PadLatencyReportSec = 30$", ini, re.M), "ini keys")
core = rd(ROOT / "padlat_core.h")
check("kTriggerThreshold = 30" in core and "kLeftDeadzone = 7849, kRightDeadzone = 8689" in core, "XInput thresholds")
print("wiring: TS on for PadLatency, TS ring hand-off, Present feed + hook, build file, ini keys")

if fails:
    print("FAILED (%d):" % len(fails))
    for f in fails:
        print("  - " + f)
    sys.exit(1)
print("PADLAT: ALL PASSED")
