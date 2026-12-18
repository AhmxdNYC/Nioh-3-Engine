"""[General] ControllerFeatures: ini rules, and every XInput entry point in the three mods is behind the switch. Windows: py -I <this>."""
import pathlib, re, subprocess, sys, tempfile
HERE = pathlib.Path(__file__).resolve().parent; MOD = HERE.parents[1]
with tempfile.TemporaryDirectory() as d:
    d = pathlib.Path(d); exe = d / 'cf.exe'; ini = d / 'Nioh3EngineFix.ini'
    subprocess.run([sys.executable, '-m', 'ziglang', 'cc', '-target', 'x86_64-windows-gnu', '-O2', str(HERE / 'controller_features_test.c'), '-o', str(exe)], check=True)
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
for f in [g for d in TR_DIRS for g in (MOD / d).rglob('*.[ch]')] + list((MOD / 'boss_rematch').rglob('*.cpp')):
    for i, line in enumerate(f.read_text(encoding='utf-8', errors='replace').splitlines(), 1):
        if 'GetProcAddress' in line and '"XInputGetState"' in line or '38E2C50)' in line:
            n += 1; assert 'ControllerFeaturesOn()' in line, f'{f.name}:{i} reads the pad without the switch'
def text(path):
    if path == 'Nioh3EngineFix/src/menu.cpp':  # rewrite M2/M9: menu.cpp + its menu/*.h pieces
        return '\n'.join(f.read_text(encoding='utf-8', errors='replace') for f in [MOD / path] + sorted((MOD / 'Nioh3EngineFix/src/menu').glob('*.h')))
    return (MOD / path).read_text(encoding='utf-8', errors='replace')
def body(path, head):
    s = text(path).replace('\r\n', '\n'); return s[s.index(head):][:200]
for path, head in (('boss_rematch/bosslog.cpp', 'void** FbXInputSlot() {'), ('boss_rematch/ui.cpp', 'void** FindXInputSlot() {'),
                   ('Nioh3EngineFix/src/menu.cpp', 'bool InstallPadHook() {'), ('Nioh3EngineFix/src/menu.cpp', 'void LoadOwnXInput() {')):
    assert 'if (!ControllerFeaturesOn()) return' in body(path, head), (path, head)
main = (MOD / 'Nioh3EngineFix/src/dllmain.cpp').read_text(encoding='utf-8', errors='replace')
for call in ('vpad::Start(vi)', 'padlat::Start(li)', 'sonypad::Start(spi)', 'holdkeygap::Start(hki)'): assert 'if (ControllerFeaturesOn()) ' + call in main, call
assert 'if (!ControllerFeaturesOn()) c.x1 = 0, c.ik = 0, c.hv = 0;' in main
print(f'PASS controller_features: ini rules, {n} direct reads, 4 hooks, 4 modules, 3 patches')
r = (MOD / 'boss_rematch/rematch.cpp').read_text(encoding='utf-8', errors='replace')
assert r.count('add(kItCtlFeat);') == 1 and r.count('CtlFeatToggle(dir)') == 1 and r.count('CtlFeatToggle(0)') == 1 and 'RESTART THE GAME to apply' in r
assert 'ControllerFeaturesSave(1)' in (MOD / 'boss_rematch/menu/page_defaults_menu.h').read_text(encoding='utf-8', errors='replace')
print('PASS Player row: shown, both presses, restart note, page defaults')
