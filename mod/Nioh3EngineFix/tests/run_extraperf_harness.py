"""run_extraperf_harness.py - offline tests of the Extra performance options (../perf/extraperf.cpp / .asm, 1.7.59). Not a game test.

    py -I tests/run_extraperf_harness.py [path/to/Nioh3.dump.exe]

1. Builds tests/extraperf_harness.cpp + .asm with ../perf/extraperf.cpp + .asm and runs it: every render-config field per level
   (min / scale / constant), no compounding when the engine does not re-fill a field, switching off restores the engine value,
   nothing outside the fields written; the GI cave (scale x level, floor 0.1), the meshlet LOD cave (rdx passed through, x level,
   cap 10, no compounding, restore), the GPU particle caves (global = register x level, the register and rax kept); presets.
2. Dump: GIS1-4 call GiScaleLookup 187A50 from GiRenderScalesApply with ecx = 0 / ebx / 2 / 3; EPL1 calls 2353C0 with
   rcx = [rdi+18h]; EPF1 / EPF2 store xmm1 / xmm2 (view+2650h / +2654h) to 4566008 / 4566000, the globals the effect DL
   recorders read; the RCO site is still right after ApplyGraphicsSettings; ApplyVolumetricQuality / ApplyAmbientOcclusion /
   ApplyMotionBlurQuality write the fields as extraperf.h says; the RenderConfig ctor types (ints 0x40C / 0x410 / 0xB44 /
   0x12F4 / 0x13DC, floats 0xAF4 / 0xAF8).
3. Source wiring: build.bat / CMakeLists, dllmain groups / targets / install / stats line, menu rows, ini keys, each row switched live by name.
Must end ALL PASSED.
"""
import sys, pathlib; sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent)); import menu_src  # where the menu is
import sys as _efs_sys, pathlib as _efs_pl; _efs_sys.path.insert(0, str(_efs_pl.Path(__file__).resolve().parents[1] / "tools")); from ef_src import EfSrc  # src/ + feature folders (TASK #186944)
import mmap
import os
import re
import pathlib
import struct
import subprocess
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
REPO = ROOT.parent.parent
# Part 2 checks fixed v2.02 RVAs, so it needs the decrypted v2.02 dump (stamp 6AA7C106): argv[1], else re\Nioh3.dump.exe of this
# checkout, else the shared one tools/anybuild_patterns.py names (V202). Absent or another build: part 2 is skipped with a
# "SKIP (dumps: ...)" line, which fastrel reports as SKIP (never PASS); parts 1 and 3 still run.
V202_STAMP = 0x6AA7C106
V202_DUMP = pathlib.Path(r"D:\nioh3-re\exe-baseline-pre-dlc2-e22c4a63\Nioh3.dump.exe")
DUMPS = [pathlib.Path(sys.argv[1])] if len(sys.argv) > 1 else [REPO / "re" / "Nioh3.dump.exe", V202_DUMP]


def pe_stamp(b):
    pe = int.from_bytes(b[0x3C:0x40], "little")
    return int.from_bytes(b[pe + 8:pe + 12], "little") if b[pe:pe + 4] == b"PE\0\0" else None


def load_v202():
    """(image bytes, None) for the first v2.02 dump found, else (None, why)"""
    why = []
    for p in DUMPS:
        if not p.is_file():
            why.append("%s not found" % p)
            continue
        b = p.read_bytes()
        st = pe_stamp(b)
        if st == V202_STAMP:
            print("dump: %s (v2.02, stamp %08X)" % (p, st))
            return b, None
        why.append("%s is stamp %s, not v2.02 %08X" % (p, "%08X" % st if st is not None else "?", V202_STAMP))
    return None, "; ".join(why)
