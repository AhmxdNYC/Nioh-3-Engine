import hashlib
import json
import re
import sys
import tempfile
import types
import unittest
import zipfile
from pathlib import Path
from unittest import mock

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent
sys.path.insert(0, str(HERE))

import gen_modules as gm
import mod_packages as mp
import publish_github as pg


def _synthetic_pool() -> dict[str, bytes]:
    """Full in-memory file pool matching every shipped module + core loader files."""
    pool = {
        "dinput8.dll": b"MZ-dinput8-pinned",
        "LICENSE-UltimateASILoader.txt": b"MIT License",
        "Nioh3Engine.asi": b"MZ-engine-asi",
        "Common/Core.dll": b"MZ-core-dll",
    }
    for m in gm.every_module(ROOT):
        if not m.shipped:
            continue
        for rel in m.files():
            pool[rel] = f"content:{rel}".encode("utf-8")
    return pool


class ModPackagesCatalog(unittest.TestCase):
    def test_readme_links_every_pack_and_every_shipped_mod(self):
        readme = (ROOT / "README.md").read_text(encoding="utf-8")
        cat = mp.catalog(ROOT)
        base = f"https://github.com/{mp.REPO}/releases/download/{mp.MODS_TAG}/"
        self.assertGreaterEqual(len(cat["packs"]), 7)
        self.assertGreaterEqual(len(cat["mods"]), 25)
        for entry in cat["packs"] + cat["mods"]:
            want_url = base + entry["file"]
            self.assertIn(want_url, readme, f"README.md is missing direct download link {want_url}")

    def test_transitive_tool_closure_includes_menu_and_mod_deps(self):
        cat = mp.catalog(ROOT)
        by_slug = {m["slug"]: m for m in cat["mods"]}
        br = by_slug["BossRush"]
        for tool in ("Bosses", "Combat", "Frames", "Trips", "Menu", "MenuUi", "Present", "Input", "GameState", "Reports"):
            self.assertIn(tool, br["tools"], f"BossRush missing transitive tool {tool}")
        ef = by_slug["EngineFix"]
        for tool in ("Pso", "Present", "Probe", "Reports", "GameState", "Menu", "MenuUi"):
            self.assertIn(tool, ef["tools"], f"EngineFix missing transitive tool {tool}")


class ModPackagesBuildAndFastPath(unittest.TestCase):
    def test_build_check_and_fast_path_reuse(self):
        pool = _synthetic_pool()
        with tempfile.TemporaryDirectory() as td:
            d1 = Path(td) / "v1" / "mods"
            r1 = mp.build_from_pool(pool, d1, version="2.1.0", log=None)
            self.assertEqual(r1["reused"], [])
            self.assertEqual(mp.check_dir(d1, ROOT), [])

            # Inspect one standalone mod zip (BossRush) to verify loader + Core + tools + mod files + INSTALL.txt
            with zipfile.ZipFile(d1 / "Nioh3-Mod-BossRush.zip") as z:
                names = set(z.namelist())
                for req in (*mp.CORE_FILES, "Mods/BossRush/Nioh3BossRush.dll", "Mods/BossRush/manifest.ini",
                            "Mods/Tools/Menu/Nioh3Menu.dll", "Mods/Tools/Bosses/Nioh3Bosses.dll",
                            "INSTALL.txt", "SHA256SUMS.txt"):
                    self.assertIn(req, names)
                # Must NOT pull unrelated mods like Roguelike or EngineFix
                self.assertNotIn("Mods/Roguelike/Nioh3Roguelike.dll", names)
                self.assertNotIn("Performance/EngineFix/Nioh3EngineFix.dll", names)

            # Fast-path incremental rebuild: change ONLY BossRush DLL -> only BossRush + packs containing BossRush rebuild!
            pool2 = dict(pool)
            pool2["Mods/BossRush/Nioh3BossRush.dll"] = b"MZ-bossrush-v2.1.1-updated"
            d2 = Path(td) / "v2" / "mods"
            r2 = mp.build_from_pool(pool2, d2, version="2.1.1", prev_dir=d1, log=None)
            self.assertEqual(
                sorted(r2["rebuilt"]),
                ["Nioh3-Mod-BossRush.zip", "Nioh3-Pack-BossModes.zip", "Nioh3-Pack-SideMods.zip"],
            )
            self.assertEqual(len(r2["reused"]), len(r1["rebuilt"]) - 3)
            # Unchanged zips keep byte-exact SHA-256
            self.assertEqual(r1["sums"]["Nioh3-Mod-EngineFix.zip"], r2["sums"]["Nioh3-Mod-EngineFix.zip"])
            self.assertEqual(r1["sums"]["Nioh3-Pack-EngineFix.zip"], r2["sums"]["Nioh3-Pack-EngineFix.zip"])
            self.assertNotEqual(r1["sums"]["Nioh3-Mod-BossRush.zip"], r2["sums"]["Nioh3-Mod-BossRush.zip"])
            self.assertEqual(mp.check_dir(d2, ROOT), [])

            # Core runtime change rebuilds every zip
            pool3 = dict(pool2)
            pool3["Common/Core.dll"] = b"MZ-core-v2.1.2"
            d3 = Path(td) / "v3" / "mods"
            r3 = mp.build_from_pool(pool3, d3, version="2.1.2", prev_dir=d2, log=None)
            self.assertEqual(r3["reused"], [])
            self.assertEqual(len(r3["rebuilt"]), len(r1["rebuilt"]))
            self.assertEqual(mp.check_dir(d3, ROOT), [])

    def test_build_from_zip_roundtrip(self):
        pool = _synthetic_pool()
        with tempfile.TemporaryDirectory() as td:
            src_zip = Path(td) / "Nioh3-2.1.0-manual-setup.zip"
            with zipfile.ZipFile(src_zip, "w", zipfile.ZIP_DEFLATED) as z:
                for k, v in sorted(pool.items()):
                    z.writestr(k, v)
            out_mods = Path(td) / "mods"
            res = mp.build_from_zip(src_zip, out_mods, log=None)
            self.assertEqual(res["manifest"]["version"], "2.1.0")
            self.assertEqual(mp.check_dir(out_mods, ROOT), [])


