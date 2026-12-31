"""colorgrade_test (/Od, asserts on) + preset table == gpu-shaders/post/mkgrade.py PRESETS (no game, no GPU)."""
import json, re, subprocess, sys
from pathlib import Path
root = Path(__file__).resolve().parents[1]
repo = root.parent.parent
out = root / 'build/colorgrade-test'
out.mkdir(parents=True, exist_ok=True)
setup = repo / 'tools/msvc/setup_x64.bat'
exe = out / 'colorgrade_test.exe'
bat = out / 'build.cmd'
bat.write_text('@echo off\n' + (f'call "{setup}" >nul\n' if setup.exists() else '') +
               f'cl /nologo /Od /MT /EHsc /std:c++17 /W4 /WX "{root / "tests/colorgrade_test.cpp"}" /Fo"{out}/" /Fe"{exe}"\n'
               'exit /b %errorlevel%\n')
subprocess.run(['cmd', '/d', '/c', str(bat)], check=True)
r = subprocess.run([str(exe)], capture_output=True, text=True, timeout=20)
print(r.stdout.splitlines()[-1] if r.stdout else '(no output)')
if r.returncode:
    print(r.stdout); sys.exit(1)
oracle = repo / 'gpu-shaders/post/mkgrade.py'
if not oracle.exists():  # public tree (regression #194439): the C++ checks above are the test; the oracle is private-only
    print('PASS colorgrade checks (no private oracle %s: preset cross-check skipped)' % oracle.relative_to(repo)); sys.exit(0)
cpp = {j.pop('name').lower(): j for j in (json.loads(l) for l in r.stdout.splitlines() if l.startswith('{'))}
sys.path.insert(0, str(repo / 'gpu-shaders/post'))
src = oracle.read_text()
presets = eval(re.search(r'^PRESETS = (\{.*?^\})', src, re.S | re.M).group(1))  # literal dict, no import side effects
NEUTRAL = {'N3G_SAT': 1.0, 'N3G_CONTRAST': 1.0, 'N3G_BRIGHT': 0.0, 'N3G_WARM': 0.0, 'N3G_BLACK': 0.0,
           'N3G_SHADOW': (0.0, 0.0, 0.0), 'N3G_HIGHLIGHT': (0.0, 0.0, 0.0)}
def val(v):
    m = re.fullmatch(r'float3\(([^,]+),([^,]+),([^)]+)\)', v.replace(' ', ''))
    return tuple(float(x) for x in m.groups()) if m else float(v)
bad = 0
for name, defs in presets.items():
    want = dict(NEUTRAL); want.update({k: val(v) for k, v in defs.items()})
    got = {k: val(v) for k, v in cpp[name].items()}
    for k in NEUTRAL:
        if got[k] != want[k]:
            print(f'MISMATCH {name} {k}: colorgrade_calc.h {got[k]} vs mkgrade.py {want[k]}'); bad += 1
print('PASS preset table matches mkgrade.py (%d presets)' % len(presets) if not bad else 'FAILED')
sys.exit(1 if bad else 0)