OUT = ROOT / "build" / "eptest"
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
    'ml64 /nologo /c /W3 /Fo"{o}\\ep_caves.obj" "{s}\\..\\..\\perf\\extraperf.asm" && '
    'ml64 /nologo /c /W3 /Fo"{o}\\ep_probe.obj" "{t}\\extraperf_harness.asm" && '
    'cl /nologo /O2 /MT /EHsc /std:c++17 /W4 /permissive- /DUNICODE /D_UNICODE "{t}\\extraperf_harness.cpp" "{s}\\..\\..\\perf\\extraperf.cpp" '
    '"{o}\\ep_caves.obj" "{o}\\ep_probe.obj" /Fo"{o}\\\\" /Fe"{o}\\extraperf_harness.exe" /link kernel32.lib'
).format(o=OUT, t=ROOT / "tests", s=EfSrc(ROOT))
r = subprocess.run('cmd /s /c "' + cmd + '"', capture_output=True, text=True)
if r.returncode:
    print(r.stdout[-4000:], r.stderr[-2000:])
    sys.exit("compile failed")
warn = [l for l in r.stdout.splitlines() if "warning" in l]
check(not warn, "compiler warnings: %s" % warn[:3])
r = subprocess.run([str(OUT / "extraperf_harness.exe")], capture_output=True, text=True, timeout=120)
print(r.stdout.strip())
check(r.returncode == 0 and "ALL PASSED" in r.stdout, "harness failed")

img, _skip = load_v202()
if img is None:
    print("SKIP (dumps: %s) - part 2 (v2.02 dump byte checks) skipped; parts 1 and 3 ran" % _skip)
