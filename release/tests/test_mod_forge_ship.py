"""End-to-end tests for shipping Nioh 3 Mod Forge in install_mod.py, full_install_zip.py, setup.py, and updater.py."""
import hashlib
import json
import os
from pathlib import Path
import sys
import tempfile
import unittest
from unittest import mock

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "release"))
sys.path.insert(0, str(ROOT / "tools" / "updater"))
sys.path.insert(0, str(ROOT / "tools" / "setup"))

import full_install_zip  # noqa: E402
import install_mod  # noqa: E402
import updater  # noqa: E402


def sha(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


class ModForgeShippingTests(unittest.TestCase):
    """The old Mod Forge (launcher/shrine), which N3_FORGE_APP=old still ships. The shared one, which ships by itself, is tested in test_forge_app.py."""

    def setUp(self):
        old = mock.patch.dict(os.environ, {"N3_FORGE_APP": "old"})
        old.start()
        self.addCleanup(old.stop)

    def test_install_mod_preserves_preinstalled_cancel_mod_as_cancel_asi_and_installs_mod_forge(self):
        # Layout-2 package (2.0.x): UAL dinput8.dll + the loader (Nioh3Engine.asi + Common/Core.dll) + EngineFix in its module folder,
        # plus Mod Forge (Windows exe + Linux tarball). The v1.9 fixture (a bare Nioh3EngineFix.asi) is refused by install_mod.py now.
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            pkg, game, saves, backups = root / "pkg", root / "game", root / "saves", root / "backups"
            for d in (pkg, game, saves):
                d.mkdir()
            (saves / "save.bin").write_bytes(b"SAVE-DATA")
            (game / "Nioh3.exe").write_bytes(b"MZ")

            # Scenario B: user already installed Cancel Mod (dinput8.dll + cancel.ini) BEFORE running Nioh3-Setup.exe!
            cancel_dll = b"NIOH3-CANCEL-MOD-STANDALONE-PROXY-v2.2"
            cancel_ini = b"[cancel]\ndodge=1\nmist=1\n"
            (game / "dinput8.dll").write_bytes(cancel_dll)
            (game / "cancel.ini").write_bytes(cancel_ini)

            ual_dll = b"Ultimate-ASI-Loader-v4.68"
            forge_exe = b"MZ-MOD-FORGE-EXE"
            linux_tgz = full_install_zip.build_linux_mod_forge_tarball()
            self.assertTrue(len(linux_tgz) > 1000)

            payloads = {
                "dinput8.dll": ual_dll,
                "Nioh3Engine.asi": b"Nioh3Engine loader (built test)",
                "Common/Core.dll": b"Nioh3 Core (built test)",
                "Performance/EngineFix/Nioh3EngineFix.dll": b"Nioh3EngineFix 2.0.28 (built test)",
                "Performance/EngineFix/Nioh3EngineFix.ini": b"[General]\n",
                "Nioh3ModForge.exe": forge_exe,
                "Nioh3-Mod-Forge-Linux.tar.gz": linux_tgz,
            }
            for name, data in payloads.items():
                (pkg / name).parent.mkdir(parents=True, exist_ok=True)
                (pkg / name).write_bytes(data)
            sums = "".join(f"{sha(d)}  {n}\n" for n, d in sorted(payloads.items()))
            (pkg / "SHA256SUMS.txt").write_text(sums, encoding="utf-8")

            backup = install_mod.install(pkg, game, saves, backups, running=lambda: False)
            self.assertEqual((game / "dinput8.dll").read_bytes(), ual_dll)
            self.assertEqual((game / "Nioh3Engine.asi").read_bytes(), payloads["Nioh3Engine.asi"])
            self.assertEqual((game / "Common/Core.dll").read_bytes(), payloads["Common/Core.dll"])
            self.assertTrue((game / "cancel.asi").is_file())
            self.assertEqual((game / "cancel.asi").read_bytes(), cancel_dll)
            self.assertEqual((game / "cancel.ini").read_bytes(), cancel_ini)
            self.assertEqual((game / "Nioh3ModForge.exe").read_bytes(), forge_exe)
            receipt = json.loads((backup / "receipt.json").read_text(encoding="utf-8"))
            self.assertEqual(receipt["preserved_proxy"]["name"], "cancel.asi")

    @unittest.skipIf(os.name == "nt", "only the Linux installer unpacks it")
    def test_a_package_without_the_linux_forge_leaves_the_installed_one(self):
        """The full-install zip for Windows has none (forge_app.py): the tarball of an older version in the game folder is not unpacked again."""
        with tempfile.TemporaryDirectory() as td:
            pkg, game, saves = (Path(td) / n for n in ("pkg", "game", "saves"))
            for d in (pkg, game / "Nioh3ModForge" / "linux", saves):
                d.mkdir(parents=True)
            (game / "Nioh3.exe").write_bytes(b"MZ")
            (game / "Nioh3-Mod-Forge-Linux.tar.gz").write_bytes(full_install_zip.build_linux_mod_forge_tarball())
            (game / "Nioh3ModForge/linux/shrine.sh").write_bytes(b"newer")
            files = {"Nioh3Engine.asi": b"loader", "Common/Core.dll": b"core", "Performance/EngineFix/Nioh3EngineFix.dll": b"fix", "Nioh3ModForge.exe": b"MZ"}
            for name, data in files.items():
                (pkg / name).parent.mkdir(parents=True, exist_ok=True)
                (pkg / name).write_bytes(data)
            (pkg / "SHA256SUMS.txt").write_text("".join(f"{sha(d)}  {n}\n" for n, d in files.items()), encoding="utf-8")
            install_mod.install(pkg, game, saves, Path(td) / "backups", running=lambda: False, fresh_ok=True)
            self.assertEqual((game / "Nioh3ModForge/linux/shrine.sh").read_bytes(), b"newer")

    # (the v1.9 updater "extras" test is gone: tools/updater/updater.py has no manifest "extras" handling any more, so it only
    # changed the EngineFix file and asserted changed == 2 against behaviour that no longer exists)

    def test_extract_linux_mod_forge_safely_unpacks_web_ui_and_scripts(self):
        with tempfile.TemporaryDirectory() as td:
            game = Path(td) / "game"
            game.mkdir()
            tgz = game / "Nioh3-Mod-Forge-Linux.tar.gz"
            tgz.write_bytes(full_install_zip.build_linux_mod_forge_tarball())
            dest = install_mod.extract_linux_mod_forge(tgz, game)
            self.assertTrue((dest / "rules.json").is_file())
            self.assertTrue((dest / "linux" / "shrine.sh").is_file())
            self.assertTrue((dest / "linux" / "shrine_web.py").is_file())
            self.assertTrue((dest / "linux" / "shrine_tk.py").is_file())


    def test_linux_tarball_starts_from_source_by_itself(self):
        """Every module shrine.sh needs is in the tarball (nothing is picked up from the source tree)."""
        import subprocess, tarfile, tempfile
        with tempfile.TemporaryDirectory() as td:
            with tarfile.open(fileobj=__import__("io").BytesIO(full_install_zip.build_linux_mod_forge_tarball())) as tf:
                tf.extractall(td, filter="data")
            got = subprocess.run([sys.executable, "-c", "import shrine_web, engine_layout; print(engine_layout.__file__)"],
                                 cwd=str(Path(td) / "Nioh3-Mod-Forge-Linux" / "linux"), capture_output=True, text=True)
            self.assertEqual(got.returncode, 0, got.stderr)
            self.assertIn("Nioh3-Mod-Forge-Linux", got.stdout)

    def test_linux_tarball_ships_native_build_executable(self):
        import io
        import os
        import tarfile
        with tempfile.TemporaryDirectory() as td:
            native = Path(td) / "nioh3-mod-forge"
            native.write_bytes(b"\x7fELF-native-forge")
            with mock.patch.dict(os.environ, {"NIOH3_FORGE_LINUX_NATIVE": str(native)}):
                tgz = full_install_zip.build_linux_mod_forge_tarball()
            with tarfile.open(fileobj=io.BytesIO(tgz), mode="r:gz") as tf:
                info = tf.getmember("Nioh3-Mod-Forge-Linux/linux/nioh3-mod-forge")
                self.assertEqual(info.mode, 0o755)
                self.assertEqual(tf.extractfile(info).read(), b"\x7fELF-native-forge")
            game = Path(td) / "game"
            game.mkdir()
            (game / "f.tar.gz").write_bytes(tgz)
            dest = install_mod.extract_linux_mod_forge(game / "f.tar.gz", game)
            out = dest / "linux" / "nioh3-mod-forge"
            self.assertEqual(out.read_bytes(), b"\x7fELF-native-forge")
            if os.name != "nt":
                self.assertTrue(out.stat().st_mode & 0o111)

    def test_linux_tarball_ignores_a_non_elf_native_build(self):
        import io
        import os
        import tarfile
        with tempfile.TemporaryDirectory() as td:
            bogus = Path(td) / "nioh3-mod-forge"
            bogus.write_bytes(b"MZ not linux")
            with mock.patch.dict(os.environ, {"NIOH3_FORGE_LINUX_NATIVE": str(bogus)}):
                self.assertIsNone(full_install_zip.linux_native_forge())
                tgz = full_install_zip.build_linux_mod_forge_tarball()
            with tarfile.open(fileobj=io.BytesIO(tgz), mode="r:gz") as tf:
                self.assertNotIn("Nioh3-Mod-Forge-Linux/linux/nioh3-mod-forge", tf.getnames())

    def test_pack_mod_forge_refuses_to_ship_linux_without_native_build(self):
        import os
        import pack_mod_forge
        with tempfile.TemporaryDirectory() as td, \
                mock.patch.dict(os.environ, {"NIOH3_FORGE_LINUX_NATIVE": str(Path(td) / "missing")}), \
                mock.patch.object(pack_mod_forge.sys, "platform", "linux"):
            with self.assertRaises(SystemExit) as ctx:
                pack_mod_forge.main(["--out", td])
            self.assertIn("Linux native Mod Forge missing", str(ctx.exception))
            self.assertEqual(pack_mod_forge.main(["--out", td, "--allow-no-linux-native"]), 0)
            self.assertTrue((Path(td) / "Nioh3-Mod-Forge-Linux.tar.gz").is_file())


if __name__ == "__main__":
    unittest.main(verbosity=2)
