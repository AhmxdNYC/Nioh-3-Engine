"""Offline settings isolation regression. Never loads the ASI or starts the game.

py -I tests/run_settings_preservation.py --source-only
py -I tests/run_settings_preservation.py [--setup path/to/vcvars64.bat]

Full mode first builds in this checkout, then links the real menu + existing mod
objects into a console harness. Requires MSVC/Windows SDK (same as build.bat).
Fixtures are disposable; real game files, installed binaries and saves are unused.
"""
import sys, pathlib; sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent)); import menu_src  # where the menu is
import sys as _efs_sys, pathlib as _efs_pl; _efs_sys.path.insert(0, str(_efs_pl.Path(__file__).resolve().parents[1] / "tools")); from ef_src import EfSrc  # src/ + feature folders (TASK #186944)
import argparse
import hashlib
import itertools
import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]


def source_checks():
    menu = menu_src.unit()
    dll = (ROOT / 'src/dllmain.cpp').read_text()
    header = (menu_src.DIR / 'menu.h').read_text()
    forbidden = ('WriteGameConfigFg', 'CallFgWrite', 'SetConfigDirty',
                 'ProtonFgEarly', 'ProtonFgExit', 'SetFgMarker', 'ChangeFg',
                 'GameConfigPath', 'gameCfg', 'fgValue', 'g_cfgXmlState',
                 'HkExitProcess', 'HkTerminateProcess')
    for name in forbidden:
        assert name not in menu + dll + header, name
    for value in ('0x1FDDFCC', '0x45C6F80', '0x4B736F0', 'config.xml', '.fgmarker'):
        assert value.lower() not in (menu + dll).lower(), value
    rows = ''.join((ROOT / 'src' / n).read_text(encoding='utf-8') for n in ('ef_rows.cpp', 'ef_rows_fg.cpp'))
    assert '{kFg, "FrameGen"}' in (menu_src.DIR / 'menu/sections.h').read_text(encoding='utf-8') and re.search(r'bool ReadOnly\(int id\).*!seccalc::Selectable', menu)  # a row of Engine Fix's section
    # frame generation, VSync and the frame limit are switched by the game's own functions: nothing of ours writes a file for them
    assert re.search(r'GameRow\(\{90, "FrameGen", [^{}]*N3SEC_KIND_NONE, true, false, 0, 0, 0\}, gameopt::kFrameGen, GameShown\)', rows)
    assert 'r.section = r.key = "";' in rows and 'void NoSave(const Row&, Sink&) {}' in rows and 'r.save = NoSave;' in rows
    game = re.sub(r'//.*', '', (ROOT / 'src/ef_gameopt.cpp').read_text(encoding='utf-8'))
    assert not re.search(r'CreateFile|WriteFile|WritePrivateProfile|fopen|ofstream|\.xml', game, re.I)
    assert rows.count('if (r->w.info) return N3SEC_BAD_ARG;') == 2  # no press and no value reaches it
    assert re.search(r'void Change\(int id, int dir\)\s*{(?:(?!\n}\n).)*?\n    if \(ReadOnly\(id\)\) return;', menu, re.S)
    assert 'FrameGenToggle' not in menu  # no legacy value can enable writes
    assert 'job->ini = g_menuIni;' in menu and 'g_menuIni = h.menuIniPath ? h.menuIniPath : L"";' in menu
    assert not re.search(r'Nioh3EngineFix\.ini', re.sub(r'//.*', '', menu))  # Engine Fix's rows and its ini are Engine Fix's
    assert 'WritePrivateProfileStringW' in menu and 'fgstate::Read(Host().base)' in rows
    assert 'c.group("FGC", true' in (ROOT.parent / 'perf/fgopts.cpp').read_text(encoding='utf-8')
    assert {g["group"]: g["resolve"] for g in __import__("json").loads((ROOT / "patches.json").read_text(encoding="utf-8"))["groups"]}.get("FGP") == "false"  # M3 D-F1: group manifest
    # No direct file I/O remains in the menu; profile writes are mod-INI only.
    # Exception (#45507 'Reverse Mods' row): namespace reversemods renames the loader and .asi files to *.mod-off.
    # It may use MoveFileExW without REPLACE_EXISTING, and only on Files(), which must never name an ini/config/save (#97674).
    rm = re.search(r'\nnamespace reversemods \{\n.*?\n\}  // namespace reversemods\n', menu, re.S)
    assert rm, 'reversemods block not found'
    block = rm.group(0)
    files = re.search(r'Files\(bool off\) \{\n(.*?)\n\}\n', block, re.S)
    assert files, 'reversemods Files not found'
    # the loader, and names from shared/n3modlist.h only: every one of them a .dll path or its old .asi name
    assert re.findall(r'f\.push_back\((.*)\);', files.group(1)) == ['legacy_asi_name(m.rel)', 'm.rel'], files.group(1)
    modlist = (ROOT.parent / 'shared/n3modlist.h').read_text(encoding='utf-8')
    names = re.findall(r'kLoader = L"([^"]+)"', block) + re.findall(r'^\s*\{L"\w+", L"([^"]+)"\}', modlist, re.M)
    assert len(names) > 15, names
    assert names and all(n.lower().endswith(('.dll', '.asi')) for n in names), names
    for api in ('CreateFile', 'WriteFile', 'CopyFile', 'DeleteFile', 'fopen', 'MoveFileW(', 'MOVEFILE_REPLACE_EXISTING'):
        assert api not in block, 'reversemods ' + api
    rest = menu.replace(block, '\n')
    for api in ('CreateFile', 'WriteFile', 'CopyFile', 'MoveFile', 'DeleteFile', 'fopen'):
        assert api not in rest, api
    print('PASS: source contracts; FG read-only, own INI retained, repair/setter paths absent')