else:


    def call_target(at):
        assert img[at] == 0xE8
        return at + 5 + int.from_bytes(img[at + 1:at + 5], "little", signed=True)


    def rip_store(at):  # F3 0F 11 modrm disp32 (8 bytes)
        return at + 8 + int.from_bytes(img[at + 4:at + 8], "little", signed=True)


    def i32(at):
        return struct.unpack_from("<i", img, at)[0]


    for at in (0x18745A, 0x187464, 0x187471, 0x18747F):
        check(call_target(at) == 0x187A50, "GIS %X does not call GiScaleLookup" % at)
    check(img[0x187458:0x18745A] == bytes.fromhex("33C9"), "GIS1 ecx = 0 changed")
    check(img[0x187469:0x18746E] == bytes.fromhex("B902000000") and img[0x187476:0x18747B] == bytes.fromhex("B903000000"), "GIS3/4 ecx")
    check(img[0x187A50:0x187A54] == bytes.fromhex("4883EC78"), "GiScaleLookup prologue changed")
    check(call_target(0x233A49) == 0x2353C0 and img[0x233A42:0x233A49] == bytes.fromhex("488B4F18488BD6"), "EPL1 changed")
    check(rip_store(0x4A5B76) == 0x4566008 and img[0x4A5B76:0x4A5B7A] == bytes.fromhex("F30F110D"), "EPF1 is not movss [4566008], xmm1")
    check(rip_store(0x4A5B7E) == 0x4566000 and img[0x4A5B7E:0x4A5B82] == bytes.fromhex("F30F1115"), "EPF2 is not movss [4566000], xmm2")
    check(img[0x4A5B18:0x4A5B30] == bytes.fromhex("F30F109154260000F30F108950260000F30F10814C260000"), "xmm2/xmm1/xmm0 sources changed")
    check(img[0x39B7C1:0x39B7D0] == bytes.fromhex("488B06488BCE498B17FF90B8040000"), "RCO1 site changed")
    check(call_target(0x39B7BC) == 0x39A39C, "39B7BC is not ApplyGraphicsSettings")
    # appliers write what extraperf.h says
    av = img[0x39B080:0x39B0E8]
    for off in (0x13DC, 0x7B4):
        check(struct.pack("<I", off) in av, "ApplyVolumetricQuality no longer touches S+%X" % off)
    # VOLUMETRIC LIGHTEST (cold branch 1995D41, reached by je at 39B08A): ScatterScale x const, X = Z = 0 - what XFOG 3 writes
    check(img[0x39B08A:0x39B08C] == bytes.fromhex("0F84") and i32(0x39B08C) + 0x39B090 == 0x1995D41, "LIGHTEST branch moved")
    check(img[0x1995D4D:0x1995D77] == bytes.fromhex("F3410F108198130000F30F590576E42302F3410F1181981300004183A1DC130000004183A1E013000000"),
          "VOLUMETRIC LIGHTEST no longer zeroes S+1398 / 13DC / 13E0")
    check(struct.unpack_from("<f", img, 0x1995D5E + 0x223E476)[0] == 0.0, "LIGHTEST ScatterScale factor is not 0.0")
    check(bytes.fromhex("C7818C18000001000000") in img[0x39B4A4:0x39B545] and bytes.fromhex("83A18C18000000") in img[0x39B4A4:0x39B545],
          "ApplyMotionBlurQuality S+188C writes changed")
    check(struct.pack("<I", 0x12F4) in img[0x39B20C:0x39B330], "ApplyAmbientOcclusion S+12F4")
    # #67772 XSSR: ApplySsrQuality 39B0E8 (called every tick from ApplyGraphicsSettings at 39A6F6) looks the RLR object up with
    # 2386FC([[4759910]+530], EF3D849D), writes its +B8 half-size flag and scales S+107C; XSHARP: FsrConfigApply 2998B4C stores the
    # float sharpness to S+1F58 and enableSharpening 1 to S+1F54, and ApplyGraphicsSettings calls it through [[app+608]]+10h (39AEFB)
    check(call_target(0x39A6F6) == 0x39B0E8, "39A6F6 is not ApplySsrQuality")
    check(img[0x39B0F7:0x39B0FA] == bytes.fromhex("488B0D") and i32(0x39B0FA) + 0x39B0FE == 0x4759910, "SSR manager global moved")
    check(img[0x39B0FE:0x39B10A] == bytes.fromhex("BA9D843DEF488B8930050000") and call_target(0x39B10A) == 0x2386FC, "SSR lookup call changed")
    check(img[0x2386FC:0x238707] == bytes.fromhex("48895C24104889742420 57".replace(" ", "")), "2386FC prologue changed")
    ssr = img[0x39B0E8:0x39B20A]
    check(bytes.fromhex("41C782B800000001000000") in ssr and bytes.fromhex("C780B800000001000000") in ssr and bytes.fromhex("458982B8000000") in ssr, "ApplySsrQuality +B8 flag writes changed")
    check(struct.pack("<I", 0x107C) in ssr, "ApplySsrQuality S+107C")
    fsr = img[0x2998B4C:0x2998CE4]
    check(bytes.fromhex("F30F118258 1F0000".replace(" ", "")) in fsr and bytes.fromhex("C682541F000001") in fsr, "FsrConfigApply S+1F58 / 1F54 writes changed")
    check(img[0x39AEEC:0x39AEFE] == bytes.fromhex("488B8908060000 4885C9 7406 488B01 FF5010".replace(" ", "")), "upscaler config vcall changed")
    # RenderConfig ctor defaults (types)
    ctor = img[0x6C1ED4:0x6C1ED4 + 19000]
    check(bytes.fromhex("C7800C04000020000000") in ctor and bytes.fromhex("C7801004000000010000") in ctor, "ctor cloud ray samples 32 / 256 (int)")
    check(bytes.fromhex("C783F80A00000000FA43") in ctor, "ctor ShadowEraseFarStart float 500")

# Every render-config field we write is the one its name says, on every dump present: the game's own field list (lea the name, then
# mov qword [rsp+28h], offset) has that name at that offset. Not in that list: FsrSharpness (FsrConfigApply above); a colour's g, b, a follow its r.
FIELDS = [(int(o, 16), n.split(".r")[0]) for o, n in re.findall(r'\{0x([0-9A-F]+), "([\w.]+)", (?:true|false)\}', (REPO / "mod/perf/extraperf.cpp").read_text(encoding="utf-8"))
          if n != "FsrSharpness" and n[-2:] not in (".g", ".b", ".a")]
