"""The game-folder shortcuts turn the mod off and back on. Saves and ini files stay. No game launch."""
import os
import shutil
import subprocess
import tempfile
import hashlib
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
OFF = ROOT / "Restore Vanilla Game.cmd"
ON = ROOT / "Put the mod back.cmd"
SH_OFF = ROOT / "restore-vanilla.sh"
SH_ON = ROOT / "put-mod-back.sh"
SH = shutil.which("sh")
CMD = shutil.which("cmd")


def run(cmd, folder):
    env = os.environ.copy()
    env["NIOH3_RESTORE_SKIP_RUNNING_CHECK"] = "1"
    # /s + outer quotes: the folder may have spaces and brackets, like "Program Files (x86)".
    return subprocess.run(f'cmd /d /s /c ""{cmd}" "{folder}" --yes"',
                          env=env, capture_output=True, text=True)


def run_sh(script, folder):
    env = os.environ.copy()
    env["NIOH3_RESTORE_SKIP_RUNNING_CHECK"] = "1"
    return subprocess.run([SH, str(script).replace("\\", "/"), str(folder).replace("\\", "/"), "--yes"],
                          env=env, capture_output=True, text=True)


# what this machine can run: the .cmd files on Windows, the .sh files wherever there is a sh
SCRIPTS = ([(run, OFF, ON)] if CMD else []) + ([(run_sh, SH_OFF, SH_ON)] if SH else [])