class PublishModPackages(unittest.TestCase):
    def _stage_dir(self, base: Path, files: dict[str, bytes]) -> Path:
        base.mkdir(parents=True, exist_ok=True)
        sums = []
        for n, b in sorted(files.items()):
            (base / n).write_bytes(b)
            sums.append(f"{hashlib.sha256(b).hexdigest()}  {n}\n")
        (base / "SHA256SUMS.txt").write_text("".join(sums), encoding="utf-8")
        return base

    def test_diff_only_upload_and_stale_cleanup_on_mods_latest(self):
        with tempfile.TemporaryDirectory() as td:
            out = Path(td) / "out"
            self._stage_dir(out, {"a.bin": b"main"})
            mods = self._stage_dir(out / "mods", {
                "Nioh3-Mod-EngineFix.zip": b"ef-unchanged",
                "Nioh3-Mod-BossRush.zip": b"br-new",
                "mods-manifest.json": b'{"version":"9.9.9"}',
            })
            ef_sha = "sha256:" + hashlib.sha256(b"ef-unchanged").hexdigest()
            br_old = "sha256:" + hashlib.sha256(b"br-old").hexdigest()
            remote_state = {
                "Nioh3-Mod-EngineFix.zip": ef_sha,
                "Nioh3-Mod-BossRush.zip": br_old,
                "Nioh3-Mod-RetiredOld.zip": "sha256:" + "0" * 64,
            }
            uploaded, deleted, patched = [], [], []

            def fake_upload(tag, repo, labels=False):
                def up(f):
                    uploaded.append((tag, f.name))
                    remote_state[f.name] = "sha256:" + hashlib.sha256(f.read_bytes()).hexdigest()
                    return True, ""
                return up

            def fake_run(cmd, **kw):
                if cmd[:3] == ["gh", "release", "delete-asset"]:
                    deleted.append((cmd[3], cmd[4]))
                    remote_state.pop(cmd[4], None)
                elif cmd[:3] == ["gh", "api", "-X"] and cmd[3] == "PATCH":
                    patched.append(cmd)
                return types.SimpleNamespace(returncode=0, stdout="", stderr="")

            o = types.SimpleNamespace(tag="v9.9.9", target="main", dry_run=False, upload_jobs=2, upload_retries=1)
            with mock.patch.object(pg, "find_release", return_value={"id": 42, "draft": False}), \
                 mock.patch.object(pg, "remote_digests", side_effect=lambda r, rid: dict(remote_state)), \
                 mock.patch.object(pg, "gh_upload", side_effect=fake_upload), \
                 mock.patch.object(pg.subprocess, "run", side_effect=fake_run), \
                 mock.patch.object(pg, "check_digests", return_value=0) as chk:
                rc = pg.publish_mod_packages(o, pg.PUBLIC_REPO, mods)

            self.assertEqual(rc, 0)
            up_names = {n for _, n in uploaded}
            # Unchanged zip skipped; only changed zip + manifest + SHA256SUMS uploaded!
            self.assertNotIn("Nioh3-Mod-EngineFix.zip", up_names)
            self.assertEqual(up_names, {"Nioh3-Mod-BossRush.zip", "mods-manifest.json", "SHA256SUMS.txt"})
            self.assertEqual(deleted, [("mods-latest", "Nioh3-Mod-RetiredOld.zip")])
            self.assertTrue(any("prerelease=true" in c and "make_latest=false" in c for c in patched))
            chk.assert_called_once()

    def test_dry_run_syncs_without_network(self):
        with tempfile.TemporaryDirectory() as td:
            out = Path(td) / "out"
            self._stage_dir(out, {"a.bin": b"main"})
            self._stage_dir(out / "mods", {"Nioh3-Mod-EngineFix.zip": b"ef"})
            with mock.patch.object(pg, "public_version", return_value="9.9.9"), \
                 mock.patch.object(pg, "public_tags", return_value=["v9.9.8"]), \
                 mock.patch.object(pg, "launch_gate"), \
                 mock.patch.object(pg, "find_release", side_effect=AssertionError("no gh calls in dry run")):
                rc = pg.main(["--tag", "v9.9.9", "--notes", "n", "--dir", str(out), "--dry-run"])
            self.assertEqual(rc, 0)


if __name__ == "__main__":
    unittest.main()
