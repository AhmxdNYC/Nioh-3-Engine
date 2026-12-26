"""ShaderFiles end to end (#165259): the Shader Optimizer's own startup swap, then Restore Vanilla Game (.cmd and .sh) puts the
game's file back byte-exact; and turning the mod off puts it back at the next launch, through the real loader and mod DLL. Uses the real mpc27 file and its swap code (shaderfile_test.exe swap mode, built by
mod/fpsshader/build.bat). No game, no Steam."""
import hashlib
import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
FS = ROOT.parent / "mod" / "fpsshader"
EXE = FS / "build" / "shaderfile_test.exe"
MOD = FS / "assets" / "shader_dx12" / "0x29ee0902.file"
OFF = ROOT / "Restore Vanilla Game.cmd"
SH_OFF = ROOT / "restore-vanilla.sh"
SH = shutil.which("sh")
NAME = "0x29ee0902.file"
BASE = b"42f045c370e99b80626c64e9d8084a4a855bb3baad3b04b8f634114d34b97b16"  # the game's own NAME (shaderfile.cpp kShipped)
DLL = FS / "build" / "Nioh3FpsShaders.dll"
CORE = ROOT.parent / "mod" / "n3engine" / "bin"
SETUP = ROOT.parent / "tools" / "msvc" / "setup_x64.bat"
HOST = r"""// stands in for the game: loads the loader and waits until it is done
#include <windows.h>
#include <stdio.h>
#include <string.h>
int main(void) {
    static char s[1 << 16];
    if (!LoadLibraryA("Nioh3Engine.asi")) return 2;
    for (int i = 0; i < 600; ++i) {
        FILE* f = NULL;
        Sleep(50);
        if (fopen_s(&f, "Nioh3Engine.log", "rb") || !f) continue;
        s[fread(s, 1, sizeof s - 1, f)] = 0;
        fclose(f);
        if (strstr(s, "Loader: done:")) return 0;
    }
    return 3;
}
"""


def sha(p):
    return hashlib.sha256(Path(p).read_bytes()).hexdigest()


def restore(script, folder):
    env = os.environ.copy()
    env["NIOH3_RESTORE_SKIP_RUNNING_CHECK"] = "1"
    if str(script).endswith(".sh"):
        return subprocess.run([SH, str(script).replace("\\", "/"), str(folder).replace("\\", "/"), "--yes"],
                              env=env, capture_output=True, text=True)
    return subprocess.run(f'cmd /d /s /c ""{script}" "{folder}" --yes"', env=env, capture_output=True, text=True)


@unittest.skipUnless(EXE.exists(), "build mod/fpsshader first (shaderfile_test.exe)")
class ShaderFilesEndToEnd(unittest.TestCase):
    def round_trip(self, script):
        with tempfile.TemporaryDirectory() as raw:
            game = Path(raw) / "Program Files (x86)" / "Nioh 3"
            (game / "shader_dx12").mkdir(parents=True)
            (game / "Nioh3.exe").write_bytes(b"game")
            (game / "dinput8.dll").write_bytes(b"loader")
            base = os.urandom(300000) + b"game shader"
            (game / "shader_dx12" / NAME).write_bytes(base)
            swap = subprocess.run([str(EXE), "swap", str(game), NAME, str(MOD)], capture_output=True, text=True)
            self.assertEqual(swap.returncode, 0, swap.stdout + swap.stderr)
            self.assertEqual(sha(game / "shader_dx12" / NAME), sha(MOD))
            self.assertEqual((game / "Nioh3Mod_shader_dx12" / "original" / NAME).read_bytes(), base)
            r = restore(script, game)
            self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
            self.assertEqual((game / "shader_dx12" / NAME).read_bytes(), base)
            self.assertFalse((game / "Nioh3Mod_shader_dx12").exists())
            self.assertEqual(sorted(p.name for p in (game / "shader_dx12").iterdir()), [NAME])

    def test_mod_file_is_mpc27(self):
        self.assertEqual(sha(MOD), "d68bc39fde19dffda32a1301645eb0165486c3d02905de6d16d29a2f9b6b4267")

    def test_cmd_restores_ef_swap(self):
        self.round_trip(OFF)

    @unittest.skipUnless(SH, "needs sh")
    def test_sh_restores_ef_swap(self):
        self.round_trip(SH_OFF)