def dll_link_objects():
    """The .obj inputs of the menu tool's `link /DLL ... Nioh3Menu.dll` line, without menu.obj (the harness stubs it), as full paths."""
    text = (menu_src.DIR / 'build.bat').read_text(errors='replace')
    text = re.sub(r'\^[ \t]*\r?\n', ' ', text)  # join ^ continuation lines
    for line in text.splitlines():
        line = re.sub(r'^\s*%INC%\s+', '', line)  # #187093: build.bat runs link through the incremental wrapper
        if line.lstrip().lower().startswith('link ') and '/DLL' in line and 'Nioh3Menu.dll' in line:
            objs = [t for t in line.split() if t.lower().endswith('.obj') and t.lower() != 'build\\menu.obj']
            if objs:
                return [f'"{menu_src.DIR / o}"' for o in objs]
    raise SystemExit('BUILD BLOCKED: build.bat has no `link /DLL ... Nioh3Menu.dll` line with objects')


def full_check(setup, skip_build=False):
    out = ROOT / 'build/settings-preservation'
    out.mkdir(parents=True, exist_ok=True)
    script = out / 'build-test.cmd'
    lines = ['@echo off', 'setlocal', f'cd /d "{ROOT}"']
    if setup:
        lines += [f'call "{Path(setup).resolve()}" || exit /b 1']
    if not skip_build or not all(Path(o.strip('"')).is_file() for o in dll_link_objects()):  # a small run after a change in Engine Fix alone builds no menu
        lines += [f'call "{menu_src.DIR / "build.bat"}" || exit /b 1']  # full path: NoDefaultCurrentDirectoryInExePath=1 hides cwd
    # build.bat uses setlocal; initialize the compiler again for this command.
    if setup:
        lines += [f'call "{Path(setup).resolve()}"']
    else:
        portable = ROOT.parents[1] / 'tools/msvc/setup_x64.bat'
        lines += [f'if exist "{portable}" call "{portable}"']
    lines += [
        # #165770: link exactly the objects of build.bat's DLL link line (minus menu.obj, which the harness replaces),
        # not a build\*.obj glob: other harnesses leave their own objects (a main(), duplicate caves) in build\.
        'set "TEST_OBJECTS=' + ' '.join(dll_link_objects()) + '"',
        'cl /nologo /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ' + menu_src.CL + ' '
        'tests\\settings_preservation_harness.cpp /Fobuild\\settings-preservation\\harness.obj '
        '/Febuild\\settings-preservation\\harness.exe /link /OPT:REF /OPT:ICF %TEST_OBJECTS% kernel32.lib user32.lib gdi32.lib shell32.lib winhttp.lib version.lib',
        'exit /b %errorlevel%',
    ]
    script.write_text('\n'.join(lines) + '\n')
    result = subprocess.run(['cmd', '/c', str(script)], cwd=ROOT, capture_output=True, text=True)
    (out / 'build.log').write_text(result.stdout + result.stderr)
    if result.returncode:
        raise SystemExit(f'BUILD BLOCKED/FAILED: see {out / "build.log"}')
    cases = 0
    for mode, wine, fg, marker in itertools.product(range(4), range(2), range(4), range(2)):
        with tempfile.TemporaryDirectory(prefix='nioh3-settings-test-') as folder:
            root = Path(folder)
            cfg = root / 'KoeiTecmo/NIOH3/config.xml'
            cfg.parent.mkdir(parents=True)
            name = ('OFF', 'DLSS', 'FSR', 'XeSS')[fg]
            initial = ('\ufeff<?xml version="1.0"?>\r\n<CONFIG>\r\n'
                       '<SCR_REZ>2560x1440</SCR_REZ><DISP_MODE>WINDOWED</DISP_MODE>\r\n'
                       f'<FRAME_GENERATION>{name}</FRAME_GENERATION><!-- keep whitespace -->\r\n'
                       '</CONFIG>\r\n').encode('utf-8')
            edited = initial.replace(b'2560x1440', b'1728x972').replace(b'WINDOWED', b'BORDERLESS')
            cfg.write_bytes(initial)
            (root / 'edited.xml').write_bytes(edited)
            ini = root / 'Nioh3EngineFix.ini'
            ini.write_text(f'[Menu]\nFrameGenToggle={mode}\n')
            stale = root / 'Nioh3EngineFix.fgmarker'
            if marker:
                stale.write_bytes(b'stale crash marker\r\n')
            backup = cfg.with_name(cfg.name + '.Nioh3EngineFix.bak')
            backup.write_bytes(b'older config that must never be restored')
            env = dict(os.environ, LOCALAPPDATA=str(root))
            run = subprocess.run([str(out / 'harness.exe'), str(root), str(wine), str(fg), str(mode)],
                                 env=env, capture_output=True, text=True, timeout=30)
            assert run.returncode == 0, run.stdout + run.stderr
            assert cfg.read_bytes() == edited, 'config changed after process exit'
            assert hashlib.sha256(cfg.read_bytes()).digest() == hashlib.sha256(edited).digest()
            assert backup.read_bytes() == b'older config that must never be restored'
            assert stale.exists() == bool(marker)
            if marker:
                assert stale.read_bytes() == b'stale crash marker\r\n'
            assert not cfg.with_name(cfg.name + '.Nioh3EngineFix.tmp').exists()
            cases += 1
    print(f'PASS: {cases} native cases; exact config bytes (resolution/window mode included), '
          'newer user edits, stale markers/backups, synthetic game memory, own-INI saves')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--source-only', action='store_true')
    parser.add_argument('--setup', help='MSVC x64 environment batch file')
    parser.add_argument('--skip-build', action='store_true', help='Use existing freshly built objects')
    args = parser.parse_args()
    source_checks()
    if args.source_only:
        print('Native preservation/build NOT RUN (--source-only)')
    else:
        full_check(args.setup, args.skip_build)
