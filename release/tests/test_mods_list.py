"""The in-game Mods page's list with made-up mods dropped into a game folder (mods_list_test.cpp). Here and not below mod/: it is about
Engine Fix's menu and the loader's manifests together, and no module may compile another's files. Windows only (needs the MSVC setup).
py release/tests/test_mods_list.py"""
import os
from pathlib import Path
import subprocess
import tempfile
import sys
import unittest

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[1]
sys.path.insert(0, str(REPO / "mod/Nioh3EngineFix/tests"))
import menu_src  # noqa: E402  where the menu is


@unittest.skipUnless(os.name == "nt", "Windows only")
class ModsList(unittest.TestCase):
    def test_dropped_mods_are_on_the_mods_page(self):
        setup = REPO / "tools/msvc/setup_x64.bat"
        with tempfile.TemporaryDirectory() as tmp:
            out = Path(tmp)
            (out / "game").mkdir()
            (out / "run.cmd").write_text(
                "@echo off\n" + (f'call "{setup}" >nul\nif errorlevel 1 exit /b 1\n' if setup.is_file() else "") +
                f'cl /nologo /O2 /MT /EHsc /std:c++17 /permissive- /W4 /D_CRT_SECURE_NO_WARNINGS {menu_src.CL} "{HERE / "mods_list_test.cpp"}" '
                f'/Fo"{out}\\\\" /Fe"{out / "t.exe"}" /link kernel32.lib user32.lib\nif errorlevel 1 exit /b 1\n'
                f'"{out / "t.exe"}" "{out / "game"}"\n', encoding="ascii")
            r = subprocess.run(["cmd.exe", "/d", "/c", str(out / "run.cmd")], capture_output=True, text=True, timeout=300)
        self.assertEqual(r.returncode, 0, r.stdout[-4000:] + r.stderr[-1000:])
        self.assertIn("mods_list_test: OK", r.stdout)


if __name__ == "__main__":
    unittest.main()
