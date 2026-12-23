r"""dxbcpatch_test: C++ patcher vs gpu-shaders/post/dxbcpatch.py (byte-identical) on a game shader dump.
Needs a local dump (NIOH3_POST_DUMP, default D:\nioh3-re\ally-dump\shaderdump_172\dump); skips cleanly without one."""
import os, subprocess, sys
from pathlib import Path
root = Path(__file__).resolve().parents[1]
repo = root.parent.parent
dump = Path(os.environ.get('NIOH3_POST_DUMP', r'D:\nioh3-re\ally-dump\shaderdump_172\dump'))
if not dump.is_dir():
    print('SKIP: dumps not found: no shader dump at %s' % dump); sys.exit(0)
out = root / 'build/dxbcpatch-test'
(out / 'patched').mkdir(parents=True, exist_ok=True)
for f in (out / 'patched').glob('*.dxbc'):
    f.unlink()
setup = repo / 'tools/msvc/setup_x64.bat'
exe = out / 'dxbcpatch_test.exe'
bat = out / 'build.cmd'
bat.write_text('@echo off\n' + (f'call "{setup}" >nul\n' if setup.exists() else '') +
               f'cl /nologo /Od /MT /EHsc /std:c++17 /W4 /WX "{root / "tests/dxbcpatch_test.cpp"}" /Fo"{out}/" /Fe"{exe}"\n'
               'exit /b %errorlevel%\n')
subprocess.run(['cmd', '/d', '/c', str(bat)], check=True)
r = subprocess.run([str(exe), str(dump), str(out / 'patched')], capture_output=True, text=True, timeout=300)
print(r.stdout.strip())
if r.returncode:
    sys.exit(1)
if not (repo / 'gpu-shaders/post/dxbcpatch.py').exists():  # public tree (regression #194439): checksums + refusals above only
    print('PASS (no private oracle gpu-shaders/post/dxbcpatch.py: byte compare skipped)'); sys.exit(0)
sys.path.insert(0, str(repo / 'gpu-shaders/post'))
os.environ.setdefault('NIOH3_POST_DUMP', str(dump))
import dxbcpatch as P, gradecheck as G, mkgrade as M  # noqa: E402
bad = n = 0
for f in sorted((out / 'patched').glob('*.dxbc')):
    dig, preset = f.stem.split('.')
    py = P.patch((dump / (dig + '.dxbc')).read_bytes(), G.grade_of(M.PRESETS[preset]))
    n += 1
    if py != f.read_bytes():
        bad += 1; print('DIFF', f.name)
print('PASS %d patched blobs byte-identical to dxbcpatch.py' % n if n and not bad else 'FAILED (%d of %d differ)' % (bad, n))
sys.exit(1 if bad or not n else 0)
