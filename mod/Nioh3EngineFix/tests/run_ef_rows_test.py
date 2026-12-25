"""Offline build+run of ef_rows_calc_test.cpp, ef_rows_test.cpp, ef_rows_gpu_test.cpp and ef_rows_remote_test.cpp (Engine Fix's own menu rows as a page
section: alone, and set by "menu set" through the real menu). No game needed."""
import sys, pathlib; sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent)); import menu_src  # where the menu is
import pathlib, shutil, subprocess, sys, tempfile
HERE = pathlib.Path(__file__).resolve().parent
SRC = HERE.parent / "src"
setup = HERE.parents[2] / "tools/msvc/setup_x64.bat"
CL = 'cl /nologo /EHsc /std:c++17 /W4 /WX /permissive- /DUNICODE /D_UNICODE /D_CRT_SECURE_NO_WARNINGS'
rows = [SRC / "ef_rows.cpp"] + sorted(SRC.glob("ef_rows_*.cpp"))
with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as tmp:
    out = pathlib.Path(tmp)
    batch = out / "build.cmd"
    batch.write_text('@echo off\n' + (f'call "{setup}" >nul || exit /b 1\n' if setup.exists() else '') +
                     f'{CL} "{HERE / "ef_rows_calc_test.cpp"}" /Fo"{out}\\\\" /Fe"{out / "calc.exe"}" || exit /b 1\n' +
                     f'{CL} "{HERE / "ef_rows_test.cpp"}" ' + ' '.join(f'"{p}"' for p in rows) +
                     f' /Fo"{out}\\\\" /Fe"{out / "rows.exe"}" || exit /b 1\n' +
                     f'{CL} "{HERE / "ef_rows_gpu_test.cpp"}" ' + ' '.join(f'"{p}"' for p in rows) +
                     f' /Fo"{out}\\\\" /Fe"{out / "gpu.exe"}" || exit /b 1\n' +
                     f'cl /nologo /LD /MT /D_CRT_SECURE_NO_WARNINGS /std:c11 "{HERE / "fake_core.c"}" /Fo"{out}\\\\" /Fe"{out / "fake_core.dll"}" || exit /b 1\n' +
                     f'{CL.replace(" /WX", "").replace(" /D_CRT_SECURE_NO_WARNINGS", "")} /O2 /Gy {menu_src.CL} "{HERE / "ef_rows_remote_test.cpp"}" ' + ' '.join(f'"{p}"' for p in rows) +
                     f' /Fo"{out}\\\\" /Fe"{out / "remote.exe"}" /link /OPT:REF kernel32.lib user32.lib\nexit /b %errorlevel%\n')
    r = subprocess.run(["cmd.exe", "/d", "/c", str(batch)], capture_output=True, text=True)
    if r.returncode:
        print('\n'.join(l for l in r.stdout.splitlines() if 'error' in l or 'warning' in l)[:6000], r.stderr[-2000:])
        sys.exit("build failed")
    for name in ("gpu", "game", "cpu_live", "cpu_boot", "fg_live", "fg_boot", "remote_gpu", "reload"):
        (out / name).mkdir()  # a .shrine-reload is for the ini next to it only
        if name != "gpu":  # its own Core.dll too: each program copies fake_core.dll over it at its start, and loading a half written one fails
            shutil.copy(out / "remote.exe", out / name)
            shutil.copy(out / "fake_core.dll", out / name)
    cmds = [[out / "calc.exe"], [out / "rows.exe", HERE / "golden", out], [out / "gpu.exe", HERE / "golden", out / "gpu"],
            *([d / "remote.exe", HERE / "golden", d, p] for d, p in ((out / ("remote_gpu" if p == "gpu" else p), p) for p in ("game", "cpu_live", "cpu_boot", "fg_live", "fg_boot", "gpu", "reload")))]
    if "--write" in sys.argv:  # the golden files anew: look at the diff before it is committed
        G = HERE / "golden"
        for cmd in cmds[1:-1]:
            page = cmd[3] if len(cmd) > 3 else ""
            cmd.append(G / ("ef_rows_game.txt" if "rows.exe" in str(cmd[0]) else "ef_rows_gpu.txt" if "gpu.exe" in str(cmd[0]) else f"ef_rows_remote_{page}.txt"))
    runs = [subprocess.Popen([str(c) for c in cmd], stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True) for cmd in cmds]  # each has its own ini
    code = 0
    for r in runs:
        try:
            print(r.communicate(timeout=400)[0].strip())
        except subprocess.TimeoutExpired:
            r.kill()
            print("TIMEOUT", r.args)
        code = code or r.returncode or (r.returncode is None)
sys.exit(int(code))
