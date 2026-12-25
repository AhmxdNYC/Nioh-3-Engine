"""Offline production DIB checks and CPU draw timing. Never opens or accesses the game."""
import re
from pathlib import Path
import subprocess
import sys

root = Path(__file__).resolve().parents[1]
out = root / 'build/ring-test'
out.mkdir(parents=True, exist_ok=True)
sources = ('frame_meter_test', 'frame_meter_ki_test', 'frame_meter_kipress_test',
           'frame_meter_position_test', 'frame_meter_count_test', 'negki_meter_test')  # frame_meter_draw_test: build.bat; practice_stats_test: Training's
for name in sources:
    exe = out / (name + '.exe')
    result = subprocess.run([sys.executable, '-m', 'ziglang', 'cc', '-target', 'x86_64-windows-gnu',
        '-O2','-UNDEBUG', '-fms-extensions', '-Wall', str(root / 'tests' / (name + '.c')),
        '-o', str(exe), '-lgdi32', '-lmsimg32'], text=True, capture_output=True)
    if result.returncode:
        print(result.stdout, result.stderr)
        sys.exit(result.returncode)
    args = []
    result = subprocess.run([str(exe), *args], cwd=out, text=True, capture_output=True, timeout=180)
    print(result.stdout, end='', flush=True)
    (out / (name + '.txt')).write_text(result.stdout + result.stderr)
    if result.returncode:
        print(result.stderr)
        sys.exit(result.returncode)

# Rendering remains independent of menu visibility and must repaint with a frozen sampler.
game = (root / '../frame_meter/frame_meter_game.h').read_text()
# 4b1802ac (human #156704): the meter also hides while the menustate gate reports a game menu (not the Practice freeze, #156832)
assert 'const int want = scope && FmPanels() && gameOk && fg && !loading && !gameMenu;' in game
assert 'memcmp(&lastCfg, &g_pst, sizeof lastCfg)' in game
# 4b1802ac: the window is placed by FmPlaceMeter from FrameMeterScale / X / Y; its height is still FmDrawHeight of the scaled window
# (FmPlaceShown: the same place, or beside the open mod menu; its rules are tested in frame_meter_draw_test)
assert 'const FmPlace pl = FmPlaceShown(cr.right, cr.bottom, g_pst.v[PS_FRAME_SCALE], g_pst.v[PS_FRAME_X], g_pst.v[PS_FRAME_Y], menu, &g_fm_beside);' in game
draw = (root / '../frame_meter/frame_meter_draw.h').read_text()
assert 'const int hh = pl.h;' in game and 'FmDrawHeight(sw, sH)' in draw
# tools batch B: the Frame Meter keys are the meter's own ([FrameMeter] of Nioh3FrameMeter.ini, frame_meter/fm_settings_calc.h);
# the FrameMeterStyle row stays on PS_FRAME_STYLE and an in-game change is written to [FrameMeter], never to Training's [Practice]
spec = (root / '../frame_meter/fm_settings_calc.h').read_text()
assert '{PS_FRAME_STYLE, "FrameMeterStyle",' in spec
fmc = (root / '../framemeter/framemeter.c').read_text()
assert 'WritePrivateProfileStringA("FrameMeter", FmsSpecOf(t[i])->key, b, g_fm_ini)' in fmc
assert 'WritePrivateProfileStringA("Practice"' not in fmc, 'framemeter.c writes [Practice]'
# regression #157059: FrameMeterScale / X / Y ini read + clamp through the real PstKey / PstLoadIni / reload code
# ('frame_meter_ini_test')
result = subprocess.run([sys.executable, '-I', str(root / 'tests' / 'frame_meter_ini_test.py')], text=True, capture_output=True, timeout=300)
print(result.stdout, end='', flush=True)
if result.returncode:
    print(result.stderr)
    sys.exit(result.returncode)
print('ALL PASSED: frame state, Ki, counts, position, settings, renderer, persistence wiring and menu visibility')
