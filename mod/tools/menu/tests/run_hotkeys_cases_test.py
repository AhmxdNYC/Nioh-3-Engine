"""Offline build+run of hotkeys_cases_test.cpp: the mod menu's Hotkeys page shows what hotkey_cases.txt says. Mod Forge's core test
(launcher/forge-core-tests/ManifestHotkeyTests.cs) reads the same file. No game needed."""
import os, pathlib, subprocess, sys, tempfile
ROOT = pathlib.Path(__file__).resolve().parent.parent
REPO = ROOT.parents[2]
OUT = ROOT / "build" / "menutest-hotkeys_cases_test"
OUT.mkdir(parents=True, exist_ok=True)
setup = next((p for p in (REPO / "tools/msvc/setup_x64.bat", pathlib.Path(r"D:/nioh3-wt/rc-187/tools/msvc/setup_x64.bat"), pathlib.Path.home() / "nioh3-engine/tools/msvc/setup_x64.bat") if p.exists()), None)
src = ROOT / "tests/hotkeys_cases_test.cpp"
exe = OUT / "hotkeys_cases_test.exe"
batch = OUT / "hotkeys_cases_build.cmd"
batch.write_text('@echo off\n' + (f'call "{setup}" >nul || exit /b 1\n' if setup else '') +
    f'cl /nologo /O2 /MT /Gy /EHsc /std:c++17 /W4 /permissive- /DUNICODE /D_UNICODE "{src}" /Fo"{OUT}\\\\" /Fe"{exe}" /link /OPT:REF\nexit /b %errorlevel%\n')
r = subprocess.run(["cmd.exe", "/d", "/c", str(batch)], capture_output=True, text=True)
if r.returncode:
    print(r.stdout[-6000:], r.stderr[-2000:]); sys.exit("build failed")
with tempfile.TemporaryDirectory(prefix="n3hotkeys-", ignore_cleanup_errors=True) as tmp:  # its made-up game folders
    r = subprocess.run([str(exe), str(ROOT / "tests/hotkey_cases.txt")], capture_output=True, text=True, timeout=60, env={**os.environ, "TMP": tmp, "TEMP": tmp})
print(r.stdout.strip(), r.stderr.strip())
sys.exit(r.returncode)
