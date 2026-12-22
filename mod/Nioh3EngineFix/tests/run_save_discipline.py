"""B4 save discipline (audit M1): the real in-game menu save keeps Mod Forge edits. Never loads the ASI or starts the game.

py -I tests/run_save_discipline.py [--setup path/to/setup_x64.bat] [--skip-build]

Builds (unless --skip-build) in this checkout, then links tests/save_discipline_harness.cpp against the objects of
the menu tool's DLL link line minus menu.obj (the harness #includes menu.cpp), exactly like run_settings_preservation.py,
and runs it on a disposable temp folder.
"""
import sys, pathlib; sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent)); import menu_src  # where the menu is
import argparse
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tests'))
from run_settings_preservation import dll_link_objects  # noqa: E402


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument('--setup', help='MSVC x64 environment batch file')
    ap.add_argument('--skip-build', action='store_true', help='use existing freshly built objects')
    args = ap.parse_args()
    out = ROOT / 'build/save-discipline'
    out.mkdir(parents=True, exist_ok=True)
    setup = Path(args.setup).resolve() if args.setup else ROOT.parents[1] / 'tools/msvc/setup_x64.bat'
    lines = ['@echo off', 'setlocal', f'cd /d "{ROOT}"']
    if not args.skip_build:
        lines += [f'call "{menu_src.DIR / "build.bat"}"', 'if errorlevel 1 exit /b 1']
    lines += [f'if exist "{setup}" call "{setup}"',
              'set "TEST_OBJECTS=' + ' '.join(dll_link_objects()) + '"',
              'cl /nologo /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ' + menu_src.CL + ' '
              'tests\\save_discipline_harness.cpp /Fobuild\\save-discipline\\harness.obj '
              '/Febuild\\save-discipline\\harness.exe /link /OPT:REF /OPT:ICF %TEST_OBJECTS% kernel32.lib user32.lib gdi32.lib shell32.lib winhttp.lib version.lib',
              'exit /b %errorlevel%']
    script = out / 'build-test.cmd'
    script.write_text('\n'.join(lines) + '\n')
    r = subprocess.run(['cmd', '/c', str(script)], cwd=ROOT, capture_output=True, text=True)
    (out / 'build.log').write_text(r.stdout + r.stderr)
    if r.returncode:
        raise SystemExit(f'BUILD FAILED: see {out / "build.log"}')
    with tempfile.TemporaryDirectory(prefix='nioh3-save-discipline-') as folder:
        run = subprocess.run([str(out / 'harness.exe'), folder], capture_output=True, text=True, timeout=60)
        sys.stdout.write(run.stdout)
        sys.stderr.write(run.stderr)
        if run.returncode:
            raise SystemExit(f'FAIL: harness exit {run.returncode}')


if __name__ == '__main__':
    main()
