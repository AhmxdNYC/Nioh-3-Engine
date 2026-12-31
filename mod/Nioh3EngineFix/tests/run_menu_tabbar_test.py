"""Offline build+run of menu_tabbar_test.cpp (tab bar, LB/RB loop with Home, skip of unopenable tabs). No game needed."""
import sys, pathlib; sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent)); import menu_src  # where the menu is
import hashlib, os, pathlib, subprocess, sys, tempfile
ROOT = pathlib.Path(__file__).resolve().parent.parent
REPO = ROOT.parent.parent
OUT = ROOT / "build" / "menutest-menu_tabbar"  # own folder: parallel runs shared menutest and broke each other's build (#165770)
OUT.mkdir(parents=True, exist_ok=True)
setup = next((p for p in (REPO / "tools/msvc/setup_x64.bat", pathlib.Path.home() / "nioh3-engine/tools/msvc/setup_x64.bat", pathlib.Path(r"D:/nioh3-wt/rc-187/tools/msvc/setup_x64.bat")) if p.exists()), None)
ROWS_LIST = sorted((ROOT / 'src').glob('ef_rows*.cpp'))
ROWS = ' '.join(f'"{p}"' for p in ROWS_LIST)  # Engine Fix's own menu rows (its section)
src = ROOT / "tests/menu_tabbar_test.cpp"
exe = OUT / "menu_tabbar_test.exe"


def _hash_files(paths, extra=""):
    h = hashlib.sha256(extra.encode("utf-8"))
    for p in sorted(set(paths), key=lambda x: str(x).lower()):
        if p.is_file():
            h.update(str(p).lower().encode("utf-8"))
            h.update(b"\0")
            h.update(p.read_bytes())
            h.update(b"\0")
    return h.hexdigest()


def _cached_ok(out_file: pathlib.Path, digest: str) -> bool:
    stamp = out_file.with_name(out_file.name + ".sha256")
    return out_file.is_file() and stamp.is_file() and stamp.read_text(encoding="utf-8").strip() == digest


def _write_stamp(out_file: pathlib.Path, digest: str) -> None:
    out_file.with_name(out_file.name + ".sha256").write_text(digest, encoding="utf-8")


# Shared headers that affect the stand-in DLLs
shared_hdrs = [
    REPO / "mod/shared/page_kit.h",
    REPO / "mod/common/page_kit.h",
    REPO / "mod/n3engine/src/core_api.h",
    *(REPO / "mod/shared/abi").glob("*.h"),
]
shared_sig = _hash_files(shared_hdrs)

FAKE_C = ("fake_training", "fake_stylemeter", "fake_combatflow", "fake_bossrush", "fake_carnage", "fake_outfits", "fake_soulcores", "fake_framemeter", "fake_colorfilters", "fake_camki", "fake_section", "fake_streaming", "fake_fpsshaders", "fake_framepacing", "fake_skiploadprompt", "fake_diagnostics", "fake_training_pages", "fake_core")
build_cmds = []
stamps_to_write = []
reused_dlls = 0

for f in FAKE_C:
    c_src = ROOT / "tests" / f"{f}.c"
    dll = OUT / f"{f}.dll"
    dig = _hash_files([c_src], extra=f"c11|v1|{shared_sig}")
    if _cached_ok(dll, dig):
        reused_dlls += 1
    else:
        build_cmds.append(f'cl /nologo /LD /MT /W4 /std:c11 "{c_src}" /Fo"{OUT}\\\\" /Fe"{dll}" || exit /b 1')
        stamps_to_write.append((dll, dig))

kit_src = ROOT / "tests/fake_training_kit.cpp"
kit_dll = OUT / "fake_training_kit.dll"
kit_dig = _hash_files([kit_src], extra=f"cpp17|v1|{shared_sig}")
if _cached_ok(kit_dll, kit_dig):
    reused_dlls += 1
else:
    build_cmds.append(f'cl /nologo /LD /MT /W4 /EHsc /std:c++17 "{kit_src}" /Fo"{OUT}\\\\" /Fe"{kit_dll}" || exit /b 1')
    stamps_to_write.append((kit_dll, kit_dig))

# Test executable fingerprint: test sources + Engine Fix rows + Menu headers + shared headers
exe_inputs = [
    src,
    ROOT / "tests/menu_harness.cpp",
    *ROWS_LIST,
    *(REPO / "mod/tools/menu").rglob("*.h"),
    *(REPO / "mod/shared").rglob("*.h"),
    *(ROOT / "src").glob("*.h"),
]
exe_dig = _hash_files(exe_inputs, extra=f"exe|v1|{menu_src.CL}")
exe_reused = _cached_ok(exe, exe_dig)
if not exe_reused:
    build_cmds.append(f'cl /nologo /O2 /MT /Gy /EHsc /std:c++17 {menu_src.CL} /W4 /permissive- /DUNICODE /D_UNICODE "{src}" {ROWS} /Fo"{OUT}\\\\" /Fe"{exe}" /link /OPT:REF kernel32.lib user32.lib')
    stamps_to_write.append((exe, exe_dig))

if build_cmds:
    batch = OUT / "menu_tabbar_build.cmd"
    batch.write_text('@echo off\n' + (f'call "{setup}" >nul || exit /b 1\n' if setup else '') + '\n'.join(build_cmds) + '\nexit /b %errorlevel%\n')
    r = subprocess.run(["cmd.exe", "/d", "/c", str(batch)], capture_output=True, text=True)
    if r.returncode:
        print(r.stdout[-6000:], r.stderr[-2000:]); sys.exit("build failed")
    for out_f, dig in stamps_to_write:
        _write_stamp(out_f, dig)

total_dlls = len(FAKE_C) + 1
print(f"[cache] {reused_dlls}/{total_dlls} stand-in DLLs reused, {'exe reused' if exe_reused else 'exe rebuilt'}")

# its fake game folder: one per run, gone afterwards (the test loads DLLs from it, so it cannot delete it itself)
with tempfile.TemporaryDirectory(prefix="n3tabbar-", ignore_cleanup_errors=True) as tmp:
    r = subprocess.run([str(exe)], capture_output=True, text=True, timeout=60, env={**os.environ, "TMP": tmp, "TEMP": tmp})
print(r.stdout.strip(), r.stderr.strip())
sys.exit(r.returncode)
