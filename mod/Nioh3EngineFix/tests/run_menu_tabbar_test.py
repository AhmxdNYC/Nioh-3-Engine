"""Offline build+run of menu_tabbar_test.cpp (tab bar, LB/RB loop with Home, skip of unopenable tabs). No game needed."""
import sys, pathlib; sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent)); import menu_src  # where the menu is
import os, pathlib, subprocess, sys, tempfile
ROOT = pathlib.Path(__file__).resolve().parent.parent
REPO = ROOT.parent.parent
OUT = ROOT / "build" / "menutest-menu_tabbar"  # own folder: parallel runs shared menutest and broke each other's build (#165770)
OUT.mkdir(parents=True, exist_ok=True)
setup = next((p for p in (REPO / "tools/msvc/setup_x64.bat", pathlib.Path(r"D:/nioh3-wt/rc-187/tools/msvc/setup_x64.bat")) if p.exists()), None)
ROWS = ' '.join(f'"{p}"' for p in sorted((ROOT / 'src').glob('ef_rows*.cpp')))  # Engine Fix's own menu rows (its section)
src = ROOT / "tests/menu_tabbar_test.cpp"
exe = OUT / "menu_tabbar_test.exe"
batch = OUT / "menu_tabbar_build.cmd"
batch.write_text('@echo off\n' + (f'call "{setup}" >nul || exit /b 1\n' if setup else '') +
    # 2.0.28: stand-in Nioh3Training / Nioh3StyleMeter / Nioh3ExtraWeapons / Nioh3BossRush / Core (v4 service registry) DLLs next to the exe (own tabs, Page Providers)
    ''.join(f'cl /nologo /LD /MT /W4 /std:c11 "{ROOT / "tests" / (f + ".c")}" /Fo"{OUT}\\\\" /Fe"{OUT / (f + ".dll")}" || exit /b 1\n'
            for f in ("fake_training", "fake_stylemeter", "fake_extraweapons", "fake_bossrush", "fake_carnage", "fake_outfits", "fake_soulcores", "fake_framemeter", "fake_colorfilters", "fake_camki", "fake_section", "fake_streaming", "fake_fpsshaders", "fake_framepacing", "fake_skiploadprompt", "fake_diagnostics", "fake_training_pages", "fake_core")) +
    # C++ like Training's own tabs: the page runtime of mod/common/page_kit.h
    f'cl /nologo /LD /MT /W4 /EHsc /std:c++17 "{ROOT / "tests/fake_training_kit.cpp"}" /Fo"{OUT}\\\\" /Fe"{OUT / "fake_training_kit.dll"}" || exit /b 1\n' +
    f'cl /nologo /O2 /MT /Gy /EHsc /std:c++17 {menu_src.CL} /W4 /permissive- /DUNICODE /D_UNICODE "{src}" {ROWS} /Fo"{OUT}\\\\" /Fe"{exe}" /link /OPT:REF kernel32.lib user32.lib\nexit /b %errorlevel%\n')
r = subprocess.run(["cmd.exe", "/d", "/c", str(batch)], capture_output=True, text=True)
if r.returncode:
    print(r.stdout[-6000:], r.stderr[-2000:]); sys.exit("build failed")
# its fake game folder: one per run, gone afterwards (the test loads DLLs from it, so it cannot delete it itself)
with tempfile.TemporaryDirectory(prefix="n3tabbar-", ignore_cleanup_errors=True) as tmp:
    r = subprocess.run([str(exe)], capture_output=True, text=True, timeout=60, env={**os.environ, "TMP": tmp, "TEMP": tmp})
print(r.stdout.strip(), r.stderr.strip())
sys.exit(r.returncode)