check(len(FIELDS) >= 16, "extraperf.cpp: only %d render-config fields found" % len(FIELDS))
def listed(b, off):
    for m in re.finditer(re.escape(b"\x48\xC7\x44\x24\x28" + struct.pack("<I", off)), b):
        for a in range(m.start() - 1, m.start() - 70, -1):
            if b[a] in (0x48, 0x4C) and b[a + 1] == 0x8D and b[a + 2] & 0xC7 == 5:
                t = a + 7 + struct.unpack_from("<i", b, a + 3)[0]
                s = b[t:t + 90].split(b"\0")[0] if 0 < t < len(b) else b""
                if re.fullmatch(rb"[A-Z]\w{4,80}", s):
                    yield s.decode()
                    break
for p, stamp in ((V202_DUMP, V202_STAMP), (pathlib.Path(r"D:\nioh3-re\exe-dlc2-day1\Nioh3.dump.exe"), 0x6B1FC343), (pathlib.Path(r"D:\nioh3-re\exe-dlc2-30002\Nioh3.dump.exe"), 0x6B223E95), (pathlib.Path(r"D:\nioh3-re\exe-dlc3-30101\Nioh3.dump.exe"), 0x6B2D0427)):
    b = p.read_bytes() if p.is_file() else b""
    if pe_stamp(b[:0x1000]) != stamp:
        print("SKIP (dumps: no dump %08X at %s) - field names not checked there" % (stamp, p))
        continue
    for off, name in FIELDS:
        got = set(listed(b, off))
        check(got == {name}, "%08X: the game has %s at S+%X, not %s" % (stamp, sorted(got) or "nothing", off, name))
    print("%08X: %d render-config fields have the names we use" % (stamp, len(FIELDS)))

# #67772 XSSR any build: ApplySsrQuality's RLR lookup found by its own bytes (no RVA) on every dump present, and the table
# offset the mod reads from it (SsrTableOffset = disp32 of mov rcx,[rcx+disp32]): 530h on v2.02, 538h on 3.00.01 / 3.00.02.
SSR_RX = re.compile(rb"\x48\x8B\x0D....\xBA\x9D\x84\x3D\xEF\x48\x8B\x89(....)\xE8", re.S)
for build, stamp, want, paths in (("v2.02", V202_STAMP, 0x530, DUMPS),
                                  ("3.00.01", 0x6B1FC343, 0x538, [pathlib.Path(r"D:\nioh3-re\exe-dlc2-day1\Nioh3.dump.exe")]),
                                  ("3.00.02", 0x6B223E95, 0x538, [pathlib.Path(r"D:\nioh3-re\exe-dlc2-30002\Nioh3.dump.exe")]),
                                  ("3.01.01", 0x6B2D0427, 0x538, [pathlib.Path(r"D:\nioh3-re\exe-dlc3-30101\Nioh3.dump.exe")])):
    dimg = None
    for dp in paths:
        if dp.is_file():
            with open(dp, "rb") as fh:
                dm = mmap.mmap(fh.fileno(), 0, access=mmap.ACCESS_READ)
            if pe_stamp(dm) == stamp:
                dimg = dm
                break
            dm.close()
    if dimg is None:
        print("SKIP (dumps: no %s dump (stamp %08X) at %s) - XSSR any-build check for %s skipped" % (build, stamp, ", ".join(map(str, paths)), build))
        continue
    hits = [(m.start(), struct.unpack("<I", m.group(1))[0]) for m in SSR_RX.finditer(dimg)]
    dimg.close()
    check(len(hits) == 1 and hits[0][1] == want, "XSSR %s: ApplySsrQuality lookup %s (want one hit, table +%X)" %
          (build, ["%X: +%X" % h for h in hits], want))
    if len(hits) == 1:
        print("XSSR %s: ApplySsrQuality lookup at %X, table [mgr+%X]" % (build, hits[0][0], hits[0][1]))


