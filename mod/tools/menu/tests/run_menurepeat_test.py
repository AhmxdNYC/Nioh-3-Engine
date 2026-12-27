"""Offline build+run of menurepeat_test.cpp (#137071 hold-to-repeat in game menus) + checks menu.cpp wires it into the pad hook. No game needed."""
import sys, pathlib; sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[3] / "Nioh3EngineFix" / "tests")); import menu_src  # where the menu is
import pathlib, subprocess, sys
ROOT = pathlib.Path(__file__).resolve().parent.parent
REPO = ROOT.parents[2]
OUT = ROOT / "build" / "menutest-menurepeat_test"
OUT.mkdir(parents=True, exist_ok=True)
setup = next((p for p in (REPO / "tools/msvc/setup_x64.bat", pathlib.Path.home() / "nioh3-engine/tools/msvc/setup_x64.bat") if p.exists()), None)
mc = menu_src.unit()
for need, why in (("menurepeat::Step(g_mrep[idx], raw, act, t, g_cfg.gmRepeatSpeed)", "pad hook must run the repeat step"),
                  ("g_cfg.gmRepeat && g_gameMenuOpen && !g_open && !s.latch", "repeat only while a game menu is open and the mod menu is closed"),
                  ('!strcmp(key, "GameMenuRepeat")', "rows must be on Settings > Game"),
                  ('reports::SetStateF("game menu gate"', "#183 report snapshot must show which game signal holds the gate"),
                  ("gamegate::From(s, have, tool ? tool->stop_flags() : -1, g_cfg.pauseSrc, g_blkSeen)", "the gates must come from the GameState tool's sample (tools/gamestate/tests/game_gate_test.cpp checks the rule)"),
                  ("g_gameMenuLive = g.live ? 1 : 0;", "#192 stick pulses follow the raw signals"),
                  ("g_loadPad = g_loadTail.Update(s, have);", "12-26: the pad must know a load and what is left of it"),
                  ("!s.latch && !noMenu;", "12-26: no D-pad pulses and no stick hold-back from a load's menu signal"),
                  ("noMenu = gamegate::NoMenuYet(loadPad, g_stopPaused, stops);", "12-26: ... as the game says it at this pad read, not at the last picture"),
                  ("s.loadHeld = gamegate::LoadHeld(s.loadHeld, raw, loading);", "12-26: what is held since a load"),
                  ("g.wButtons &= (WORD)~s.loadHeld;", "12-26: ... stays hidden until released"),
                  ("g_gameMenuStick = g.stick ? 1 : 0;", "#140978/#196 stick hold-back"),
                  ("g_gameMenuLive != 0);", "#192 stick D-pad pulses must pass the live gate"),
                  ("if (act && alive && g_gameMenuStick && (g.sThumbLX || g.sThumbLY))", "#140978 pad hook must centre the left stick in time-running game menus")):
    if need not in mc: sys.exit("FAIL: " + why)
src = ROOT / "tests/menurepeat_test.cpp"
exe = OUT / "menurepeat_test.exe"
batch = OUT / "menurepeat_build.cmd"
batch.write_text('@echo off\n' + (f'call "{setup}" >nul || exit /b 1\n' if setup else '') +
    f'cl /nologo /O2 /MT /Gy /EHsc /std:c++17 /W4 /permissive- /DUNICODE /D_UNICODE "{src}" /Fo"{OUT}\\\\" /Fe"{exe}" /link /OPT:REF\nexit /b %errorlevel%\n')
r = subprocess.run(["cmd.exe", "/d", "/c", str(batch)], capture_output=True, text=True)
if r.returncode:
    print(r.stdout[-6000:], r.stderr[-2000:]); sys.exit("build failed")
r = subprocess.run([str(exe)], capture_output=True, text=True, timeout=30)
print(r.stdout.strip(), r.stderr.strip())
sys.exit(r.returncode)
