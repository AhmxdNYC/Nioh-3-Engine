"""Offline production DIB checks and CPU draw timing. Never opens or accesses the game."""
from pathlib import Path
import subprocess
import sys

root = Path(__file__).resolve().parents[1]
out = root / 'build/ring-test'
out.mkdir(parents=True, exist_ok=True)
sources = ('frame_meter_test', 'frame_meter_ki_test', 'frame_meter_kipress_test',
           'frame_meter_position_test', 'frame_meter_count_test', 'practice_stats_test', 'frame_meter_draw_test')
for name in sources:
    exe = out / (name + '.exe')
    result = subprocess.run([sys.executable, '-m', 'ziglang', 'cc', '-target', 'x86_64-windows-gnu',
        '-O2','-UNDEBUG', '-fms-extensions', '-Wall', str(root / 'tests' / (name + '.c')),
        '-o', str(exe), '-lgdi32', '-lmsimg32'], text=True, capture_output=True)
    if result.returncode:
        print(result.stdout, result.stderr)
        sys.exit(result.returncode)
    args = ['--check-only'] if name == 'frame_meter_draw_test' and '--measure' not in sys.argv else []
    result = subprocess.run([str(exe), *args], cwd=out, text=True, capture_output=True, timeout=180)
    print(result.stdout, end='', flush=True)
    (out / (name + '.txt')).write_text(result.stdout + result.stderr)
    if result.returncode:
        print(result.stderr)
        sys.exit(result.returncode)

# Rendering remains independent of menu visibility and must repaint with a frozen sampler.
game = (root / '../frame_meter/frame_meter_game.h').read_text()
# 4b1802ac (human #156704): the meter also hides while the EngineFix overlay gate reports a game menu (not the Practice freeze, #156832)
assert 'const int want = scope && FmPanels() && gameOk && fg && !loading && !gameMenu;' in game
assert 'memcmp(&lastCfg, &g_pst, sizeof lastCfg)' in game
# 4b1802ac: the window is placed by FmPlaceMeter from FrameMeterScale / X / Y; its height is still FmDrawHeight of the scaled window
assert 'const FmPlace pl = FmPlaceMeter(cr.right, cr.bottom, g_pst.v[PS_FRAME_SCALE], g_pst.v[PS_FRAME_X], g_pst.v[PS_FRAME_Y]);' in game
assert 'const int hh = pl.h;' in game and 'FmDrawHeight(sw, sH)' in game
keys = (root / '../practice/practice_stats_game.h').read_text()
# rewrite M7: PstKey reads the kPstKey table (index = PS_*); the FrameMeterStyle row must stay on PS_FRAME_STYLE
assert '"FrameMeterStyle",  // PS_FRAME_STYLE' in keys and 'static const char* PstKey(int what) { return kPstKey[what]; }' in keys
assert 'PstKey(i), PstToIni(i, PstDefault(i))' in keys
assert 'WritePrivateProfileStringA("Practice", PstKey(i), v, ini)' in keys
assert '\nFrameMeterStyle = 0\n' in (root / 'Nioh3Training.ini').read_text()
# regression #157059: FrameMeterScale / X / Y ini read + clamp through the real PstKey / PstLoadIni / reload code
# ('frame_meter_ini_test')
result = subprocess.run([sys.executable, '-I', str(root / 'tests' / 'frame_meter_ini_test.py')], text=True, capture_output=True, timeout=300)
print(result.stdout, end='', flush=True)
if result.returncode:
    print(result.stderr)
    sys.exit(result.returncode)
print('ALL PASSED: frame state, Ki, counts, position, settings, renderer, persistence wiring and menu visibility')
