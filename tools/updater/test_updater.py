import contextlib
import copy
import io
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch
import updater as u

REAL_COUNT_UPDATE = u.count_update


class UpdaterTests(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.root = Path(self.tmp.name)
        self.url = "https://updates.example/manifest.json"
        self.payload = b"new binary"
        self.manifest = {"schema": 1, "version": "1.2.3", "news": "New release",
                         "files": [{"name": "Nioh3EngineFix.asi", "sha256": u.digest(self.payload),
                                    "url": "https://updates.example/engine.asi"}]}
        # Local fake manifest + payload; transport injected only in tests, no HTTP bypass in CLI.
        self.fixture = self.root / "manifest.json"
        self.fixture.write_text(json.dumps(self.manifest))
        self.net = patch.object(u, "fetch", side_effect=self.fetch).start()
        self.addCleanup(patch.stopall)
        patch.object(u, "game_running", return_value=False).start()
        self.count = patch.object(u, "count_update", return_value=True).start()

    def fetch(self, url, limit=u.MAX_FILE):
        return self.fixture.read_bytes() if url == self.url else self.payload

    def install(self):
        return u.update(self.root, self.url)

    def test_newer_binary_blocks_downgrade_without_payload_download(self):
        binary = self.root / "Nioh3EngineFix.asi"
        original = b"MZ\0Nioh3EngineFix 1.10.0 (built Oct 27 2026)\0"
        binary.write_bytes(original)
        messages = []
        result = u.update(self.root, self.url, messages.append)
        self.assertTrue(result["already_newer"])
        self.assertEqual(result["changed"], 0)
        self.assertEqual(binary.read_bytes(), original)
        self.assertEqual(self.net.call_count, 1)
        self.assertIn("Already newer", messages[-1])

    def test_version_uses_binary_not_stale_log_and_compares_numerically(self):
        (self.root / "Nioh3EngineFix.log").write_text("Nioh3EngineFix 99.0.0 (built yesterday)")
        self.assertIsNone(u.installed_version(self.root))
        self.assertGreater(u.version_tuple("1.10.0"), u.version_tuple("1.9.99"))
        self.assertLess(u.version_tuple("1.7.85"), u.version_tuple("2.0.0"))

    def test_name_lists_replace_and_existing_ini_stays(self):
        files = []
        for name in u.NAME_LISTS:
            body = ("names " + name).encode()
            (self.root / name).write_bytes(b"old names")
            files.append({"name": name, "sha256": u.digest(body), "url": "https://updates.example/" + name})
            self.payloads = getattr(self, "payloads", {})
            self.payloads[name] = body
        ini = self.root / "Nioh3EngineFix.ini"
        ini.write_bytes(b"player settings")
        files.append({"name": ini.name, "sha256": u.digest(b"default ini"),
                      "url": "https://updates.example/default.ini"})
        self.payloads[ini.name] = b"default ini"
        self.manifest["files"] = files
        self.fixture.write_text(json.dumps(self.manifest))
        original_fetch = self.fetch

        def fetch(url, limit=u.MAX_FILE):
            if url == self.url:
                return self.fixture.read_bytes()
            name = url.rsplit("/", 1)[-1]
            return self.payloads[name]

        self.net.side_effect = fetch
        result = self.install()
        self.assertEqual(result["changed"], len(u.NAME_LISTS))
        for name in u.NAME_LISTS:
            self.assertEqual((self.root / name).read_bytes(), self.payloads[name])
        self.assertEqual(ini.read_bytes(), b"player settings")
        original_fetch  # kept so the default fetch stays defined for other tests

    def test_shipped_181_updater_refuses_the_new_name_lists_before_any_write(self):
        # The updater.exe already in players' 1.8.1 folders uses SHIPPED_181_ALLOWED.
        # action_records.tsv is on that list. The other four names are not, so validate()
        # raises before download and the installed ASI is left untouched.
        asi = self.root / "Nioh3EngineFix.asi"
        asi.write_bytes(b"installed asi")
        files = [{"name": "Nioh3EngineFix.asi", "sha256": u.digest(b"new asi"),
                  "url": "https://updates.example/engine.asi"}]
        for name in u.NAME_LISTS:
            files.append({"name": name, "sha256": u.digest(b"names"), "url": "https://updates.example/" + name})
        manifest = dict(self.manifest, files=files)
        with patch.object(u, "ALLOWED", set(u.SHIPPED_181_ALLOWED)):
            with self.assertRaisesRegex(ValueError, "Unapproved or duplicate filename"):
                u.validate(manifest)
            self.fixture.write_text(json.dumps(manifest))
            with self.assertRaisesRegex(ValueError, "Unapproved or duplicate filename"):
                self.install()
        self.assertEqual(asi.read_bytes(), b"installed asi")
        self.assertFalse((self.root / "Nioh3BossRematch_bosses.tsv").exists())
        records_only = dict(self.manifest, files=[
            {"name": "Nioh3Training_action_records.tsv", "sha256": u.digest(b"records"),
             "url": "https://updates.example/records.tsv"}])
        with patch.object(u, "ALLOWED", set(u.SHIPPED_181_ALLOWED)):
            self.assertEqual(u.validate(records_only)["files"][0]["name"], "Nioh3Training_action_records.tsv")

    def test_action_records_ship_and_rollback(self):
        name="Nioh3Training_action_records.tsv"
        self.manifest["files"]=[{"name":name,"sha256":u.digest(self.payload),"url":"https://updates.example/records.tsv"}]
        self.fixture.write_text(json.dumps(self.manifest))
        result=self.install()
        self.assertEqual((self.root/name).read_bytes(),self.payload)
        u.rollback(self.root,result["backup"])
        self.assertFalse((self.root/name).exists())

    def test_install_backup_preserve_ini_and_rollback(self):
        binary = self.root / "Nioh3EngineFix.asi"
        ini = self.root / "Nioh3EngineFix.ini"
        binary.write_bytes(b"old")
        ini.write_bytes(b"player settings")
        self.manifest["files"].append({"name": ini.name, "sha256": u.digest(self.payload),
                                       "url": "https://updates.example/default.ini"})
        self.fixture.write_text(json.dumps(self.manifest))
        result = self.install()
        self.assertEqual(result["changed"], 1)
        self.assertEqual(binary.read_bytes(), self.payload)
        self.assertEqual(ini.read_bytes(), b"player settings")
        self.assertEqual(self.install()["changed"], 0)
        u.rollback(self.root, result["backup"])
        self.assertEqual(binary.read_bytes(), b"old")
        self.assertEqual(ini.read_bytes(), b"player settings")

    def test_manifest_cli_and_config_select_hidden_endpoint(self):
        (self.root / "Nioh3.exe").write_bytes(b"fake executable")
        cfg = self.root / "Nioh3Updater.ini"
        cfg.write_text("[Update]\nManifestUrl=" + self.url)
        with patch.object(u, "pause"):
            self.assertEqual(u.main(["--game-dir", str(self.root), "--config", str(cfg), "--no-pause"]), 0)
        self.assertEqual((self.root / "Nioh3EngineFix.asi").read_bytes(), self.payload)
        self.assertEqual(u.manifest_url(self.url, self.root / "missing.ini"), self.url)
        with patch.object(u, "update", return_value={"version":"1.2.3","changed":0,"backup":None}) as apply:
            self.assertEqual(u.main(["--game-dir", str(self.root), "--manifest", self.url, "--no-pause"]), 0)
            self.assertEqual(apply.call_args.args[1], self.url)

    def test_update_count_only_official_changed_and_opt_out(self):
        (self.root / "Nioh3.exe").write_bytes(b"fake executable")
        # custom manifest: never counted
        self.assertEqual(u.main(["--game-dir", str(self.root), "--manifest", self.url, "--no-pause"]), 0)
        self.count.assert_not_called()
        fake = {"version": "1.2.3", "changed": 2, "backup": "b" * 32, "from": "1.2.2"}
        old = self.root / "Nioh3EngineFix.ini"  # up to 2.0.27; nobody reads Share data there any more
        old.write_text("[Report]" + chr(10) + "ShareData = 1" + chr(10))
        efini = self.root / "Mods" / "Tools" / "Reports" / "Nioh3Reports.ini"
        efini.parent.mkdir(parents=True)
        with patch.object(u, "update", return_value=fake):
            # 1.8.41 opt-in: no Nioh3Reports.ini, or Share data off, never counts
            self.assertEqual(u.main(["--game-dir", str(self.root), "--no-pause"]), 0)
            self.count.assert_not_called()
            efini.write_text("[Report]" + chr(10) + "ShareData = 0" + chr(10))
            self.assertEqual(u.main(["--game-dir", str(self.root), "--no-pause"]), 0)
            self.count.assert_not_called()
            # player turned on Share data in the mod menu: the official manifest update counts once
            efini.write_text("[Report]" + chr(10) + "ShareData = 1" + chr(10))
            self.assertEqual(u.main(["--game-dir", str(self.root), "--no-pause"]), 0)
            self.count.assert_called_once_with("1.2.2", "1.2.3")
            self.count.reset_mock()
            self.assertEqual(u.main(["--game-dir", str(self.root), "--no-pause", "--no-count"]), 0)
            cfg = self.root / "off.ini"
            cfg.write_text("[Update]" + chr(10) + "ManifestUrl=" + u.MANIFEST_URL + chr(10) + "CountUpdate = 0" + chr(10))
            self.assertEqual(u.main(["--game-dir", str(self.root), "--config", str(cfg), "--no-pause"]), 0)
            self.count.assert_not_called()
            # plain double-click: Nioh3Updater.ini in the game folder is read without --config
            (self.root / "Nioh3Updater.ini").write_text("[Update]" + chr(10) + "CountUpdate = 0" + chr(10))
            self.assertEqual(u.main(["--game-dir", str(self.root), "--no-pause"]), 0)
            # a bad value never fails the update and means no count
            (self.root / "Nioh3Updater.ini").write_text("[Update]" + chr(10) + "CountUpdate = maybe" + chr(10))
            self.assertEqual(u.main(["--game-dir", str(self.root), "--no-pause"]), 0)
            self.count.assert_not_called()
            (self.root / "Nioh3Updater.ini").unlink()
            self.assertEqual(u.main(["--game-dir", str(self.root), "--no-pause"]), 0)
            self.count.assert_called_once()
            self.count.reset_mock()
        with patch.object(u, "update", return_value={"version": "1.2.3", "changed": 0, "backup": None}):
            self.assertEqual(u.main(["--game-dir", str(self.root), "--no-pause"]), 0)
        self.count.assert_not_called()

    def test_a_test_run_never_reaches_the_real_counter(self):
        with patch.object(u.urllib.request, "build_opener", side_effect=AssertionError("a request left the updater")) as opened:
            self.assertFalse(REAL_COUNT_UPDATE("1.8.23", "1.8.24"))
        opened.assert_not_called()

    def test_count_update_body_and_never_raises(self):
        sent = {}

        class Resp:
            status = 202
            def __enter__(self): return self
            def __exit__(self, *a): return False

        class Opener:
            def open(self, req, timeout):
                sent.update(url=req.full_url, method=req.get_method(), body=json.loads(req.data), timeout=timeout)
                return Resp()

        class Boom:
            def open(self, req, timeout):
                raise OSError("offline")

        fresh = type("M", (), {"count_update": staticmethod(REAL_COUNT_UPDATE)})
        self.assertTrue(fresh.count_update("1.8.23", "1.8.24", opener=Opener()))
        self.assertEqual(sent["body"], {"schema": 1, "from": "1.8.23", "to": "1.8.24"})
        self.assertEqual((sent["method"], sent["timeout"]), ("POST", 5))
        self.assertEqual(sent["url"], "https://nioh3-mod-feedback.vercel.app/api/updates")
        self.assertFalse(fresh.count_update("1.8.23", "1.8.24", opener=Boom()))
        self.assertFalse(fresh.count_update("1.8.23", "1.8.24", url="http://x/api/updates", opener=Opener()))

    def test_packaged_updater_prefers_adjacent_game(self):
        (self.root / "Nioh3.exe").write_bytes(b"fake executable")
        with patch.object(u.sys, "frozen", True, create=True), patch.object(u.sys, "executable", str(self.root / "Nioh3Updater.exe")), patch.object(u, "detect_game") as steam:
            self.assertEqual(u.choose_game(), self.root.resolve())
            steam.assert_not_called()

    def test_invalid_config_or_manifest_fails_before_writes(self):
        cfg = self.root / "Nioh3Updater.ini"
        for value in ("http://example.com/x", "https://user:pass@example.com/x", "https://example.com/x#frag", ""):
            cfg.write_text("[Update]\nManifestUrl=" + value)
            self.assertEqual(u.main(["--config", str(cfg), "--no-pause"]), 1)
        self.assertEqual(u.main(["--config", str(self.root / "missing.ini"), "--no-pause"]), 1)
        self.assertEqual(u.main(["--manifest", "http://example.com/x", "--no-pause"]), 1)
        self.net.assert_not_called()
        self.assertFalse((self.root / "nioh3-update-backups").exists())

    def test_a_file_for_the_other_system_is_not_loaded(self):
        for linux, other in ((False, "linux"), (True, "windows")):
            m = copy.deepcopy(self.manifest)
            m["files"][0]["os"] = other
            skipped, asked = m["files"][0], []
            with patch.object(u, "on_linux", lambda: linux), patch.object(
                    u, "fetch", side_effect=lambda url, limit=0: json.dumps(m).encode() if "json" in url else asked.append(url) or self.fetch(url)):
                self.assertFalse(u.for_this_system(skipped))
                self.assertTrue(u.for_this_system({"name": "x"}) and u.for_this_system({"os": "linux" if linux else "windows"}))
                self.install()
            self.assertNotIn(skipped["url"], asked)
        if os.name == "nt":
            self.assertFalse(u.on_linux())

    def test_new_files_removed_on_rollback(self):
        result = self.install()
        u.rollback(self.root, result["backup"])
        self.assertFalse((self.root / "Nioh3EngineFix.asi").exists())

    def test_hash_failure_changes_nothing(self):
        self.payload = b"corrupted"
        with self.assertRaisesRegex(ValueError, "SHA256"):
            self.install()
        self.assertFalse((self.root / "Nioh3EngineFix.asi").exists())

    def test_running_game_refuses_before_network(self):
        with patch.object(u, "game_running", return_value=True):
            with self.assertRaises(RuntimeError):
                self.install()
        self.net.assert_not_called()

    def test_process_inspection_failure_refuses(self):
        with patch.object(u, "game_running", side_effect=OSError("process check failed")):
            with self.assertRaises(OSError):
                self.install()
        self.net.assert_not_called()

    def test_manifest_rejects_paths_duplicates_hash_and_http(self):
        for key, value in [("name", "../evil.asi"), ("name", "dinput8.dll"),
                           ("sha256", "1234"), ("url", "http://example/a")]:
            with self.subTest(key=key, value=value):
                m = copy.deepcopy(self.manifest)
                m["files"][0][key] = value
                with self.assertRaises(ValueError):
                    u.validate(m)
        m = copy.deepcopy(self.manifest)
        m["files"] *= 2
        with self.assertRaises(ValueError):
            u.validate(m)

    def test_https_redirect_downgrade_refused(self):
        with self.assertRaises(ValueError):
            u.SecureRedirect().redirect_request(None, None, 302, "", {}, "http://example/a")

    def test_second_swap_failure_restores_first(self):
        for name in ("Nioh3EngineFix.asi", "Nioh3Training.asi"):
            (self.root / name).write_bytes(b"old")
        self.manifest["files"].append({"name": "Nioh3Training.asi",
                                       "sha256": u.digest(self.payload), "url": "https://example/training"})
        self.fixture.write_text(json.dumps(self.manifest))
        replace = u.os.replace
        def fail_second(src, dst):
            if ".nioh3-update-" in str(src) and Path(dst).name == "Nioh3Training.asi":
                raise OSError("simulated locked file")
            return replace(src, dst)
        with patch.object(u.os, "replace", side_effect=fail_second):
            with self.assertRaises(OSError):
                self.install()
        for name in ("Nioh3EngineFix.asi", "Nioh3Training.asi"):
            self.assertEqual((self.root / name).read_bytes(), b"old")

    def test_tampered_backup_refused(self):
        (self.root / "Nioh3EngineFix.asi").write_bytes(b"old")
        result = self.install()
        (self.root / "nioh3-update-backups" / result["backup"] / "Nioh3EngineFix.asi").write_bytes(b"bad")
        with self.assertRaisesRegex(ValueError, "integrity"):
            u.rollback(self.root, result["backup"])
        self.assertEqual((self.root / "Nioh3EngineFix.asi").read_bytes(), self.payload)

    def test_interrupted_update_is_rolled_back_then_installed(self):
        # #287: a "prepared" journal used to make every later run refuse ("roll back ... first") for good.
        (self.root / "Nioh3EngineFix.asi").write_bytes(b"old")
        result = self.install()
        j = self.root / "nioh3-update-backups" / result["backup"] / "journal.json"
        journal = json.loads(j.read_text())
        journal["state"] = "prepared"
        u.write_json(j, journal)
        messages = []
        again = u.update(self.root, self.url, messages.append)
        self.assertEqual(json.loads(j.read_text())["state"], "rolled-back")
        self.assertTrue(any("interrupted update" in m for m in messages))
        self.assertEqual(again["changed"], 1)
        self.assertEqual((self.root / "Nioh3EngineFix.asi").read_bytes(), self.payload)

    def test_interrupted_update_that_cannot_roll_back_says_so(self):
        (self.root / "Nioh3EngineFix.asi").write_bytes(b"old")
        result = self.install()
        backup = self.root / "nioh3-update-backups" / result["backup"]
        journal = json.loads((backup / "journal.json").read_text())
        journal["state"] = "prepared"
        u.write_json(backup / "journal.json", journal)
        (backup / "Nioh3EngineFix.asi").write_bytes(b"tampered")
        with self.assertRaisesRegex(RuntimeError, "could not be rolled back"):
            self.install()

    def test_rollback_skips_locked_file_that_was_never_replaced(self):
        # #287 repro: the install stopped at a locked Nioh3ModForge.exe, and the rollback then failed on the same
        # still-original file, leaving the journal "prepared". A file already holding the backup bytes is skipped.
        for name in ("Nioh3EngineFix.asi", "Nioh3Training.asi"):
            (self.root / name).write_bytes(b"old")
        self.manifest["files"].append({"name": "Nioh3Training.asi",
                                       "sha256": u.digest(self.payload), "url": "https://example/training"})
        self.fixture.write_text(json.dumps(self.manifest))
        replace = u.os.replace
        def locked(src, dst):
            if Path(dst).name == "Nioh3Training.asi":
                raise PermissionError(5, "Access is denied")
            return replace(src, dst)
        with patch.object(u.os, "replace", side_effect=locked):
            with self.assertRaises(PermissionError):
                self.install()
        for name in ("Nioh3EngineFix.asi", "Nioh3Training.asi"):
            self.assertEqual((self.root / name).read_bytes(), b"old")
        states = [json.loads(j.read_text())["state"] for j in (self.root / "nioh3-update-backups").glob("*/journal.json")]
        self.assertEqual(states, ["rolled-back"])
        self.assertEqual(self.install()["changed"], 2)

    def test_main_writes_result_file_for_mod_forge(self):
        (self.root / "Nioh3.exe").write_bytes(b"MZ")
        (self.root / "Nioh3EngineFix.asi").write_bytes(b"MZ\0Nioh3EngineFix 1.2.2 (built Oct 27 2026)\0")
        with patch.object(u, "MANIFEST_URL", self.url), patch("sys.stdout"):
            self.assertEqual(u.main(["--game-dir", str(self.root), "--no-pause", "--no-count"]), 0)
        r = json.loads((self.root / u.RESULT_FILE).read_text())
        self.assertTrue(r["ok"])
        self.assertEqual((r["version"], r["changed"], r["from"]), ("1.2.3", 1, "1.2.2"))
        self.fixture.write_text("{not json")
        with patch.object(u, "MANIFEST_URL", self.url), patch("sys.stdout"), patch("sys.stderr"):
            self.assertEqual(u.main(["--game-dir", str(self.root), "--no-pause", "--no-count"]), 1)
        r = json.loads((self.root / u.RESULT_FILE).read_text())
        self.assertFalse(r["ok"])
        self.assertTrue(r["error"])

    def test_concurrent_updater_refused(self):
        with u.locked(self.root):
            with self.assertRaisesRegex(RuntimeError, "already running"):
                self.install()
            self.assertTrue((self.root / ".nioh3-updater.lock").exists())  # still the first one's

    def test_an_updater_that_was_killed_does_not_block_the_next(self):
        # its lock and its half download stay behind; found with the real exe, killed while it downloaded
        gone = subprocess.Popen([sys.executable, "-c", ""])
        gone.wait()
        (self.root / ".nioh3-updater.lock").write_text(str(gone.pid))
        (self.root / ".nioh3-update-abc").mkdir()
        (self.root / ".nioh3-update-abc" / "half").write_bytes(b"x")
        self.assertEqual(self.install()["changed"], 1)
        self.assertEqual([p.name for p in self.root.glob(".nioh3-update*")], [])

    def test_rollback_path_escape_refused(self):
        with self.assertRaises(ValueError):
            u.rollback(self.root, "../elsewhere")

    def test_website_shortcut_update_and_rollback(self):
        name = "Nioh3 Mod Website.url"
        self.payload = (Path(__file__).resolve().parents[2] / "release" / name).read_bytes()
        self.assertIn(b"URL=https://nioh3-mod-feedback.vercel.app/", self.payload)
        self.manifest["files"] = [{"name": name, "sha256": u.digest(self.payload),
                                   "url": "https://updates.example/Nioh3%20Mod%20Website.url"}]
        self.fixture.write_text(json.dumps(self.manifest))
        old = b"[InternetShortcut]\nURL=https://example.com/old\n"
        (self.root / name).write_bytes(old)
        result = self.install()
        self.assertEqual((self.root / name).read_bytes(), self.payload)
        u.rollback(self.root, result["backup"])
        self.assertEqual((self.root / name).read_bytes(), old)


class GameRunningLinuxTests(unittest.TestCase):
    def check(self, *cmdlines):
        with tempfile.TemporaryDirectory() as d:
            for pid, cmd in enumerate(cmdlines, 100):
                (Path(d) / str(pid)).mkdir()
                (Path(d) / str(pid) / "cmdline").write_bytes(b"\0".join(cmd) + b"\0")
            (Path(d) / "self").mkdir()
            return u.proc_game_running(Path(d))

    def test_other_programs_mentioning_nioh3_are_not_the_game(self):
        self.assertFalse(self.check([b"py", b"-m", b"uo_bridge", b"send", b"nioh3"],
                                    [b"vim", b"nioh3"],
                                    [b"dolphin", b"/home/u/.steam/steamapps/common/Nioh3"]))

    def test_proton_game_process_is_found(self):
        self.assertTrue(self.check([rb"Z:\home\u\steamapps\common\Nioh3\Nioh3.exe"]))
        self.assertTrue(self.check([b"/usr/bin/wine", b"/games/Nioh3/NIOH3.EXE"]))


class Layout2UpdateTests(unittest.TestCase):
    """Schema 2 manifests (rewrite layout 2): folder paths, layout-1 player files moved, old root .asi retired."""

    FILES = {"Nioh3Engine.asi": b"loader2", "Common/Core.dll": b"core2",
             "Performance/EngineFix/Nioh3EngineFix.dll": b"MZ\0Nioh3EngineFix 2.0.0 (built Dec 14 2026)\0",
             "Performance/EngineFix/Nioh3EngineFix.ini": b"ef defaults",
             "Mods/BossRush/Nioh3BossRush.dll": b"br2", "Mods/BossRush/Nioh3BossRush.ini": b"br defaults",
             "Mods/Tools/Bosses/Nioh3Bosses_catalog.tsv": b"bosses2"}

    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.root = Path(self.tmp.name)
        self.url = "https://updates.example/stable3.json"
        self.manifest = {"schema": 2, "version": "2.0.0", "news": "Layout 2",
                         "files": [{"name": n, "sha256": u.digest(d), "url": "https://updates.example/" + n}
                                   for n, d in self.FILES.items()]}
        patch.object(u, "fetch", side_effect=self.fetch).start()
        patch.object(u, "game_running", return_value=False).start()
        self.addCleanup(patch.stopall)
        self.layout1 = {"Nioh3EngineFix.asi": b"MZ\0Nioh3EngineFix 1.9.15 (built Dec 14 2026)\0",
                        "Nioh3EngineFix.ini": b"MY EF", "Nioh3BossRematch.asi": b"br1",
                        "Nioh3BossRematch.ini": b"MY BR", "Nioh3BossRematch_bosses.tsv": b"bosses1",
                        "Nioh3BossRematch_favorites.txt": b"my favs", "Nioh3Training.asi": b"tr1 (no module in manifest)"}
        for n, d in self.layout1.items():
            (self.root / n).write_bytes(d)

    def fetch(self, url, limit=u.MAX_FILE):
        if url == self.url:
            return json.dumps(self.manifest).encode()
        return self.FILES[url.removeprefix("https://updates.example/")]

    def tree(self):
        return {p.relative_to(self.root).as_posix(): p.read_bytes() for p in self.root.rglob("*")
                if p.is_file() and "nioh3-update-backups" not in p.parts and not p.name.startswith(".nioh3")}

    def test_layout1_to_layout2_moves_settings_and_retires_root_asi(self):
        result = u.update(self.root, self.url, progress=lambda *_: None)
        t = self.tree()
        self.assertEqual(t["Performance/EngineFix/Nioh3EngineFix.ini"], b"MY EF")
        self.assertEqual(t["Nioh3BossRematch.ini"], b"MY BR")  # Boss Match's old settings: Boss Rush takes them over when the game starts (match_carry.h)
        self.assertEqual(t["Mods/Tools/Bosses/Nioh3Bosses_catalog.tsv"], b"bosses2")
        self.assertFalse([n for n in t if n.startswith("Mods/BossRush/") and n.endswith((".txt", ".tsv"))])  # its old list and favorites: only in the backup
        for gone in ("Nioh3EngineFix.asi", "Nioh3EngineFix.ini", "Nioh3BossRematch.asi",
                     "Nioh3BossRematch_bosses.tsv", "Nioh3BossRematch_favorites.txt"):
            self.assertNotIn(gone, t)
        self.assertEqual(t["Nioh3Training.asi"], b"tr1 (no module in manifest)")
        self.assertEqual(u.installed_version(self.root), "2.0.0")
        self.assertEqual(result["from"], "1.9.15")
        # Rollback puts layout 1 back byte for byte and removes what the update added.
        u.rollback(self.root, result["backup"])
        self.assertEqual(self.tree(), self.layout1)

    FAVS = "Mods/Tools/Bosses/Nioh3Bosses_favorites.txt"
    OLD_FAVS = "Mods/BossRematch/Nioh3BossRematch_favorites.txt"

    def at(self, name):
        return u.Install(self.root).at(name)

    def with_bosses_tool(self, **old):
        self.FILES = dict(type(self).FILES, **{"Mods/Tools/Bosses/Nioh3Bosses.dll": b"MZ bosses"})
        self.manifest["files"].append({"name": "Mods/Tools/Bosses/Nioh3Bosses.dll", "sha256": u.digest(b"MZ bosses"), "url": "https://updates.example/Mods/Tools/Bosses/Nioh3Bosses.dll"})
        for name, data in old.items():
            p = self.at({"root": "Nioh3BossRematch_favorites.txt", "mod": self.OLD_FAVS, "new": self.FAVS}[name])
            p.parent.mkdir(parents=True, exist_ok=True)
            p.write_bytes(data)

    def test_old_favorites_become_the_one_list_once(self):
        for where in ("root", "mod"):
            with self.subTest(where):
                self.__dict__.pop("FILES", None)
                self.setUp()
                self.at("Nioh3BossRematch_favorites.txt").unlink(missing_ok=True)
                self.with_bosses_tool(**{where: b"B R1\r\nT E02\r\nT R1\r\nnot a line\r\n"})
                before = self.tree()
                first = u.update(self.root, self.url, progress=lambda *_: None)
                t = self.tree()
                self.assertEqual(self.at(self.FAVS).read_bytes(), b"R1\r\nE02\r\n")
                self.assertFalse([n for n in t if n.endswith("BossRematch_favorites.txt")])  # its bytes are in the backup:
                kept = list((u.Install(self.root).engine / "nioh3-update-backups" / first["backup"]).rglob("Nioh3BossRematch_favorites.txt"))
                self.assertEqual([p.read_bytes() for p in kept], [b"B R1\r\nT E02\r\nT R1\r\nnot a line\r\n"])
                # the player empties the list; a second update does not bring the old one back
                self.at(self.FAVS).write_bytes(b"")
                self.assertEqual(u.update(self.root, self.url, progress=lambda *_: None)["changed"], 0)
                self.assertEqual(self.at(self.FAVS).read_bytes(), b"")
                u.rollback(self.root, first["backup"])
                self.assertEqual(self.tree(), before)

    def test_favorites_of_the_new_list_are_never_overwritten(self):
        self.with_bosses_tool(root=b"B OLD1\r\n", mod=b"B OLD2\r\n", new=b"MINE\r\n")
        u.update(self.root, self.url, progress=lambda *_: None)
        t = self.tree()
        self.assertEqual(self.at(self.FAVS).read_bytes(), b"MINE\r\n")
        self.assertFalse([n for n in t if n.endswith("BossRematch_favorites.txt")])

    def test_no_old_favorites_make_no_new_list(self):
        self.at("Nioh3BossRematch_favorites.txt").unlink(missing_ok=True)
        self.with_bosses_tool()
        u.update(self.root, self.url, progress=lambda *_: None)
        self.assertFalse(self.at(self.FAVS).exists())

    def online(self, answer):
        """The whole program against a list that answers like this. -> exit code, what it said, its result file, the tree"""
        (self.root / "Nioh3.exe").write_bytes(b"MZ")
        out = io.StringIO()
        with patch.object(u, "fetch", side_effect=answer), contextlib.redirect_stdout(out), contextlib.redirect_stderr(out):
            code = u.main(["--game-dir", str(self.root), "--manifest", self.url, "--no-pause", "--no-count"])
        f = u.Install(self.root).engine / u.RESULT_FILE
        result = json.loads(f.read_bytes())
        f.unlink()
        return code, out.getvalue(), result, self.tree()

    def test_only_a_missing_list_is_no_failure(self):
        def http(code):
            return u.urllib.error.HTTPError(self.url, code, "made up", {}, None)
        whole = dict(self.layout1, **{"Nioh3.exe": b"MZ"})
        code, said, result, t = self.online([http(404)])
        self.assertEqual((code, t), (0, whole))
        self.assertIn("No update list is online yet. Nothing was changed.", said)
        self.assertNotIn("Ready", said)
        self.assertEqual((result["ok"], result["no_list"], result["message"], result["changed"]), (True, True, u.NO_LIST, 0))
        for answer in (http(500), http(403), OSError("no network"), b"<html>", b"{}"):
            with self.subTest(answer):
                code, said, result, t = self.online([answer])
                self.assertEqual((code, result["ok"], t), (1, False, whole))
                self.assertIn("Update stopped", said)
                self.assertNotIn("no_list", result)
        # a 404 on a file of the list, and a file with the wrong bytes: failures
        for second in (http(404), b"other bytes"):
            code, said, result, t = self.online([json.dumps(self.manifest).encode(), second])
            self.assertEqual((code, result["ok"], t), (1, False, whole))

    def test_a_mod_the_player_removed_stays_removed(self):
        # Mod Forge deletes the folder and writes [Mods] BossRush=0; the update must not bring it back
        u.update(self.root, self.url, progress=lambda *_: None)
        shutil.rmtree(self.at("Mods/BossRush/manifest.ini").parent)
        ini = self.at("Nioh3Engine.ini")
        said = []
        ini.write_text("\ufeff; BossRush=1\n[Mods]\nbossrush = 0 ; off\nEngineFix=0\n[Other]\nBossRush=1\n", encoding="utf-8")
        self.FILES = {**self.FILES, "Common/Core.dll": b"core3", "Performance/EngineFix/Nioh3EngineFix.dll": b"MZ\0Nioh3EngineFix 2.0.0 (built Dec 15 2026)\0"}
        for f in self.manifest["files"]:
            f["sha256"] = u.digest(self.FILES[f["name"]])
        self.assertEqual(u.update(self.root, self.url, said.append)["changed"], 2)  # EngineFix is only off: updated as ever
        self.assertFalse(self.at("Mods/BossRush/manifest.ini").parent.exists())
        self.assertIn("Left out, because you removed them: BossRush", said)
        # only missing, not switched off: a damaged install, put right
        ini.write_text("[Mods]\nBossRush=1\n")
        u.update(self.root, self.url, progress=lambda *_: None)
        self.assertEqual(self.at("Mods/BossRush/Nioh3BossRush.dll").read_bytes(), b"br2")

    def test_retired_darkrealm_module_is_backed_up_and_removed(self):
        # 2.0.28: Mods/DarkRealm/Nioh3DarkRealm.dll is retired (install_mod.RETIRED): backed up, removed, put back by rollback
        (self.root / "Mods/DarkRealm").mkdir(parents=True)
        (self.root / "Mods/DarkRealm/Nioh3DarkRealm.dll").write_bytes(b"dr old")
        before = self.tree()
        result = u.update(self.root, self.url, progress=lambda *_: None)
        self.assertNotIn("Mods/DarkRealm/Nioh3DarkRealm.dll", self.tree())
        u.rollback(self.root, result["backup"])
        self.assertEqual(self.tree(), before)

    def test_retired_boss_match_module_goes_and_its_settings_stay(self):
        # Boss Match is part of Boss Rush: its DLL must not load next to the new one; its files are for Boss Rush's first start (match_carry.h)
        old = {"Nioh3BossRematch.dll": b"MZ old", "manifest.ini": b"[Mod]", "Nioh3BossRematch.ini": b"MY SETTINGS", "Nioh3BossRematch_verified.tsv": b"mine"}
        (self.root / "Mods/BossRematch").mkdir(parents=True)
        for name, data in old.items():
            (self.root / "Mods/BossRematch" / name).write_bytes(data)
        before = self.tree()
        result = u.update(self.root, self.url, progress=lambda *_: None)
        t = self.tree()
        self.assertEqual({n for n in t if n.startswith("Mods/BossRematch/")}, {"Mods/BossRematch/Nioh3BossRematch.ini", "Mods/BossRematch/Nioh3BossRematch_verified.tsv"})
        self.assertEqual(t["Mods/BossRush/Nioh3BossRush.dll"], b"br2")
        u.rollback(self.root, result["backup"])
        self.assertEqual(self.tree(), before)

    def test_every_replaced_mod_goes_and_its_settings_stay(self):
        # ship.ini Replaces=: no old DLL loads next to the new mod; the settings are for its first start (n3engine/src/retired.h)
        for name, _ in u.layout.REPLACED:
            self.at(f"Mods/{name}/manifest.ini").parent.mkdir(parents=True)
            for f, data in ((f"Nioh3{name}.dll", b"MZ old"), ("manifest.ini", b"[Mod]"), (f"Nioh3{name}.ini", b"MY SETTINGS")):
                self.at(f"Mods/{name}/{f}").write_bytes(data)
        before = self.tree()
        result = u.update(self.root, self.url, progress=lambda *_: None)
        for name, _ in u.layout.REPLACED:
            left = [p.name for p in self.at(f"Mods/{name}/manifest.ini").parent.glob("*")]
            self.assertEqual(left, [f for f in [f"Nioh3{name}.ini"] if f"Mods/{name}/{f}" not in u.layout.RETIRED])
        u.rollback(self.root, result["backup"])
        self.assertEqual(self.tree(), before)

    def test_relocated_tool_folders_retire_the_old_copy(self):
        # 2.0.28: Tokoyami Watch and Player Log are hidden tools in Mods/Tools (install_mod.RELOCATED). Once the new copy is offered
        # or present, the old Mods/<Name> copy is backed up and removed (so the same DLL never loads twice); rollback puts it back.
        # Without a new copy the old one stays (no tool would be left).
        for rel, data in (("Mods/TokoyamiWatch/Nioh3TokoyamiWatch.dll", b"tk old"), ("Mods/TokoyamiWatch/manifest.ini", b"tk old mf"),
                          ("Mods/PlayerLog/Nioh3PlayerLog.dll", b"pl old"), ("Mods/PlayerLog/manifest.ini", b"pl old mf"),
                          ("Mods/Tools/TokoyamiWatch/Nioh3TokoyamiWatch.dll", b"tk tool"), ("Mods/Tools/TokoyamiWatch/manifest.ini", b"tk mf")):
            (self.root / rel).parent.mkdir(parents=True, exist_ok=True)
            (self.root / rel).write_bytes(data)
        self.assertEqual(set(u.layout.RELOCATED) >= {"Mods/TokoyamiWatch/Nioh3TokoyamiWatch.dll", "Mods/PlayerLog/Nioh3PlayerLog.dll"}, True)
        before = self.tree()
        result = u.update(self.root, self.url, progress=lambda *_: None)
        t = self.tree()
        self.assertNotIn("Mods/TokoyamiWatch/Nioh3TokoyamiWatch.dll", t)
        self.assertNotIn("Mods/TokoyamiWatch/manifest.ini", t)
        self.assertEqual(t["Mods/Tools/TokoyamiWatch/Nioh3TokoyamiWatch.dll"], b"tk tool")
        self.assertEqual(t["Mods/PlayerLog/Nioh3PlayerLog.dll"], b"pl old")  # no Mods/Tools/PlayerLog copy here: kept
        u.rollback(self.root, result["backup"])
        self.assertEqual(self.tree(), before)
        # the new Player Log tool arrives: its old module copy goes too
        moves, retires = u.legacy_moves(self.root, {"Mods/Tools/PlayerLog/Nioh3PlayerLog.dll", "Mods/Tools/PlayerLog/manifest.ini"})
        self.assertIn("Mods/PlayerLog/Nioh3PlayerLog.dll", retires)
        self.assertIn("Mods/PlayerLog/manifest.ini", retires)

    def test_failed_install_restores_layout1(self):
        original = u.os.replace
        def fail(src, dst):
            if Path(dst).as_posix().endswith("Mods/BossRush/Nioh3BossRush.ini"): raise OSError("disk full")
            return original(src, dst)
        with patch.object(u.os, "replace", fail), self.assertRaises(OSError):
            u.update(self.root, self.url, progress=lambda *_: None)
        self.assertEqual(self.tree(), self.layout1)

    def test_second_update_keeps_module_ini(self):
        u.update(self.root, self.url, progress=lambda *_: None)
        (self.root / "Mods/BossRush/Nioh3BossRush.ini").write_bytes(b"CHANGED IN GAME")
        (self.root / "Mods/DpsMeter").mkdir(parents=True, exist_ok=True)
        (self.root / "Mods/DpsMeter/manifest.ini").write_bytes(b"OLD MANIFEST")
        self.FILES = dict(self.FILES, **{
            "Mods/BossRush/Nioh3BossRush.dll": b"br3",
            "Mods/DpsMeter/manifest.ini": b"NEW MANIFEST",
        })
        self.manifest["files"] = [{"name": n, "sha256": u.digest(d), "url": "https://updates.example/" + n}
                                  for n, d in self.FILES.items()]
        u.update(self.root, self.url, progress=lambda *_: None)
        self.assertEqual((self.root / "Mods/BossRush/Nioh3BossRush.ini").read_bytes(), b"CHANGED IN GAME")
        self.assertEqual((self.root / "Mods/BossRush/Nioh3BossRush.dll").read_bytes(), b"br3")
        self.assertEqual((self.root / "Mods/DpsMeter/manifest.ini").read_bytes(), b"NEW MANIFEST")

    def test_shipped_ini_is_replaced_and_the_player_ini_stays(self):
        rel = "Mods/Training/Nioh3Training.ini"
        here = getattr(self, "mods", self.root / "Mods") / "Training/Nioh3Training.ini"
        self.assertFalse(u.layout.is_player_ini(rel + ".default"))
        for shipped in (b"[A]\nX=1\n", b"[A]\nX=2\n"):
            self.FILES = dict(self.FILES, **{rel: shipped, rel + ".default": shipped})
            self.manifest["files"] = [{"name": n, "sha256": u.digest(d), "url": "https://updates.example/" + n}
                                      for n, d in self.FILES.items()]
            u.update(self.root, self.url, progress=lambda *_: None)
            self.assertEqual(here.with_name(here.name + ".default").read_bytes(), shipped)
        self.assertEqual(here.read_bytes(), b"[A]\nX=1\n")

    def test_schema2_refuses_unknown_path_and_updater_self(self):
        for bad in ("Mods/Evil/x.dll", "../Nioh3.exe", "Nioh3Updater.exe", "Nioh3EngineFix.asi"):
            m = dict(self.manifest, files=[{"name": bad, "sha256": "0" * 64, "url": "https://updates.example/x"}])
            with self.assertRaisesRegex(ValueError, "Unapproved"):
                u.validate(m)
        with self.assertRaisesRegex(ValueError, "schema"):
            u.validate(dict(self.manifest, schema=3))

    def test_running_mod_forge_exe_is_renamed_aside_not_fatal(self):
        # #287: the updater runs while Mod Forge (Nioh3ModForge.exe in the game folder) is open. Windows refuses to
        # overwrite a running image but allows renaming it, so the old exe moves aside and the update completes.
        self.FILES = dict(self.FILES, **{"Nioh3ModForge.exe": b"MZ forge new"})
        self.manifest["files"] = [{"name": n, "sha256": u.digest(d), "url": "https://updates.example/" + n}
                                  for n, d in self.FILES.items()]
        forge = self.root / "Nioh3ModForge.exe"
        forge.write_bytes(b"MZ forge old")
        replace = u.os.replace
        def running(src, dst):  # the running image can be renamed (src) but not overwritten (dst)
            if Path(dst).name == forge.name and forge.is_file() and forge.read_bytes() == b"MZ forge old":
                raise PermissionError(5, "Access is denied")
            return replace(src, dst)
        with patch.object(u.os, "replace", side_effect=running):
            result = u.update(self.root, self.url, progress=lambda *_: None)
        self.assertEqual(forge.read_bytes(), b"MZ forge new")
        self.assertEqual(u.installed_version(self.root), "2.0.0")
        aside = list(self.root.glob(u.ASIDE_GLOB))
        self.assertEqual([a.read_bytes() for a in aside], [b"MZ forge old"])
        u.rollback(self.root, result["backup"])
        self.assertEqual(forge.read_bytes(), b"MZ forge old")
        u.update(self.root, self.url, progress=lambda *_: None)
        self.assertEqual(list(self.root.glob(u.ASIDE_GLOB)), [])  # cleaned once nothing runs from it

    def test_non_exe_permission_error_still_fails_and_restores(self):
        original = u.os.replace
        def denied(src, dst):
            if Path(dst).as_posix().endswith("Common/Core.dll"): raise PermissionError(5, "Access is denied")
            return original(src, dst)
        with patch.object(u.os, "replace", denied), self.assertRaises(PermissionError):
            u.update(self.root, self.url, progress=lambda *_: None)
        self.assertEqual(self.tree(), self.layout1)

    def test_schema1_still_refuses_folder_paths(self):
        m = dict(self.manifest, schema=1)
        with self.assertRaisesRegex(ValueError, "Unapproved"):
            u.validate(m)


class TidyLayoutTests(Layout2UpdateTests):
    """The same schema 2 manifests on a Nioh3Engine/ install, the Mods folder inside it and elsewhere."""

    def setUp(self):
        super().setUp()
        for p in list(self.root.iterdir()):
            p.unlink()
        self.eng = self.root / "Nioh3Engine"
        self.mods = self.eng / "Mods"
        self.layout1 = {"Nioh3.exe": b"game", "dinput8.dll": b"ual", "Nioh3Engine.asi": b"loader1", "Nioh3Engine/Common/Core.dll": b"core1",
                        "Nioh3Engine/Nioh3Engine.ini": b"[Paths]\r\n",
                        "Nioh3Engine/Performance/EngineFix/Nioh3EngineFix.dll": b"MZ\0Nioh3EngineFix 1.9.15 (built Dec 14 2026)\0",
                        "Nioh3Engine/Performance/EngineFix/Nioh3EngineFix.ini": b"MY EF", "Nioh3Engine/Mods/BossRush/Nioh3BossRush.dll": b"br1"}
        for n, d in self.layout1.items():
            (self.root / n).parent.mkdir(parents=True, exist_ok=True)
            (self.root / n).write_bytes(d)

    def check_update(self, result):
        self.assertEqual((self.root / "Nioh3Engine.asi").read_bytes(), b"loader2")
        self.assertEqual((self.eng / "Common/Core.dll").read_bytes(), b"core2")
        self.assertEqual((self.eng / "Performance/EngineFix/Nioh3EngineFix.ini").read_bytes(), b"MY EF")
        self.assertEqual((self.mods / "BossRush/Nioh3BossRush.dll").read_bytes(), b"br2")
        self.assertEqual(sorted(p.name for p in self.root.iterdir()), ["Nioh3.exe", "Nioh3Engine", "Nioh3Engine.asi", "dinput8.dll"])
        self.assertTrue((self.eng / "nioh3-update-backups" / result["backup"]).is_dir())
        self.assertEqual((result["from"], u.installed_version(self.root)), ("1.9.15", "2.0.0"))

    def test_update_and_rollback(self):
        result = u.update(self.root, self.url, progress=lambda *_: None)
        self.check_update(result)
        u.write_result(self.root, result)
        self.assertTrue((self.eng / u.RESULT_FILE).is_file())
        (self.eng / u.RESULT_FILE).unlink()
        u.rollback(self.root, result["backup"])
        self.assertEqual(self.tree(), self.layout1)

    def test_mods_folder_elsewhere(self):
        import tempfile as t
        d = t.TemporaryDirectory()
        self.addCleanup(d.cleanup)
        old, self.mods = self.mods, Path(d.name).resolve() / "Mods 100%"
        old.rename(self.mods)
        (self.eng / "Nioh3Engine.ini").write_text(u.engine_layout.engine_ini_text("", self.mods), encoding="ascii")
        result = u.update(self.root, self.url, progress=lambda *_: None)
        self.check_update(result)
        self.assertFalse(old.exists())
        u.rollback(self.root, result["backup"])
        self.assertEqual((self.mods / "BossRush/Nioh3BossRush.dll").read_bytes(), b"br1")
        self.assertFalse((self.mods / "BossRush/Nioh3BossRush.ini").exists())
        self.mods.rename(self.mods.with_name("gone"))
        with self.assertRaisesRegex(RuntimeError, "is not there"):
            u.update(self.root, self.url, progress=lambda *_: None)

    def test_the_mod_folder_is_accepted_as_the_game_folder(self):
        self.assertEqual(u.choose_game(self.eng), self.root.resolve())
        with patch.object(u.sys, "frozen", True, create=True), patch.object(u.sys, "executable", str(self.eng / "Nioh3Updater.exe")):
            self.assertEqual(u.choose_game(), self.root.resolve())

    # about the classic folder only
    test_layout1_to_layout2_moves_settings_and_retires_root_asi = None
    test_retired_darkrealm_module_is_backed_up_and_removed = None
    test_retired_boss_match_module_goes_and_its_settings_stay = None
    test_relocated_tool_folders_retire_the_old_copy = None
    test_second_update_keeps_module_ini = None
    test_running_mod_forge_exe_is_renamed_aside_not_fatal = None


if __name__ == "__main__":
    unittest.main()