@unittest.skipUnless(os.name == "nt" and DLL.exists() and (CORE / "Nioh3Engine.asi").exists(), "build mod/fpsshader and mod/n3engine first")
class ModTurnedOff(unittest.TestCase):
    """[Mods] FpsShaders=0: the loader still loads the mod once per start (LoadWhenOff=1), so the game's file is back at the next launch.
    The one change to the shipped DLL: the hash of the game's own file, because that file is not ours to keep here."""

    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.TemporaryDirectory()
        cls.addClassCleanup(cls.tmp.cleanup)
        out = Path(cls.tmp.name)
        (out / "host.c").write_text(HOST, encoding="ascii")
        (out / "b.cmd").write_text((f'@call "{SETUP}" >nul\n' if SETUP.is_file() else "") +
                                   f'@cl /nologo /MT "{out / "host.c"}" /Fo"{out}\\\\" /Fe"{out / "host.exe"}"\n', encoding="ascii")
        r = subprocess.run(["cmd", "/d", "/c", str(out / "b.cmd")], capture_output=True, text=True)
        if r.returncode or not (out / "host.exe").is_file():
            raise AssertionError(r.stdout + r.stderr)

    def setUp(self):
        self.game = Path(tempfile.mkdtemp(dir=self.tmp.name))
        self.base = os.urandom(200000) + b"game shader"
        mod = self.game / "Performance" / "FpsShaders"
        for d in (mod, self.game / "Common", self.game / "shader_dx12"):
            d.mkdir(parents=True)
        shutil.copyfile(Path(self.tmp.name) / "host.exe", self.game / "Nioh3.exe")
        shutil.copyfile(CORE / "Nioh3Engine.asi", self.game / "Nioh3Engine.asi")
        shutil.copyfile(CORE / "Common" / "Core.dll", self.game / "Common" / "Core.dll")
        shutil.copyfile(FS / "Nioh3FpsShaders.ini", mod / "Nioh3FpsShaders.ini")
        shutil.copyfile(FS / "manifest.ini", mod / "manifest.ini")
        dll = DLL.read_bytes()
        self.assertEqual(dll.count(BASE), 1)
        (mod / "Nioh3FpsShaders.dll").write_bytes(dll.replace(BASE, hashlib.sha256(self.base).hexdigest().encode()))
        self.shader = self.game / "shader_dx12" / NAME
        self.shader.write_bytes(self.base)

    def launch(self, on):
        (self.game / "Nioh3Engine.ini").write_text(f"[Mods]\nFpsShaders={int(on)}\n", encoding="ascii")
        (self.game / "Nioh3Engine.log").unlink(missing_ok=True)
        r = subprocess.run([str(self.game / "Nioh3.exe")], cwd=self.game, timeout=60)
        log = (self.game / "Nioh3Engine.log").read_text(encoding="utf-8", errors="replace")
        self.assertEqual(r.returncode, 0, log)
        return log

    def test_off_puts_the_games_file_back_at_the_next_launch(self):
        rows = "section.EngineFix.Gpu.FpsShaders"
        self.assertIn(rows, self.launch(True))
        self.assertEqual(sha(self.shader), sha(MOD))
        log = self.launch(False)
        self.assertNotIn(rows, log)  # off: it only puts the file back, no settings rows
        self.assertEqual(self.shader.read_bytes(), self.base, log)
        self.assertIn("FpsShaders off ([Mods] FpsShaders=0)", log)
        self.assertEqual([p.name for p in self.shader.parent.iterdir()], [NAME])
        self.launch(False)  # off again: nothing left to do
        self.assertEqual(self.shader.read_bytes(), self.base)
        self.launch(True)
        self.assertEqual(sha(self.shader), sha(MOD))

    def test_the_key_is_what_does_it(self):
        man = self.game / "Performance" / "FpsShaders" / "manifest.ini"
        man.write_text(man.read_text(encoding="utf-8").replace("LoadWhenOff=1\n", ""), encoding="utf-8")
        self.launch(True)
        self.launch(False)
        self.assertEqual(sha(self.shader), sha(MOD))  # the bug: nobody puts it back


if __name__ == "__main__":
    unittest.main()
