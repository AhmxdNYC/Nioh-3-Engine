"""End-to-end tests for shipping Nioh 3 Mod Forge in install_mod.py, full_install_zip.py, setup.py, and updater.py."""
import hashlib
import json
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
    def test_install_mod_preserves_preinstalled_cancel_mod_as_cancel_asi_and_installs_mod_forge(self):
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
            ef_asi = b"Nioh3EngineFix 1.9.25 (built test)"
            forge_exe = b"MZ-MOD-FORGE-EXE"
            linux_tgz = full_install_zip.build_linux_mod_forge_tarball()
            self.assertTrue(len(linux_tgz) > 1000)

            payloads = {
                "dinput8.dll": ual_dll,
                "Nioh3EngineFix.asi": ef_asi,
                "Nioh3ModForge.exe": forge_exe,
                "Nioh3-Mod-Forge-Linux.tar.gz": linux_tgz,
            }
            for name, data in payloads.items():
                (pkg / name).write_bytes(data)
            sums = "".join(f"{sha(d)}  {n}\n" for n, d in sorted(payloads.items()))
            (pkg / "SHA256SUMS.txt").write_text(sums, encoding="utf-8")

            backup = install_mod.install(pkg, game, saves, backups, running=lambda: False)
            self.assertEqual((game / "dinput8.dll").read_bytes(), ual_dll)
            self.assertTrue((game / "cancel.asi").is_file())
            self.assertEqual((game / "cancel.asi").read_bytes(), cancel_dll)
            self.assertEqual((game / "cancel.ini").read_bytes(), cancel_ini)
            self.assertEqual((game / "Nioh3ModForge.exe").read_bytes(), forge_exe)
            receipt = json.loads((backup / "receipt.json").read_text(encoding="utf-8"))
            self.assertEqual(receipt["preserved_proxy"]["name"], "cancel.asi")

    def test_updater_extras_installs_mod_forge_and_rolls_back_cleanly(self):
        with tempfile.TemporaryDirectory() as td:
            game = Path(td) / "game"
            game.mkdir()
            (game / "Nioh3.exe").write_bytes(b"MZ")
            (game / "Nioh3EngineFix.asi").write_bytes(b"Nioh3EngineFix 1.9.24 (built old)")

            new_ef = b"Nioh3EngineFix 1.9.25 (built new)"
            new_forge = b"MZ-MOD-FORGE-NEW"
            linux_tgz = full_install_zip.build_linux_mod_forge_tarball()
            manifest = {
                "schema": 1,
                "version": "1.9.25",
                "news": "1.9.25: Bundled Nioh 3 Mod Forge.",
                "files": [
                    {"name": "Nioh3EngineFix.asi", "sha256": sha(new_ef), "url": "https://example.invalid/Nioh3EngineFix.asi"}
                ],
                "extras": [
                    {"name": "Nioh3ModForge.exe", "sha256": sha(new_forge), "url": "https://example.invalid/Nioh3ModForge.exe"},
                    {"name": "Nioh3-Mod-Forge-Linux.tar.gz", "sha256": sha(linux_tgz), "url": "https://example.invalid/Nioh3-Mod-Forge-Linux.tar.gz"},
                ],
            }
            blobs = {
                "https://example.invalid/stable.json": json.dumps(manifest).encode("utf-8"),
                "https://example.invalid/Nioh3EngineFix.asi": new_ef,
                "https://example.invalid/Nioh3ModForge.exe": new_forge,
                "https://example.invalid/Nioh3-Mod-Forge-Linux.tar.gz": linux_tgz,
            }

            with mock.patch.object(updater, "game_running", return_value=False), \
                 mock.patch.object(updater, "fetch", side_effect=lambda url, limit=updater.MAX_FILE: blobs[url]):
                res = updater.update(game, manifest_url="https://example.invalid/stable.json", progress=lambda _m: None)
                self.assertEqual(res["version"], "1.9.25")
                self.assertEqual(res["changed"], 2)
                self.assertEqual((game / "Nioh3EngineFix.asi").read_bytes(), new_ef)
                self.assertEqual((game / "Nioh3ModForge.exe").read_bytes(), new_forge)

                updater.rollback(game, res["backup"])
                self.assertEqual((game / "Nioh3EngineFix.asi").read_bytes(), b"Nioh3EngineFix 1.9.24 (built old)")
                self.assertFalse((game / "Nioh3ModForge.exe").exists())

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
