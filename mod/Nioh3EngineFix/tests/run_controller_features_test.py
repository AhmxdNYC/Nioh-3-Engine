"""[General] ControllerFeatures: ini rules, and every XInput entry point in the three mods is behind the switch. Windows: py -I <this>."""
import sys, pathlib; sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent)); import menu_src  # where the menu is
import pathlib, re, subprocess, sys, tempfile
HERE = pathlib.Path(__file__).resolve().parent; MOD = HERE.parents[1]
with tempfile.TemporaryDirectory() as d:
    d = pathlib.Path(d); exe = d / 'cf.exe'; ini = d / 'Mods/Tools/Menu/Nioh3Menu.ini'; ini.parent.mkdir(parents=True)
    subprocess.run([sys.executable, '-m', 'ziglang', 'cc', '-target', 'x86_64-windows-gnu', '-O2', *menu_src.GNU, str(HERE / 'controller_features_test.c'), '-o', str(exe)], check=True)
    for text, want in ((None, '11'), ('[General]\nEnabled = 1\n', '11'), ('[General]\nControllerFeatures = 1\n', '11'), ('[General]\nControllerFeatures = 0\n', '00')):
        ini.unlink(missing_ok=True)
        if text is not None: ini.write_text(text)
        got = subprocess.run([str(exe)], capture_output=True, text=True, check=True).stdout.strip()
        assert got == want, (text, got)
    # save keeps this session's value, changes the saved one, and leaves the rest of the ini alone
    ini.write_text('[General]\nEnabled = 1\n')
    got = subprocess.run([str(exe), '0'], capture_output=True, text=True, check=True).stdout.strip(); assert got == '1110', got
    assert 'Enabled = 1' in ini.read_text() and 'ControllerFeatures=0' in ini.read_text()
    got = subprocess.run([str(exe), '1'], capture_output=True, text=True, check=True).stdout.strip(); assert got == '0001', got
n = 0
# rewrite layout (#186944): Training sources are mod/Nioh3Training/src + the top-level feature folders; Boss Rematch is mod/boss_rematch
TR_DIRS = ('Nioh3Training/src', 'training', 'common', 'frame_meter', 'style_meter', 'soul_cores', 'negki_meter', 'boss_numbers', 'boss_vitals', 'practice')
for f in [g for d in TR_DIRS for g in (MOD / d).rglob('*.[ch]')] + list((MOD / 'boss_rematch').rglob('*.cpp')) + [g for g in (MOD / 'soulcores').rglob('*') if g.suffix in ('.c', '.cpp', '.h', '.inc') and 'tests' not in g.parts]:
    for i, line in enumerate(f.read_text(encoding='utf-8', errors='replace').splitlines(), 1):
        if 'GetProcAddress' in line and '"XInputGetState"' in line or '38E2C50)' in line:
            n += 1; assert 'ControllerFeaturesOn()' in line, f'{f.name}:{i} reads the pad without the switch'
def text(path):
    if path == 'menu.cpp':
        return menu_src.all_text()
    return (MOD / path).read_text(encoding='utf-8', errors='replace')
def body(path, head):
    s = text(path).replace('\r\n', '\n'); return s[s.index(head):][:200]
for path, head in (('soulcores/forms_steer.inc', 'void** FbXInputSlot() {'),  # F-sc: the Form Block pad hook moved to Nioh3SoulCores
                   ('boss_rematch/ui.cpp', 'void** FindXInputSlot() {'),
                   ('menu.cpp', 'bool InstallPadHook() {'), ('menu.cpp', 'void LoadOwnXInput() {')):
    assert 'if (!ControllerFeaturesOn()) return' in body(path, head), (path, head)
main = (MOD / 'Nioh3EngineFix/src/dllmain.cpp').read_text(encoding='utf-8', errors='replace') + (MOD / 'Nioh3EngineFix/src/ef_guards.cpp').read_text(encoding='utf-8', errors='replace')
for call in ('unfocused::Start(ui)', 'holdkeygap::Start(hki)'): assert 'if (ControllerFeaturesOn()) ' + call in main, call
dg = (MOD / 'diagnostics/diagnostics.cpp').read_text(encoding='utf-8', errors='replace')  # PadLatency lives there
assert 0 < dg.index('if (!ControllerFeaturesOn()) {') < dg.index('padlat::Start(li)')
assert 'if (ControllerFeaturesOn()) sonypad::Start(sp)' in (menu_src.DIR / 'menu_start.cpp').read_text(encoding='utf-8')
assert 'lc.controllerFeatures = ControllerFeaturesOn();' in (MOD / 'Nioh3EngineFix/src/ef_config.cpp').read_text(encoding='utf-8')
assert 'if (!c.controllerFeatures) set.hv = 0;' in (MOD / 'perf/haptics.cpp').read_text(encoding='utf-8')
assert 'if (!c.controllerFeatures) set.x1 = 0;' in (MOD / 'perf/cpucaves.cpp').read_text(encoding='utf-8')
assert 'if (!c.controllerFeatures) set.ik = 0;' in (MOD / 'perf/latency.cpp').read_text(encoding='utf-8')
print(f'PASS controller_features: ini rules, {n} direct reads, 4 hooks, 3 modules + PadLatency (Diagnostics), 3 patches')
# B8 (audit M23): Boss Rematch no longer has its own Controller features row (EngineFix's setting; the row wrote a stray
# Mods\BossRematch\Nioh3EngineFix.ini). The switch lives on EngineFix's own settings only.
r = '\n'.join(f.read_text(encoding='utf-8', errors='replace') for f in (MOD / 'boss_rematch').rglob('*.[ch]*'))
assert 'kItCtlFeat' not in r and 'CtlFeatToggle' not in r and 'ControllerFeaturesSave' not in r
print('PASS Boss Rematch: no Controller features row of its own (B8)')
# the setting is read and saved in Nioh3Menu.ini from whichever DLL runs the code, never in Nioh3EngineFix.ini
assert subprocess.run([sys.executable, '-I', str(HERE / 'controller_features_path_test.py')]).returncode == 0, 'controller_features_path_test'