src = EfSrc(ROOT)
dm = (src / "dllmain.cpp").read_text(encoding="utf-8")
groups = {g["group"]: g["resolve"] for g in __import__("json").loads((ROOT / "patches.json").read_text(encoding="utf-8"))["groups"]}  # M3 D-F1: group conditions live in patches.json
check(groups.get("RCO") == "samelook::RcoIni() != 0 || extraperf::Wanted()", "patches.json groups: RCO rides on Extra performance")
check(all(groups.get(g) == "extraperf::Wanted()" for g in ("GIS", "EPL", "EPF")), "patches.json groups: GIS/EPL/EPF = extraperf::Wanted()")
inst = (src / "ef_install.cpp").read_text(encoding="utf-8")
check("GEN_FOR_EACH_GROUP(GEN_GROUP_ON)" in inst, "ef_install.cpp resolves groups from the generated manifest")
check("extraperf::Configure(ep)" in dm, "dllmain.cpp does not configure Extra performance")
for s in ("fixCtx.group = expGroup", "fixCtx.item = findItem"):
    check(s in inst, "ef_install.cpp lacks: " + s)
check("extraperf::StatusLine" in (src / "ef_stats.cpp").read_text(encoding="utf-8"), "ef_stats.cpp: no Extra performance line")
check("kLastTarget = gen::kTargetCount - 1" in (src / "ef_patch.cpp").read_text(encoding="utf-8"), "ef_patch.cpp: not every target gets a trampoline")
si = (src / "samelookinstall.cpp").read_text(encoding="utf-8")
for s in ("extraperf::InstallSsr(Host(c))", "extraperf::InstallSites(Host(c))", "h.group = c.group", "h.item = c.item"):
    check(s in si, "samelookinstall.cpp lacks: " + s)
# M5 F3: Extra performance wires its own sites (extraperf_install.cpp); dllmain only lends expGroup / findItem
ei = (src / "extraperf_install.cpp").read_text(encoding="utf-8")
for s in ("extraperf::SetGiInstalled", "extraperf::SetLodInstalled", "extraperf::SetFxInstalled", "extraperf::SetRcoInstalled",
          "extraperf::SetRdDraw", "extraperf::SetRdPlace", "extraperf::SetRdChar", "extraperf::SetRdProp", "extraperf::SetResInstalled",
          "extraperf::SetSsrInstalled", 'h.group("GIS"', 'h.group("EPL"', 'h.group("EPF"', 'h.group("XRS"', 'h.group("RDD"',
          'h.group("RDP"', 'h.group("RDC"', 'h.group("RDF"'):
    check(s in ei, "extraperf_install.cpp lacks: " + s)
_pg = (src / "patches_gen.h").read_text(encoding="utf-8")
check("X(caveFxDraw)" in _pg, "patches_gen.h target table lacks caveFxDraw")
# #165835: kLastTarget must reach the last gen_header TARGETS entry (was pinned to caveHapSleep; broke when caveFgQueue was
# added). The rewrite derives it (kTargetCount - 1, checked above); here the generated target table must end at that entry.
_tl = re.search(r"TARGETS = \[(.*?)\]", (ROOT / "tools" / "gen_header.py").read_text(encoding="utf-8"), re.S)
_last = re.findall(r'"(\w+)"', _tl.group(1))[-1] if _tl else None
_ft = re.search(r"#define GEN_FOR_EACH_TARGET\(X\)(.*)", _pg)
check(bool(_last) and bool(_ft) and _ft.group(1).split()[-1:] == ["X(%s)" % _last],
      "patches_gen.h GEN_FOR_EACH_TARGET does not end at the last gen_header target (%s)" % _last)
check("extraperf::ApplyS(S)" in (src / "samelook.cpp").read_text(encoding="utf-8"), "samelook RcoApplyC does not call ApplyS")
mc = menu_src.all_text()  # rows in menu/items.h, actions in menu/actions.h
for s in ('"(XPRE)"', '"(XCLD)"', '"(XFOG)"', '"(XGI)"', '"(XSHD)"', '"(XSHF)"', '"(XLOD)"', '"(XTER)"', '"(XPRT)"', '"(XAO)"',
          '"(XFOGS)"', '"(XSSR)"', '"(XSHARP)"',
          '"Extra performance (changes the look)"', '"(RenderDistance)"'):
    check(s in mc, "menu (menu.cpp + menu/*.h) lacks: " + s)
