"""Every setting a player is meant to change has a row in the menu's own pages (menu_rows_test.cpp). No game needed.

Which ones: all of mod/settings/catalog.json (the [Row]s of a mod's manifest are listed by the menu itself, a mod's own page is that mod's). A
setting that is meant to have no row says so in its catalog row, "noMenuRow":
  "internal"   for us: tuning, measurements, test switches, text only the ini can hold
  "Mod Forge"  for players, changed in Mod Forge or the ini
A new setting without a row and without that word fails here, and so does the word on a setting that has a row.
"""
import sys, pathlib; sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent)); import menu_src  # where the menu is
import json, subprocess
ROOT = pathlib.Path(__file__).resolve().parent.parent
REPO = ROOT.parent.parent
OUT = ROOT / "build" / "menutest-menu_rows"
OUT.mkdir(parents=True, exist_ok=True)

rows = json.loads((REPO / "mod/settings/catalog.json").read_text(encoding="utf-8"))["Nioh3EngineFix"]["settings"]
bad = sorted({r["noMenuRow"] for r in rows if "noMenuRow" in r} - {"internal", "Mod Forge"})
if bad:
    sys.exit(f'catalog.json: "noMenuRow" is "internal" or "Mod Forge", not {bad}')

q = lambda s: json.dumps(s, ensure_ascii=True)
(OUT / "menu_rows_cases.h").write_text("struct Case { const char *section, *key, *owner, *label; int legacy; bool none; };\nstatic const Case kCases[] = {\n" + "".join(
    f'    {{{q(r["section"])}, {q(r["key"])}, {q(r.get("owner", ""))}, {q(r["label"])}, {"menu::" + r["legacy"] if r["legacy"] else "-1"}, {str("noMenuRow" in r).lower()}}},\n' for r in rows) + "};\n", encoding="utf-8")

setup = REPO / "tools/msvc/setup_x64.bat"
src = ROOT / "tests/menu_rows_test.cpp"
exe = OUT / "menu_rows_test.exe"
batch = OUT / "menu_rows_build.cmd"
batch.write_text('@echo off\n' + (f'call "{setup}" >nul || exit /b 1\n' if setup.exists() else '') +
    f'cl /nologo /LD /MT /W4 /D_CRT_SECURE_NO_WARNINGS /std:c11 "{ROOT / "tests/fake_core.c"}" /Fo"{OUT}\\\\" /Fe"{OUT / "fake_core.dll"}" || exit /b 1\n'  # stand-in Core.dll
    f'cl /nologo /O2 /MT /Gy /EHsc /std:c++17 {menu_src.CL} /I"{OUT}" /W4 /permissive- /DUNICODE /D_UNICODE "{src}" /Fo"{OUT}\\\\" /Fe"{exe}" /link /OPT:REF kernel32.lib user32.lib\nexit /b %errorlevel%\n')
r = subprocess.run(["cmd.exe", "/d", "/c", str(batch)], capture_output=True, text=True)
if r.returncode:
    print(r.stdout[-6000:], r.stderr[-2000:]); sys.exit("build failed")
r = subprocess.run([str(exe)], capture_output=True, text=True, timeout=60)
print(r.stdout.strip(), r.stderr.strip())
sys.exit(r.returncode)
