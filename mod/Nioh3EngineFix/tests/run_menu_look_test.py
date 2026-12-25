"""Offline build+run of menu_look_test.cpp (the new menu look on the real menu model). No game needed.

Pictures of every page: run_menu_look_test.py <Nioh3MenuUi.dll> <folder> writes PNGs with the real painter (needs Pillow).
--outfits: the built Nioh3Outfits.dll draws its own two pages instead of the stand-in (tests/menu_look_outfits.h).
The built Nioh3ModCombos.dll, when it is there, draws its own tab from the list in tests/fake_core.c.
The Roguelike's page the same way, from build/rl_page_look.dll (mod/roguelike/tests/rl_page_look.cpp): its real page in every moment of a run."""
import sys, pathlib; sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent)); import menu_src  # where the menu is
import os, pathlib, subprocess, sys, tempfile
ROOT = pathlib.Path(__file__).resolve().parent.parent
REPO = ROOT.parent.parent
REAL = "--outfits" in sys.argv
if REAL:
    sys.argv.remove("--outfits")
OUTFITS = REPO / "mod/outfits/build/Nioh3Outfits.dll"
if REAL and not OUTFITS.exists():
    sys.exit(f"{OUTFITS} is not built: run mod/outfits/build.bat first")
MODCOMBOS = REPO / "mod/modcombos/build/Nioh3ModCombos.dll"
ROGUELIKE = REPO / "mod/roguelike/build/rl_page_look.dll"
OUT = ROOT / "build" / ("menutest-menu_look_outfits" if REAL else "menutest-menu_look")  # both may run at the same time
OUT.mkdir(parents=True, exist_ok=True)
setup = next((p for p in (REPO / "tools/msvc/setup_x64.bat", pathlib.Path(r"D:/nioh3-wt/rc-187/tools/msvc/setup_x64.bat")) if p.exists()), None)
ROWS = ' '.join(f'"{p}"' for p in sorted((ROOT / 'src').glob('ef_rows*.cpp')))  # Engine Fix's own menu rows (its section)
src = ROOT / "tests/menu_look_test.cpp"
exe = OUT / "menu_look_test.exe"
batch = OUT / "menu_look_build.cmd"
batch.write_text('@echo off\n' + (f'call "{setup}" >nul || exit /b 1\n' if setup else '') +
    # 2.0.28: stand-in Nioh3Training / Nioh3StyleMeter / Nioh3ExtraWeapons / Nioh3BossRush / Core (v4 service registry) DLLs next to the exe (own tabs, Page Providers)
    ''.join(f'cl /nologo /LD /MT /W4 /std:c11 "{ROOT / "tests" / (f + ".c")}" /Fo"{OUT}\\\\" /Fe"{OUT / (f + ".dll")}" || exit /b 1\n'
            for f in ("fake_training", "fake_stylemeter", "fake_extraweapons", "fake_bossrush", "fake_carnage", "fake_outfits", "fake_soulcores", "fake_framemeter", "fake_colorfilters", "fake_camki", "fake_section", "fake_skiploadprompt", "fake_streaming", "fake_training_pages", "fake_core")) +
    f'cl /nologo /O2 /MT /Gy /EHsc /std:c++17 {menu_src.CL} /W4 /permissive- /DUNICODE /D_UNICODE "{src}" {ROWS} /Fo"{OUT}\\\\" /Fe"{exe}" /link /OPT:REF kernel32.lib user32.lib\nexit /b %errorlevel%\n')
r = subprocess.run(["cmd.exe", "/d", "/c", str(batch)], capture_output=True, text=True)
if r.returncode:
    print(r.stdout[-6000:], r.stderr[-2000:]); sys.exit("build failed")
env = dict(os.environ)
env.pop("N3_LOOK_TOOL", None)
env.pop("N3_LOOK_OUTFITS", None)
env.pop("N3_LOOK_MODCOMBOS", None)
env.pop("N3_LOOK_ROGUELIKE", None)
if ROGUELIKE.exists():
    env["N3_LOOK_ROGUELIKE"] = str(ROGUELIKE)
if MODCOMBOS.exists():  # not built: its tab shows its manifest row
    env["N3_LOOK_MODCOMBOS"] = str(MODCOMBOS)
if REAL:
    env["N3_LOOK_OUTFITS"] = str(OUTFITS)
dump = pathlib.Path(sys.argv[2]).resolve() if len(sys.argv) > 2 else None
if dump:
    dump.mkdir(parents=True, exist_ok=True)
    env.update(N3_LOOK_TOOL=str(pathlib.Path(sys.argv[1]).resolve()), N3_LOOK_DUMP=str(dump))
# its fake game folder: one per run (the test loads DLLs from it, so it cannot delete it itself)
with tempfile.TemporaryDirectory(prefix="n3look-", ignore_cleanup_errors=True) as tmp:
    r = subprocess.run([str(exe)], capture_output=True, text=True, timeout=180, env={**env, "TMP": tmp, "TEMP": tmp})
print(r.stdout.strip(), r.stderr.strip())
if dump:
    from PIL import Image
    for f in sorted(dump.glob("*.bgra")):
        name, size, _ = f.name.rsplit(".", 2)
        w, h = map(int, size.split("x"))
        px = Image.frombytes("RGBa", (w, h), f.read_bytes(), "raw", "BGRa").convert("RGBA")
        back = Image.new("RGBA", (w, h), (70, 78, 74, 255))  # a grey-green stand-in for the game behind the panel
        back.alpha_composite(px)
        back.convert("RGB").save(dump / (name + ".png"))
        f.unlink()
sys.exit(r.returncode)