# the menu holds the places; the rows are Engine Fix's section (ef_rows_gpu.cpp): each level with its own option, saved under its key
er = (src / "ef_rows_gpu.cpp").read_text(encoding="utf-8")
for key, opt in (("XCLD", "kClouds"), ("XFOG", "kFog"), ("XGI", "kGi"), ("XSHD", "kShadowDist"), ("XSHF", "kShadowFilter"), ("XLOD", "kGeometry"),
                 ("XTER", "kTerrain"), ("XPRT", "kParticles"), ("XAO", "kAO"), ("XFOGS", "kFogScale"), ("XSSR", "kSsr")):
    check(re.search(r'"ExtraPerf", "%s", [^\n]*LevelSave, LevelSet, extraperf::%s,' % (key, opt), er), "ef_rows_gpu.cpp: no level row " + key)
for s in ("extraperf::SetLevel(r.arg, v)", '"ExtraPerf", "XSHARP"', '"ExtraPerf", "RenderDistance"', '"ExtraPerf", "Preset"'):
    check(s in er, "ef_rows_gpu.cpp lacks: " + s)
bb = (ROOT / "build.bat").read_text(encoding="utf-8")
check("..\\perf\\extraperf.cpp" in bb and "..\\perf\\extraperf.asm" in bb and "build\\extraperf_caves.obj" in bb, "build.bat")
check("..\\perf\\extraperf_install.cpp" in bb and "build\\extraperf_install.obj" in bb, "build.bat: extraperf_install")
check("../perf/extraperf.cpp ../perf/extraperf.asm" in (ROOT / "CMakeLists.txt").read_text(encoding="utf-8"), "CMakeLists.txt")
ini = (ROOT / "Nioh3EngineFix.ini").read_text(encoding="utf-8", errors="replace")
check("XPOST" not in ini, "ini still lists XPOST (camera effects off is CamKi's own since 2.0.28)")
for k in ("[ExtraPerf]", "Enabled = 1", "Preset = 0", "XCLD = 0", "XFOG = 0", "XGI = 0", "XSHD = 0", "XSHF = 0", "XLOD = 0",
          "XTER = 0", "XPRT = 0", "XAO = 0", "RenderDistance = 1.00", "XFOGS = 0", "XSSR = 0", "XSHARP = 0", "5 = Extreme HQ"):
    check(k in ini, "ini lacks " + k)
# every Extra performance row is read and set live by its name (vpad 'menu set', LiveCtl): the menu has its place (RemotePlace
# asks the row's owner) and its row reads and sets the live value; every value: tests/golden/ef_rows_remote_gpu.txt
_places = (menu_src.DIR / "menu" / "sections.h").read_text(encoding="utf-8")
for name, place, now, put in (("XPRE", "kEpPre", "PresetNow", "PresetSet"), ("RenderDistance", "kRd", "DistanceNow", "DistanceSet"), ("XSHARP", "kSharp", "SharpNow", "SharpSet"),
                              *((k, "kEp%d" % i, "LevelNow", "LevelSet") for i, k in enumerate("XCLD XFOG XGI XSHD XSHF XLOD XTER XPRT XAO - XFOGS XSSR".split()) if k != "-")):
    check('{%s, "%s"}' % (place, name) in _places, "menu/sections.h kPlaces has no place for %s (%s)" % (name, place))
    check(re.search(r'\{\{\d+, "%s", (?:(?!\{\{).)*?, %s, \w+, %s,' % (name, now, put), er, re.S), "ef_rows_gpu.cpp: the row %s does not read and set the live value" % name)

print("\n".join("FAIL: " + f for f in fails) if fails else "ALL PASSED")
sys.exit(1 if fails else 0)