class RestoreVanillaTest(unittest.TestCase):
    @unittest.skipUnless(SH, "needs sh")
    def test_linux_scripts_round_trip(self):
        with tempfile.TemporaryDirectory() as raw:
            game = Path(raw)
            for name, data in (("Nioh3.exe", b"game"), ("dinput8.dll", b"loader"), ("Nioh3EngineFix.asi", b"ef"),
                               ("Nioh3Training.asi", b"tr"), ("Nioh3EngineFix.ini", b"ini-keep"), ("SAVEDATA.BIN", b"save-keep")):
                (game / name).write_bytes(data)
            off = run_sh(SH_OFF, game)
            self.assertEqual(off.returncode, 0, off.stdout + off.stderr)
            self.assertFalse((game / "dinput8.dll").exists())
            self.assertEqual((game / "dinput8.dll.mod-off").read_bytes(), b"loader")
            self.assertEqual((game / "Nioh3Training.asi.mod-off").read_bytes(), b"tr")
            self.assertEqual((game / "SAVEDATA.BIN").read_bytes(), b"save-keep")
            self.assertEqual(run_sh(SH_OFF, game).returncode, 0)
            back = run_sh(SH_ON, game)
            self.assertEqual(back.returncode, 0, back.stdout + back.stderr)
            self.assertEqual((game / "dinput8.dll").read_bytes(), b"loader")
            self.assertEqual((game / "Nioh3EngineFix.asi").read_bytes(), b"ef")
            self.assertFalse((game / "dinput8.dll.mod-off").exists())
            self.assertEqual((game / "Nioh3EngineFix.ini").read_bytes(), b"ini-keep")
            self.assertEqual(run_sh(SH_OFF, Path(raw) / "missing").returncode, 3)

    def test_layout2_round_trip_parks_the_one_loader(self):
        # Rewrite layout 2: dinput8.dll + Nioh3Engine.asi off = no module DLL loads; the module folders stay as they are.
        for runner, off_script, on_script in SCRIPTS:
            with tempfile.TemporaryDirectory() as raw:
                game = Path(raw)
                (game / "Nioh3.exe").write_bytes(b"game")
                (game / "dinput8.dll").write_bytes(b"loader")
                (game / "Nioh3Engine.asi").write_bytes(b"engine")
                (game / "Mods/BossRematch").mkdir(parents=True)
                (game / "Mods/BossRematch/Nioh3BossRematch.dll").write_bytes(b"br")
                off = runner(off_script, game)
                self.assertEqual(off.returncode, 0, off.stdout + off.stderr)
                self.assertFalse((game / "Nioh3Engine.asi").exists())
                self.assertEqual((game / "Nioh3Engine.asi.mod-off").read_bytes(), b"engine")
                self.assertEqual((game / "Mods/BossRematch/Nioh3BossRematch.dll").read_bytes(), b"br")
                back = runner(on_script, game)
                self.assertEqual(back.returncode, 0, back.stdout + back.stderr)
                self.assertEqual((game / "Nioh3Engine.asi").read_bytes(), b"engine")
                self.assertEqual((game / "dinput8.dll").read_bytes(), b"loader")

    def test_round_trip_leaves_saves_and_settings(self):
        for runner, off_script, on_script in SCRIPTS:
            with tempfile.TemporaryDirectory() as raw:
                game = Path(raw)
                (game / "Nioh3.exe").write_bytes(b"game")
                (game / "dinput8.dll").write_bytes(b"loader")
                (game / "Nioh3EngineFix.asi").write_bytes(b"ef")
                (game / "Nioh3BossRematch.asi").write_bytes(b"br")
                (game / "Nioh3Training.asi").write_bytes(b"tr")
                (game / "Nioh3EngineFix.ini").write_bytes(b"ini-keep")
                (game / "SAVEDATA.BIN").write_bytes(b"save-keep")
                off = runner(off_script, game)
                self.assertEqual(off.returncode, 0, off.stdout + off.stderr)
                self.assertFalse((game / "dinput8.dll").exists())
                self.assertEqual((game / "dinput8.dll.mod-off").read_bytes(), b"loader")
                self.assertEqual((game / "Nioh3EngineFix.asi.mod-off").read_bytes(), b"ef")
                self.assertEqual((game / "Nioh3BossRematch.asi.mod-off").read_bytes(), b"br")
                self.assertEqual((game / "Nioh3Training.asi.mod-off").read_bytes(), b"tr")
                self.assertEqual((game / "Nioh3EngineFix.ini").read_bytes(), b"ini-keep")
                self.assertEqual((game / "SAVEDATA.BIN").read_bytes(), b"save-keep")
                self.assertEqual((game / "Nioh3.exe").read_bytes(), b"game")
                again = runner(off_script, game)
                self.assertEqual(again.returncode, 0, again.stdout + again.stderr)
                self.assertFalse((game / "dinput8.dll").exists())
                back = runner(on_script, game)
                self.assertEqual(back.returncode, 0, back.stdout + back.stderr)
                self.assertEqual((game / "dinput8.dll").read_bytes(), b"loader")
                self.assertEqual((game / "Nioh3Training.asi").read_bytes(), b"tr")
                self.assertFalse((game / "dinput8.dll.mod-off").exists())
                self.assertEqual((game / "SAVEDATA.BIN").read_bytes(), b"save-keep")
                self.assertEqual((game / "Nioh3EngineFix.ini").read_bytes(), b"ini-keep")

    def test_tidy_layout_from_the_nioh3engine_folder(self):
        # 2.0.28: the scripts lie in <game>/Nioh3Engine; the two loader files and the game's shaders are one folder up
        for runner, off_script, on_script in SCRIPTS:
            with tempfile.TemporaryDirectory() as raw:
                game, sd = self.shader_game(raw, b"ours")
                eng = game / "Nioh3Engine"
                (eng / "Common").mkdir(parents=True)
                shutil.move(str(sd), str(eng / sd.name))
                (eng / "Common/Core.dll").write_bytes(b"core")
                (game / "Nioh3Engine.asi").write_bytes(b"engine")
                for s in (off_script, on_script):
                    shutil.copy2(s, eng / s.name)
                off = runner(eng / off_script.name, eng)
                self.assertEqual(off.returncode, 0, off.stdout + off.stderr)
                self.assertEqual((game / "Nioh3Engine.asi.mod-off").read_bytes(), b"engine")
                self.assertEqual((game / "dinput8.dll.mod-off").read_bytes(), b"loader")
                self.assertEqual((game / "shader_dx12/0x29ee0902.file").read_bytes(), b"base")
                self.assertFalse((eng / sd.name).exists())
                self.assertEqual((eng / "Common/Core.dll").read_bytes(), b"core")
                back = runner(eng / on_script.name, eng)
                self.assertEqual(back.returncode, 0, back.stdout + back.stderr)
                self.assertEqual((game / "Nioh3Engine.asi").read_bytes(), b"engine")
                self.assertEqual((game / "dinput8.dll").read_bytes(), b"loader")

    def shader_game(self, raw, now):
        """Fake Steam folder with one swapped shader. now = bytes in shader_dx12 (b'base' = game, b'ours' = mod)."""
        game = Path(raw) / "Program Files (x86)" / "Nioh 3"
        (game / "shader_dx12").mkdir(parents=True)
        (game / "Nioh3.exe").write_bytes(b"game")
        (game / "dinput8.dll").write_bytes(b"loader")
        (game / "shader_dx12" / "0x29ee0902.file").write_bytes(now)
        (game / "shader_dx12" / "0x11111111.file").write_bytes(b"other")
        sd = game / "Nioh3Mod_shader_dx12"
        (sd / "original").mkdir(parents=True)
        (sd / "original" / "0x29ee0902.file").write_bytes(b"base")
        h = lambda b: hashlib.sha256(b).hexdigest()
        (sd / "shaders.txt").write_bytes(f"# name base ours\r\n0x29ee0902.file {h(b'base')} {h(b'ours')}\r\n".encode())
        return game, sd

    def check_shaders(self, runner, off_script):
        target = ("shader_dx12", "0x29ee0902.file")
        with tempfile.TemporaryDirectory() as raw:  # mod's file -> game's file, byte-exact, nothing left behind
            game, sd = self.shader_game(raw, b"ours")
            r = runner(off_script, game)
            self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
            self.assertEqual(game.joinpath(*target).read_bytes(), b"base")
            self.assertEqual((game / "shader_dx12" / "0x11111111.file").read_bytes(), b"other")
            self.assertFalse(sd.exists(), list(sd.rglob("*")) if sd.exists() else "")
            self.assertEqual(sorted(p.name for p in (game / "shader_dx12").iterdir()), ["0x11111111.file", "0x29ee0902.file"])
            self.assertEqual(runner(off_script, game).returncode, 0)
        with tempfile.TemporaryDirectory() as raw:  # Steam verify already put the game's file back
            game, sd = self.shader_game(raw, b"base")
            (game / "dinput8.dll").unlink()
            r = runner(off_script, game)
            self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
            self.assertEqual(game.joinpath(*target).read_bytes(), b"base")
            self.assertFalse(sd.exists())
        with tempfile.TemporaryDirectory() as raw:  # game update changed the file: never overwrite it
            game, sd = self.shader_game(raw, b"new game version")
            r = runner(off_script, game)
            self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
            self.assertIn("not the mod's file", r.stdout)
            self.assertEqual(game.joinpath(*target).read_bytes(), b"new game version")
            self.assertTrue((sd / "original" / "0x29ee0902.file").exists())
        with tempfile.TemporaryDirectory() as raw:  # damaged backup: stop, game file untouched
            game, sd = self.shader_game(raw, b"ours")
            (sd / "original" / "0x29ee0902.file").write_bytes(b"bad")
            r = runner(off_script, game)
            self.assertEqual(r.returncode, 1, r.stdout + r.stderr)
            self.assertEqual(game.joinpath(*target).read_bytes(), b"ours")
        with tempfile.TemporaryDirectory() as raw:  # a table name that leaves shader_dx12 is refused
            game, sd = self.shader_game(raw, b"ours")
            (sd / "shaders.txt").write_bytes(b"..\\Nioh3.exe a b\r\n")
            r = runner(off_script, game)
            self.assertEqual(r.returncode, 1, r.stdout + r.stderr)
            self.assertEqual((game / "Nioh3.exe").read_bytes(), b"game")

    @unittest.skipUnless(CMD, "needs cmd.exe")
    def test_restore_puts_game_shader_back(self):
        self.check_shaders(run, OFF)

    @unittest.skipUnless(SH, "needs sh")
    def test_linux_restore_puts_game_shader_back(self):
        self.check_shaders(run_sh, SH_OFF)

    def test_refuses_a_folder_without_the_game(self):
        for runner, off_script, _ in SCRIPTS:
            with tempfile.TemporaryDirectory() as raw:
                result = runner(off_script, Path(raw))
                self.assertEqual(result.returncode, 3, result.stdout + result.stderr)
                self.assertFalse(any(Path(raw).iterdir()))


if __name__ == "__main__":
    unittest.main()
