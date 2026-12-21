"""ShaderFiles end to end (#165259): Engine Fix's own startup swap, then Restore Vanilla Game (.cmd and .sh) puts the
game's file back byte-exact. Uses the real mpc27 file and EF's swap code (shaderfile_test.exe swap mode, built by
mod/Nioh3EngineFix/build.bat). No game, no Steam."""
import hashlib
import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
EF = ROOT.parent / "mod" / "Nioh3EngineFix"
EXE = EF / "build" / "shaderfile_test.exe"
MOD = EF / "assets" / "shader_dx12" / "0x29ee0902.file"
OFF = ROOT / "Restore Vanilla Game.cmd"
SH_OFF = ROOT / "restore-vanilla.sh"
SH = shutil.which("sh")
NAME = "0x29ee0902.file"


def sha(p):
    return hashlib.sha256(Path(p).read_bytes()).hexdigest()


def restore(script, folder):
    env = os.environ.copy()
    env["NIOH3_RESTORE_SKIP_RUNNING_CHECK"] = "1"
    if str(script).endswith(".sh"):
        return subprocess.run([SH, str(script).replace("\\", "/"), str(folder).replace("\\", "/"), "--yes"],
                              env=env, capture_output=True, text=True)
    return subprocess.run(f'cmd /d /s /c ""{script}" "{folder}" --yes"', env=env, capture_output=True, text=True)


@unittest.skipUnless(EXE.exists(), "build mod/Nioh3EngineFix first (shaderfile_test.exe)")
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


if __name__ == "__main__":
    unittest.main()
