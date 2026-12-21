import importlib.util
import json
from pathlib import Path
import tempfile
import unittest
import zipfile
from types import SimpleNamespace
from unittest.mock import patch

spec = importlib.util.spec_from_file_location("install_mod", Path(__file__).resolve().parents[1] / "install_mod.py")
m = importlib.util.module_from_spec(spec)
spec.loader.exec_module(m)


EF_DLL = "Performance/EngineFix/Nioh3EngineFix.dll"
EF_INI = "Performance/EngineFix/Nioh3EngineFix.ini"


class InstallTests(unittest.TestCase):
    def put(self, rel, data, root=None):
        p = (root or self.package) / rel
        p.parent.mkdir(parents=True, exist_ok=True)
        p.write_bytes(data)
        return p

    def sums(self):
        (self.package / "SHA256SUMS.txt").write_text(
            "\n".join(m.sha(self.package / n) + "  " + n for n in m.FILES if (self.package / n).exists()))

    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.root = Path(self.temp.name)
        self.package, self.game, self.saves, self.backups = [self.root / n for n in ("package", "game", "saves", "backups")]
        for p in (self.package, self.game, self.saves): p.mkdir()
        (self.game / "Nioh3.exe").write_bytes(b"fixture only")
        (self.saves / "account").mkdir()
        (self.saves / "account/SAVEDATA.BIN").write_bytes(b"CURRENT SAVE")
        for name, data in {"dinput8.dll": b"new loader", "Nioh3Engine.asi": b"new engine", "Common/Core.dll": b"new core",
                           EF_DLL: b"new asi", EF_INI: b"default settings"}.items():
            self.put(name, data)
        self.sums()
        (self.game / "dinput8.dll").write_bytes(b"old loader")

    def run_install(self, **kw):
        return m.install(self.package, self.game, self.saves, self.backups, running=kw.get("running", lambda: False))

    def receipt(self):
        return json.loads(next(self.backups.glob("*/receipt.json")).read_text())

    def test_success_and_update_keep_ini_new_backup(self):
        # Layout-1 player ini in the game root is MOVED into the module folder (regression #197332), not copied.
        (self.game / "Nioh3EngineFix.ini").write_bytes(b"USER SETTINGS")
        first = self.run_install()
        self.assertEqual((first / "saves/account/SAVEDATA.BIN").read_bytes(), b"CURRENT SAVE")
        self.assertEqual((self.game / EF_INI).read_bytes(), b"USER SETTINGS")
        self.assertFalse((self.game / "Nioh3EngineFix.ini").exists())
        self.assertEqual((first / "mods-before/Nioh3EngineFix.ini").read_bytes(), b"USER SETTINGS")
        (self.saves / "account/SAVEDATA.BIN").write_bytes(b"NEWER SAVE")
        second = self.run_install()
        self.assertNotEqual(first, second)
        self.assertEqual((second / "saves/account/SAVEDATA.BIN").read_bytes(), b"NEWER SAVE")
        self.assertEqual((first / "saves/account/SAVEDATA.BIN").read_bytes(), b"CURRENT SAVE")
        self.assertEqual((self.game / EF_INI).read_bytes(), b"USER SETTINGS")
        self.assertFalse((self.game / ".nioh3-mod-install.lock").exists())

    def test_kassent_loader_kept_and_second_asi_loader_parked(self):
        # Linux report: kassent's plugin loader was dinput8.dll, an older Mod Forge put the Skill Mod's UAL in as
        # winmm.dll; installing our UAL dinput8.dll then left two ASI loaders. Keep kassent's as dinput8Proxy.asi and
        # park winmm.dll (reversible).
        ual = b"MZ Ultimate-ASI-Loader v9"
        self.put("dinput8.dll", ual)
        self.sums()
        kassent = b"MZ kassent loader nioh3_plugin_initialize"
        (self.game / "dinput8.dll").write_bytes(kassent)
        (self.game / "winmm.dll").write_bytes(b"MZ Ultimate-ASI-Loader v8")
        (self.game / "version.dll").write_bytes(b"MZ some other proxy")
        self.run_install()
        self.assertEqual((self.game / "dinput8.dll").read_bytes(), ual)
        self.assertEqual((self.game / "dinput8Proxy.asi").read_bytes(), kassent)
        self.assertFalse((self.game / "winmm.dll").exists())
        self.assertEqual((self.game / "winmm.dll.shrine-off").read_bytes(), b"MZ Ultimate-ASI-Loader v8")
        self.assertEqual((self.game / "version.dll").read_bytes(), b"MZ some other proxy")
        self.assertEqual(self.receipt()["parked_loaders"], ["winmm.dll"])

    def test_combined_package_installs_action_records_and_keeps_training_ini(self):
        tr = "Mods/Training/"
        for name in (tr + "Nioh3Training.dll", tr + "Nioh3Training_action_records.tsv", tr + "Nioh3Training.ini",
                     "Nioh3 Mod Website.url", "SaveSlots-after-exit.pyz"):
            self.put(name, b"combined payload")
        self.sums()
        (self.game / "Nioh3Training.ini").write_bytes(b"USER TRAINING SETTINGS")
        (self.game / "Nioh3Training.asi").write_bytes(b"layout 1 training")
        (self.game / "Nioh3Training_action_records.tsv").write_bytes(b"old records")
        backup = self.run_install()
        self.assertEqual((self.game / tr / "Nioh3Training_action_records.tsv").read_bytes(), b"combined payload")
        self.assertEqual((self.game / tr / "Nioh3Training.ini").read_bytes(), b"USER TRAINING SETTINGS")
        for gone in ("Nioh3Training.ini", "Nioh3Training.asi", "Nioh3Training_action_records.tsv"):
            self.assertFalse((self.game / gone).exists(), gone)
        self.assertEqual((backup / "mods-before/Nioh3Training.asi").read_bytes(), b"layout 1 training")

    def test_old_asi_in_asi_loader_subfolders_is_retired(self):
        # report #274: a 1.9.29 Nioh3EngineFix.asi in update\ kept loading after the 2.0 update (loader skipped the module)
        self.put("Mods/Training/Nioh3Training.dll", b"tr")
        self.sums()
        for sub in ("update", "scripts", "plugins"):
            self.put(sub + "/Nioh3Training.asi", b"old " + sub.encode(), root=self.game)
        (self.game / "update/unrelated.asi").write_bytes(b"someone else's mod")
        backup = self.run_install()
        for sub in ("update", "scripts", "plugins"):
            self.assertFalse((self.game / sub / "Nioh3Training.asi").exists(), sub)
            self.assertEqual((backup / "mods-before" / sub / "Nioh3Training.asi").read_bytes(), b"old " + sub.encode())
        self.assertEqual((self.game / "update/unrelated.asi").read_bytes(), b"someone else's mod")

    def test_duplicate_loader_in_asi_loader_subfolders_is_retired(self):
        # report #303: Nioh3Engine.asi in the game folder AND in scripts\ + update\ (3 copies mapped in one process)
        for sub in ("update", "scripts", "plugins"):
            self.put(sub + "/Nioh3Engine.asi", b"dupe " + sub.encode(), root=self.game)
        (self.game / "scripts/other.asi").write_bytes(b"someone else's mod")
        backup = self.run_install()
        self.assertEqual((self.game / "Nioh3Engine.asi").read_bytes(), b"new engine")
        for sub in ("update", "scripts", "plugins"):
            self.assertFalse((self.game / sub / "Nioh3Engine.asi").exists(), sub)
            self.assertEqual((backup / "mods-before" / sub / "Nioh3Engine.asi").read_bytes(), b"dupe " + sub.encode())
        self.assertEqual((self.game / "scripts/other.asi").read_bytes(), b"someone else's mod")

    def test_tokoyami_moves_to_tools_and_old_folder_is_retired(self):
        # 2.0.28: Tokoyami Watch is a hidden tool (Mods/Tools/TokoyamiWatch); the old Mods/TokoyamiWatch copy goes to the backup
        self.put("Mods/Tools/TokoyamiWatch/Nioh3TokoyamiWatch.dll", b"tk tool")
        self.put("Mods/Tools/TokoyamiWatch/manifest.ini", b"[Mod]\nName=TokoyamiWatch\nTool=1\n")
        self.sums()
        self.put("Mods/TokoyamiWatch/Nioh3TokoyamiWatch.dll", b"tk old", root=self.game)
        self.put("Mods/TokoyamiWatch/manifest.ini", b"old manifest", root=self.game)
        backup = self.run_install()
        self.assertEqual((self.game / "Mods/Tools/TokoyamiWatch/Nioh3TokoyamiWatch.dll").read_bytes(), b"tk tool")
        self.assertFalse((self.game / "Mods/TokoyamiWatch/Nioh3TokoyamiWatch.dll").exists())
        self.assertFalse((self.game / "Mods/TokoyamiWatch/manifest.ini").exists())
        self.assertEqual((backup / "mods-before/Mods/TokoyamiWatch/Nioh3TokoyamiWatch.dll").read_bytes(), b"tk old")

    def test_playerlog_moves_to_tools_and_old_folder_is_retired(self):
        # 2.0.28 (user): the Player Log is always-on logging, a hidden tool (Mods/Tools/PlayerLog); the old Mods/PlayerLog copy goes
        # to the backup. A leftover Nioh3PlayerLog.ini / .log in the old folder is the player's file and stays.
        self.put("Mods/Tools/PlayerLog/Nioh3PlayerLog.dll", b"pl tool")
        self.put("Mods/Tools/PlayerLog/manifest.ini", b"[Mod]\nName=PlayerLog\nTool=1\n")
        self.sums()
        self.put("Mods/PlayerLog/Nioh3PlayerLog.dll", b"pl old", root=self.game)
        self.put("Mods/PlayerLog/manifest.ini", b"old manifest", root=self.game)
        self.put("Mods/PlayerLog/Nioh3PlayerLog.ini", b"[Record]\nPlayerLog=0\n", root=self.game)
        backup = self.run_install()
        self.assertEqual((self.game / "Mods/Tools/PlayerLog/Nioh3PlayerLog.dll").read_bytes(), b"pl tool")
        self.assertFalse((self.game / "Mods/PlayerLog/Nioh3PlayerLog.dll").exists())
        self.assertFalse((self.game / "Mods/PlayerLog/manifest.ini").exists())
        self.assertTrue((self.game / "Mods/PlayerLog/Nioh3PlayerLog.ini").exists())
        self.assertEqual((backup / "mods-before/Mods/PlayerLog/Nioh3PlayerLog.dll").read_bytes(), b"pl old")

    def test_retired_darkrealm_module_goes_to_backup(self):
        # 2.0.28: Nioh3DarkRealm.dll is retired (no new location): every old copy is backed up and removed whenever present
        old = {"Mods/DarkRealm/Nioh3DarkRealm.dll": b"dr old", "Mods/DarkRealm/manifest.ini": b"old manifest",
               "Nioh3DarkRealm.asi": b"dr root asi", "update/Nioh3DarkRealm.asi": b"dr update asi"}
        for rel, data in old.items():
            self.put(rel, data, root=self.game)
        self.assertNotIn("DarkRealm", dict(m.MODULES))
        self.assertTrue(all(rel not in m.FILES for rel in m.RETIRED))  # never shipped again
        backup = self.run_install()
        for rel, data in old.items():
            self.assertFalse((self.game / rel).exists(), rel)
            self.assertEqual((backup / "mods-before" / rel).read_bytes(), data)
        removed = [op["path"] for op in self.receipt()["ops"] if op["after"] is None]
        self.assertEqual(len(removed), len(set(removed)))
        self.assertEqual(self.receipt()["status"], "installed")

    def test_update_replaces_all_five_name_lists_and_keeps_ini(self):
        br, tr = "Mods/BossRematch/", "Mods/Training/"
        lists = (br + "Nioh3BossRematch_bosses.tsv", tr + "Nioh3Training_actionsets.tsv",
                 tr + "Nioh3Training_action_records.tsv", tr + "Nioh3Training_arenas.tsv", tr + "Nioh3Training_bgm.tsv")
        self.put(br + "Nioh3BossRematch.dll", b"br"); self.put(tr + "Nioh3Training.dll", b"tr")
        for name in lists + (tr + "Nioh3Training.ini", br + "Nioh3BossRematch.ini"):
            self.put(name, b"new " + name.encode())
            self.put(name, b"old " + name.encode(), root=self.game)
        self.sums()
        self.run_install()
        for name in lists:
            self.assertEqual((self.game / name).read_bytes(), b"new " + name.encode())
        self.assertEqual((self.game / tr / "Nioh3Training.ini").read_bytes(), b"old " + (tr + "Nioh3Training.ini").encode())
        self.assertEqual((self.game / br / "Nioh3BossRematch.ini").read_bytes(), b"old " + (br + "Nioh3BossRematch.ini").encode())
        self.assertEqual((self.saves/"account/SAVEDATA.BIN").read_bytes(),b"CURRENT SAVE")

    def test_layout1_upgrade_moves_every_player_file_and_retires_root_asi(self):
        br, cam = "Mods/BossRematch/", "Mods/CamKi/"
        self.put(br + "Nioh3BossRematch.dll", b"br"); self.put(br + "Nioh3BossRematch.ini", b"br defaults")
        self.put(cam + "Nioh3CamKiProbe.dll", b"cam"); self.put(cam + "Nioh3CamKiProbe.ini", b"cam defaults")
        tr = "Mods/Training/"
        self.put(tr + "Nioh3Training.dll", b"tr")
        self.sums()
        old = {"Nioh3Training_learned.ini": b"MY LEARNED", "Nioh3EngineFix.asi": b"ef1", "Nioh3BossRematch.asi": b"br1", "Nioh3CamKiProbe.asi": b"cam1",
               "Nioh3CamKiProbe.dll": b"cam root dll", "Nioh3BossRematch.ini": b"MY BR", "Nioh3CamKiProbe.ini": b"MY CAM",
               "Nioh3BossRematch_favorites.txt": b"fav", "Nioh3BossRematch_arenas.tsv": b"captures"}
        for name, data in old.items():
            (self.game / name).write_bytes(data)
        (self.game / "Nioh3SoulCores.asi").write_bytes(b"standalone, no module in this package")
        backup = self.run_install()
        for name, data in old.items():
            self.assertFalse((self.game / name).exists(), name)
            self.assertEqual((backup / "mods-before" / name).read_bytes(), data)
        self.assertEqual((self.game / br / "Nioh3BossRematch.ini").read_bytes(), b"MY BR")
        self.assertEqual((self.game / cam / "Nioh3CamKiProbe.ini").read_bytes(), b"MY CAM")
        self.assertEqual((self.game / br / "Nioh3BossRematch_favorites.txt").read_bytes(), b"fav")
        self.assertEqual((self.game / br / "Nioh3BossRematch_arenas.tsv").read_bytes(), b"captures")
        self.assertEqual((self.game / tr / "Nioh3Training_learned.ini").read_bytes(), b"MY LEARNED")  # regression #197372
        self.assertEqual((self.game / "Nioh3SoulCores.asi").read_bytes(), b"standalone, no module in this package")
        self.assertEqual(self.receipt()["status"], "installed")

    def test_module_ini_wins_and_root_copy_goes_to_backup(self):
        self.put(EF_INI, b"LAYOUT 2 SETTINGS", root=self.game)
        (self.game / "Nioh3EngineFix.ini").write_bytes(b"stale root")
        backup = self.run_install()
        self.assertEqual((self.game / EF_INI).read_bytes(), b"LAYOUT 2 SETTINGS")
        self.assertFalse((self.game / "Nioh3EngineFix.ini").exists())
        self.assertEqual((backup / "mods-before/Nioh3EngineFix.ini").read_bytes(), b"stale root")

    def test_failed_install_puts_moved_ini_back_in_root(self):
        (self.game / "Nioh3EngineFix.ini").write_bytes(b"USER SETTINGS")
        (self.game / "Nioh3EngineFix.asi").write_bytes(b"ef1")
        original = m.os.replace
        def fail(src, dst):
            if Path(dst).name == "Nioh3EngineFix.dll": raise OSError("activation failed")
            return original(src, dst)
        with patch.object(m.os, "replace", fail), self.assertRaises(OSError): self.run_install()
        self.assertEqual((self.game / "Nioh3EngineFix.ini").read_bytes(), b"USER SETTINGS")
        self.assertEqual((self.game / "Nioh3EngineFix.asi").read_bytes(), b"ef1")
        self.assertFalse((self.game / EF_INI).exists())
        self.assertEqual((self.game / "dinput8.dll").read_bytes(), b"old loader")
        self.assertEqual(self.receipt()["status"], "failed")

    def test_root_data_kept_when_module_folder_gets_none(self):
        self.put("Mods/BossRematch/Nioh3BossRematch.dll", b"br"); self.sums()
        (self.game / "Nioh3BossRematch_bosses.tsv").write_bytes(b"root catalog still read via DataPath")
        self.run_install()
        self.assertTrue((self.game / "Nioh3BossRematch_bosses.tsv").exists())

    def test_package_without_loader_refused(self):
        (self.package / "Common/Core.dll").unlink(); self.sums()
        with self.assertRaisesRegex(RuntimeError, "loader"):
            self.run_install()
        self.assertFalse(self.backups.exists())

    def test_modules_match_loader_modlist(self):
        import re
        src = (Path(__file__).resolve().parents[2] / "mod/shared/n3modlist.h").read_text(encoding="utf-8")
        kmods = [(n, r.replace("\\\\", "/")) for n, r in re.findall(r'\{L"(\w+)", L"([^"]+)"\}', src)]
        self.assertEqual(len(kmods), 20)  # +BossRush (2.0.28); TokoyamiWatch and PlayerLog moved to install_mod.TOOLS; DarkRealm retired (install_mod.RETIRED)
        self.assertEqual(kmods, [x for x in m.MODULES if not x[1].startswith("Mods/Tools/")])  # hidden tools: the tool loader, not kMods[]

    def test_manifest_ini_is_replaced_on_update_unlike_player_ini(self):
        sm = "Mods/StyleMeter/"
        self.put(sm + "Nioh3StyleMeter.dll", b"sm")
        self.put(sm + "manifest.ini", b"manifest v2")
        self.sums()
        self.put(sm + "manifest.ini", b"manifest v1", root=self.game)
        self.put(EF_INI, b"MY SETTINGS", root=self.game)
        self.run_install()
        self.assertEqual((self.game / sm / "manifest.ini").read_bytes(), b"manifest v2")
        self.assertEqual((self.game / EF_INI).read_bytes(), b"MY SETTINGS")
        self.assertNotIn("manifest.ini", m.LEGACY)

    def test_running_game_refused_before_backup(self):
        with self.assertRaisesRegex(RuntimeError, "Close Nioh"):
            self.run_install(running=lambda: True)
        self.assertFalse(self.backups.exists())

    def test_bad_checksum_no_mutation(self):
        (self.package / EF_DLL).write_bytes(b"bad")
        with self.assertRaisesRegex(RuntimeError, "checksum"):
            self.run_install()
        self.assertEqual((self.game / "dinput8.dll").read_bytes(), b"old loader")
        self.assertFalse(self.backups.exists())

    def test_missing_and_empty_save_root_refused(self):
        (self.saves / "account/SAVEDATA.BIN").unlink()
        with self.assertRaisesRegex(RuntimeError, "empty"):
            self.run_install()
        self.assertEqual(self.receipt()["status"], "failed")
        self.assertEqual((self.game / "dinput8.dll").read_bytes(), b"old loader")

    def test_partial_save_copy_preserved_never_activated(self):
        original = m.exclusive_copy
        def fail(src, dst):
            original(src, dst)
            if "saves" in dst.parts: raise OSError("simulated full disk")
        with patch.object(m, "exclusive_copy", fail), self.assertRaises(OSError): self.run_install()
        self.assertEqual((self.game / "dinput8.dll").read_bytes(), b"old loader")
        self.assertEqual(next(self.backups.glob("*/saves/account/SAVEDATA.BIN")).read_bytes(), b"CURRENT SAVE")
        self.assertEqual(self.receipt()["installed"], [])

    def test_save_change_mid_copy_refused(self):
        original = m.exclusive_copy
        def change(src, dst):
            original(src, dst)
            if src.parent.name == "account": src.write_bytes(b"CONCURRENT SAVE")
        with patch.object(m, "exclusive_copy", change), self.assertRaisesRegex(RuntimeError, "changed"):
            self.run_install()
        self.assertEqual((self.saves / "account/SAVEDATA.BIN").read_bytes(), b"CONCURRENT SAVE")
        self.assertEqual((self.game / "dinput8.dll").read_bytes(), b"old loader")

    def test_game_starts_after_backup_no_activation(self):
        calls = iter([False, True])
        with self.assertRaisesRegex(RuntimeError, "Game started"):
            self.run_install(running=lambda: next(calls))
        self.assertEqual((self.game / "dinput8.dll").read_bytes(), b"old loader")
        self.assertIn("saves", self.receipt())

    def test_partial_install_rolls_back_mods_not_saves(self):
        original = m.os.replace
        def fail(src, dst):
            if Path(dst).name == "Nioh3EngineFix.dll": raise OSError("activation failed")
            return original(src, dst)
        with patch.object(m.os, "replace", fail), self.assertRaises(OSError): self.run_install()
        self.assertEqual((self.game / "dinput8.dll").read_bytes(), b"old loader")
        self.assertFalse((self.game / EF_DLL).exists())
        self.assertEqual((self.saves / "account/SAVEDATA.BIN").read_bytes(), b"CURRENT SAVE")
        self.assertEqual(self.receipt()["rollback"], [{"file": f, "status": "restored"} for f in ("Common/Core.dll", "Nioh3Engine.asi", "dinput8.dll")])
        self.assertFalse((self.game / "Nioh3Engine.asi").exists())

    def test_external_change_is_not_overwritten_by_rollback(self):
        original = m.os.replace
        def fail(src, dst):
            if Path(dst).name == "Nioh3EngineFix.dll":
                (self.game / "dinput8.dll").write_bytes(b"SOMEONE ELSE")
                raise OSError("activation failed")
            return original(src, dst)
        with patch.object(m.os, "replace", fail), self.assertRaises(OSError): self.run_install()
        self.assertEqual((self.game / "dinput8.dll").read_bytes(), b"SOMEONE ELSE")
        self.assertEqual(self.receipt()["status"], "failed_needs_review")
        self.assertTrue((self.game / ".nioh3-mod-install.lock").exists())

    def test_lock_busy_preserves_other_owner_lock(self):
        lock = self.game / ".nioh3-mod-install.lock"
        lock.write_text("other owner")
        with self.assertRaises(FileExistsError): self.run_install()
        self.assertEqual(lock.read_text(), "other owner")

    def test_backup_overlap_refused(self):
        self.backups = self.saves / "backup"
        with self.assertRaisesRegex(RuntimeError, "overlap"): self.run_install()
        self.assertFalse(self.backups.exists())

    def test_journal_failure_before_activation_no_mod_change(self):
        original = m.write_receipt
        def fail(path, data):
            if data["status"] == "backup_verified": raise OSError("journal failed")
            original(path, data)
        with patch.object(m, "write_receipt", fail), self.assertRaises(OSError): self.run_install()
        self.assertEqual((self.game / "dinput8.dll").read_bytes(), b"old loader")

    def test_payload_copy_corruption_does_not_activate(self):
        original = m.exclusive_copy
        def corrupt(src, dst):
            original(src, dst)
            if dst.parent.resolve() == self.game.resolve(): dst.write_bytes(b"CORRUPT")
        with patch.object(m, "exclusive_copy", corrupt), self.assertRaisesRegex(RuntimeError, "payload changed"):
            self.run_install()
        self.assertEqual((self.game / "dinput8.dll").read_bytes(), b"old loader")

    def test_target_changed_during_staging_retains_lock(self):
        original = m.exclusive_copy
        def change(src, dst):
            original(src, dst)
            if dst.parent.resolve() == self.game.resolve():
                (self.game / "dinput8.dll").write_bytes(b"EXTERNAL UPDATE")
        with patch.object(m, "exclusive_copy", change), self.assertRaisesRegex(RuntimeError, "target changed"):
            self.run_install()
        self.assertEqual((self.game / "dinput8.dll").read_bytes(), b"EXTERNAL UPDATE")
        self.assertTrue((self.game / ".nioh3-mod-install.lock").exists())

    def test_game_starts_after_first_replace_no_later_install_or_live_rollback(self):
        def starts_after_first():
            return (self.game / "dinput8.dll").read_bytes() == b"new loader"
        with self.assertRaisesRegex(RuntimeError, "Game started"):
            self.run_install(running=starts_after_first)
        self.assertFalse((self.game / EF_DLL).exists())
        self.assertEqual((self.game / "dinput8.dll").read_bytes(), b"new loader")
        self.assertEqual(self.receipt()["status"], "failed_needs_review")
        self.assertTrue((self.game / ".nioh3-mod-install.lock").exists())

    def test_failed_final_journal_keeps_lock_even_after_successful_rollback(self):
        original = m.write_receipt
        def fail_final(path, data):
            if data["status"] in ("installed", "failed"): raise OSError("journal unavailable")
            original(path, data)
        with patch.object(m, "write_receipt", fail_final), self.assertRaises(OSError):
            self.run_install()
        self.assertEqual((self.game / "dinput8.dll").read_bytes(), b"old loader")
        self.assertTrue((self.game / ".nioh3-mod-install.lock").exists())

    def test_rollback_target_changed_during_copy_not_overwritten(self):
        original_copy, original_replace = m.exclusive_copy, m.os.replace
        def copy(src, dst):
            original_copy(src, dst)
            if src.parent.name == "mods-before":
                (self.game / "dinput8.dll").write_bytes(b"EXTERNAL DURING ROLLBACK")
        def fail(src, dst):
            if Path(dst).name == "Nioh3EngineFix.dll": raise OSError("activation failure")
            original_replace(src, dst)
        with patch.object(m, "exclusive_copy", copy), patch.object(m.os, "replace", fail), self.assertRaises(OSError):
            self.run_install()
        self.assertEqual((self.game / "dinput8.dll").read_bytes(), b"EXTERNAL DURING ROLLBACK")
        self.assertTrue((self.game / ".nioh3-mod-install.lock").exists())

    def test_package_save_overlap_refused(self):
        self.saves = self.package
        with self.assertRaisesRegex(RuntimeError, "overlap"): self.run_install()

    def test_unreadable_nested_save_directory_never_counts_as_complete(self):
        original_scandir = m.os.scandir
        blocked = (self.saves / "account").resolve()
        def unreadable(path):
            if Path(path).resolve() == blocked:
                raise PermissionError("injected unreadable nested save directory")
            return original_scandir(path)
        with patch.object(m.os, "scandir", unreadable), self.assertRaises(PermissionError):
            self.run_install()
        self.assertEqual((self.game / "dinput8.dll").read_bytes(), b"old loader")
        self.assertFalse((self.game / EF_DLL).exists())
        receipt = self.receipt()
        self.assertEqual(receipt["status"], "failed")
        self.assertEqual(receipt["installed"], [])
        self.assertIn("unreadable nested save directory", receipt["error"])
        self.assertTrue(next(self.backups.iterdir()).is_dir())

    def test_packaging_contains_guarded_entry_points_and_checksums(self):
        package_spec = importlib.util.spec_from_file_location("package", Path(__file__).resolve().parents[1] / "package.py")
        pack = importlib.util.module_from_spec(package_spec)
        package_spec.loader.exec_module(pack)
        rel, mod = self.root / "release", self.root / "mod"
        (rel / "profiles").mkdir(parents=True)
        (mod / "bin").mkdir(parents=True)
        (mod / "bin/Nioh3EngineFix.asi").write_bytes(b"Nioh3EngineFix 1.2.3 ini keys set to -1 (auto)")
        (mod / "bin/README.md").write_text("fixture")
        (rel / "profiles/Nioh3EngineFix.all.ini").write_text("fixture")
        (rel / "profiles.json").write_text(json.dumps({"all": {"title": "fixture", "overrides": []}}))
        for name in ("install_mod.py", "Install-Mod.cmd", "install-mod.sh"):
            (rel / name).write_bytes((Path(__file__).resolve().parents[1] / name).read_bytes())
        (rel / "USER_GUIDE.md").write_text("fixture")
        with patch.object(pack, "REL", rel), patch.object(pack, "MOD", mod), \
             patch.object(pack, "LOADER", [self.package / "dinput8.dll"]), \
             patch.object(pack.subprocess, "run", return_value=SimpleNamespace(returncode=0, stdout="fixture gate", stderr="")):
            self.assertEqual(pack.main(["--out", str(self.root / "out")]), 0)
        with zipfile.ZipFile(next((self.root / "out").glob("*.zip"))) as archive:
            for name in ("install_mod.py", "Install-Mod.cmd", "install-mod.sh"):
                self.assertEqual(archive.read(name), (rel / name).read_bytes())
                self.assertIn(f"{m.sha(rel / name)}  {name}", archive.read("SHA256SUMS.txt").decode())


if __name__ == "__main__": unittest.main()
