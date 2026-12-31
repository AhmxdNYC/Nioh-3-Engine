"""Tidy layout and clean install on made-up game folders: py -3 -I release/tests/test_clean_install.py. No game, no real saves."""
import hashlib
import json
import os
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[2]
sys.path[:0] = [str(ROOT / "release"), str(ROOT / "tools/setup"), str(ROOT / "tools/updater")]
import clean_install as c  # noqa: E402
import engine_layout as e  # noqa: E402
import install_mod as m  # noqa: E402

UAL = b"MZ Ultimate-ASI-Loader "
no = lambda: False

# A 2.0.27 install that has been played, with older leftovers and other authors' things around it.
OURS = {
    "Nioh3Engine.asi": b"old loader", "Nioh3Engine.ini": b"[Mods]\r\nTraining=0\r\n", "Common/Core.dll": b"old core",
    "Nioh3Engine.log": b"log", "Nioh3EngineFix-crash-latest.txt": b"crash", "Nioh3EngineFix_pj/pj.bin": b"cache",
    "Nioh3BossRematch.asi.pre184.bak": b"bak", "Nioh3CrashReports/a.txt": b"r", "Nioh3Reports/reports.log": b"r",
    "FIRST_TIME_INSTALL.md": b"https://github.com/AhmxdNYC/Nioh-3-Engine/releases/latest", ".forge-run-updater.cmd": b"x", ".forge-selfupdate.cmd": b"x",
    ".nioh3-updater-exit.txt": b"0", ".nioh3-updater.lock": b"1", "forge-version.txt": b"2", "Nioh3ModCoexist.txt": b"x",
    "Nioh3-Emergency-Capture.cmd": b"x", "Nioh3-Emergency-Report-20261230-010101.txt": b"x",
    "Mods/BossRematch/depths_test_results.tsv": b"d", "Mods/shrine-kimono/common/0x1.g1m": b"copy",
    "Nioh3ModForge.exe": b"forge", "Nioh3Updater.exe": b"upd", "Nioh3 Mod Website.url": b"url", "Restore Vanilla Game.cmd": b"cmd",
    "Nioh3-Mod-Forge-Linux.tar.gz": b"tgz", "nioh3-update-backups/x/journal.json": b"{}", "Nioh3-old-asi-backup/Nioh3Training.asi": b"o",
    "shrine-activity.log": b"act", "shrine-mod-version.txt": b"2.0.27", "INSTALL.txt": b"Nioh3EngineFix.asi goes here",
    "plugins/Nioh3Training.asi": b"dupe", "Mods/Training/Nioh3Training.dll": b"tr", "Mods/Training/Nioh3Training.ini": b"[A]\r\nB=1\r\n",
    "Mods/Training/manifest.ini": b"[Mod]", "Mods/Jumpscare/Nioh3Training.log": b"log", "Mods/DarkRealm/Nioh3DarkRealm.dll": b"dr",
    "Mods/DarkRealm/manifest.ini": b"[Mod]", "Mods/TokoyamiWatch/Nioh3TokoyamiWatch.dll": b"tk", "Mods/PlayerLog/Nioh3PlayerLog.dll": b"pl",
    "Mods/EnemyAI/Nioh3EnemyAI.dll": b"in 2.0.31, not in 3.0",
    "Mods/BossRematch/Nioh3BossRematch.dll": b"br", "Mods/BossRematch/Nioh3BossRematch.ini": b"[B]",
    "Performance/EngineFix/Nioh3EngineFix.dll": b"ef", "Performance/EngineFix/Nioh3EngineFix.ini": b"[Overlay]\r\nFpsCounter=1\r\n",
    "Performance/EngineFix/.shrine-reload": b"x", "Performance/EngineFix/Nioh3EngineFix_pj/pl_win_dgpu_sm68.bin": b"start-up library", "Performance/EngineFix/Nioh3EngineFix.log": b"log",
}
# Made by Mod Forge from the outfits: left in a new install they would tell the game's menu that outfits are on before they are built again.
MADE = {"shrine-outfits.tsv": b"outfits", "shrine-outfit-body.tsv": b"plan"}
DATA = {
    "Nioh3Training_scores.tsv": b"scores", "Mods/BossRematch/Nioh3BossRematch_rush_records.tsv": b"rush records",
    "Mods/BossRematch/Nioh3BossRematch_bossrush.txt": b"rush lists", "Mods/Tools/Bosses/Nioh3Bosses_favorites.txt": b"R1CBC\r\nE-12\r\n",
    "Mods/Training/Nioh3Training_learned.ini": b"learned",
    "Nioh3EngineFix_pj/pj_win_dgpu_sm68.bin": b"older shaders", "Nioh3EngineFix_pj/pj_win_apu_sm68.bin": b"apu shaders",
    "Performance/EngineFix/Nioh3EngineFix_pj/pj_win_dgpu_sm68.bin": b"learned shaders",
}
CARRY = {"shrine-skins/kimono/a.g1m": b"mesh", "Nioh3Outfits.state": b"on", "shrine-names.json": b"{}",
         "Nioh3Mod_shader_dx12/original/0x1.file": b"game shader"}
OTHERS = {"Mods/CoolMod/manifest.ini": b"[Mod]\r\nName=Cool", "Mods/CoolMod/Cool.dll": b"cool", "Mods/CoolMod/data/Nioh3Training.ini": b"theirs",
          "Mods/Training/marks/m.jpg": b"jpg"}
STAY = {
    "Nioh3.exe": b"game", "cancel.asi": b"cancel mod", "cancel.ini": b"[x]", "Nioh3SkillMod.asi": b"skill", "Nioh3SkillMod/skills.ini": b"s",
    "OptiScaler.ini": b"opti", "ReShade.log": b"rs", "ReShadePreset.ini": b"rs", "reshade-shaders/a.fx": b"fx", "plugins/Yokai.dll": b"y",
    "scripts/other.asi": b"other", "scripts/Nioh3Training-extra.asi": b"someone else's", "winmm.dll": b"proxy", "package/root.rdb": b"rdb",
    "Mods/0x1234.g1t": b"loose", "Mods/loose pack/common/0x55.g1m": b"loose", "nioh3fps.ini": b"fps", "README.md": b"someone's readme",
}


def tree(root):
    return {p.relative_to(root).as_posix(): p.read_bytes() for p in Path(root).rglob("*") if p.is_file()}


class Base(unittest.TestCase):
    def setUp(self):
        t = tempfile.TemporaryDirectory()
        self.addCleanup(t.cleanup)
        self.root = Path(t.name).resolve() / "Spiel ö モ"
        self.game, self.package, self.saves, self.backups = [self.root / n for n in ("Nioh3", "package", "saves", "backups")]
        self.put(self.game, {"Nioh3.exe": b"game"})
        self.put(self.saves, {"1/SAVEDATA.BIN": b"SAVE"})
        self.files = {rel: b"new " + rel.encode() for rel in m.FILES}
        self.files["dinput8.dll"] = UAL + b"new"
        self.files["Nioh3Engine.ini"] = b"[Mods]\r\nTraining=1\r\n"
        self.put(self.package, self.files)
        (self.package / "SHA256SUMS.txt").write_text("".join(f"{hashlib.sha256(d).hexdigest()}  {n}\n" for n, d in self.files.items()))
        self.quiet = patch("builtins.print")
        self.quiet.start()
        self.addCleanup(self.quiet.stop)

    def put(self, root, files):
        for rel, data in files.items():
            p = root / rel
            p.parent.mkdir(parents=True, exist_ok=True)
            p.write_bytes(data)

    def install(self, layout=None):
        return m.install(self.package, self.game, self.saves, self.backups, running=no, layout=layout)

    def clean(self, mods=None, install=None):
        return c.run(self.game, mods, install or self.install, running=no, say=lambda t: None)

    def old_install(self, extra=()):
        self.put(self.game, {**OURS, **MADE, **DATA, **CARRY, **OTHERS, **STAY, "dinput8.dll": UAL + b"old", **dict(extra)})
        self.before = tree(self.game)


class Tidy(Base):
    def test_a_text_of_ours_is_known_under_both_names_of_the_repository(self):
        with tempfile.TemporaryDirectory() as d:
            for name, ours in (("Nioh-3-Engine", True), ("Nioh-3-Engine-Mod-Forge", True), ("nioh3-other-mod", False)):
                doc = Path(d) / (name + ".md")
                doc.write_text(f"Go to https://github.com/AhmxdNYC/{name}/releases/latest", encoding="utf-8")
                self.assertEqual(c._is_doc_of_ours(doc), ours, name)

    def test_fresh_install_update_and_settings_kept(self):
        lay = e.Layout(self.game, "tidy")
        self.install(lay)
        eng = self.game / "Nioh3Engine"
        self.assertEqual(sorted(p.name for p in self.game.iterdir()), ["Nioh3.exe", "Nioh3Engine", "Nioh3Engine.asi", "dinput8.dll"])
        for rel, data in self.files.items():
            if rel != "Nioh3Engine.ini":
                self.assertEqual(lay.target(rel).read_bytes(), data, rel)
        self.assertIn(b"Training=1", (eng / "Nioh3Engine.ini").read_bytes())
        self.assertEqual(e.detect(self.game), lay)
        (eng / "Performance/EngineFix/Nioh3EngineFix.ini").write_bytes(b"MINE")
        (eng / "Mods/Training/Nioh3Training.dll").unlink()  # repair
        (self.game / "update").mkdir()
        (self.game / "update/Nioh3Training.asi").write_bytes(b"old dupe")
        self.install()  # finds the layout itself
        self.assertEqual((eng / "Performance/EngineFix/Nioh3EngineFix.ini").read_bytes(), b"MINE")
        self.assertTrue((eng / "Mods/Training/Nioh3Training.dll").is_file())
        self.assertFalse((self.game / "update/Nioh3Training.asi").exists())
        self.assertFalse((self.game / "Common").exists())

    def test_mods_folder_elsewhere(self):
        mods = self.root / "Моды"
        self.install(e.Layout(self.game, "tidy", mods))
        self.assertEqual((mods / "Training/Nioh3Training.dll").read_bytes(), self.files["Mods/Training/Nioh3Training.dll"])
        self.assertFalse((self.game / "Nioh3Engine/Mods").exists())
        self.assertEqual(e.detect(self.game).mods, mods)
        self.install()
        with self.assertRaisesRegex(RuntimeError, "already uses"):
            self.install(e.Layout(self.game, "tidy"))
        os.rename(mods, self.root / "gone")
        with self.assertRaisesRegex(RuntimeError, "is not there"):
            self.install()

    def test_bad_mods_folders_refused(self):
        for bad in (self.game, self.game / "Mods", self.root, self.saves / "x", self.backups, self.root / ("a" * 190)):
            with self.assertRaises(RuntimeError, msg=str(bad)):
                self.install(e.Layout(self.game, "tidy", bad))
        self.assertEqual(sorted(p.name for p in self.game.iterdir()), ["Nioh3.exe"])

    def test_tidy_over_a_classic_install_refused(self):
        self.install()
        with self.assertRaisesRegex(RuntimeError, "older install"):
            self.install(e.Layout(self.game, "tidy"))

    def test_failed_fresh_install_leaves_nothing_that_counts(self):
        real = os.replace

        def fail(src, dst):
            if Path(dst).name == "Nioh3Training.dll":
                raise OSError("disk")
            return real(src, dst)
        with patch.object(m.os, "replace", fail), self.assertRaises(OSError):
            self.install(e.Layout(self.game, "tidy"))
        self.assertEqual(set(tree(self.game)), {"Nioh3.exe"})
        self.assertFalse(e.detect(self.game).tidy)


class Clean(Base):
    def test_the_old_favorites_become_the_one_list(self):
        old = b"B R1CBC\r\nB E02\r\nT R1CBC\r\nT S-1\nx\r\nB \r\nC R2\r\nB bad id\r\nB " + b"9" * 32 + b"\r\n"
        for where in ("Mods/BossRematch/", ""):
            with self.subTest(where):
                self.setUp()
                self.old_install()
                (self.game / "Mods/Tools/Bosses/Nioh3Bosses_favorites.txt").unlink()
                self.put(self.game, {where + "Nioh3BossRematch_favorites.txt": old, where + "Nioh3BossRematch_arenas.tsv": b"0x1CBC\t1"})
                r = self.clean()
                mods = r["layout"].mods
                self.assertEqual((mods / "Tools/Bosses/Nioh3Bosses_favorites.txt").read_bytes(), b"R1CBC\r\nE02\r\nS-1\r\n")
                self.assertEqual((mods / "BossRush/Nioh3BossRematch_arenas.tsv").read_bytes(), b"0x1CBC\t1")
                self.assertFalse((mods / "BossRematch").exists())  # nothing of the old mod is left for Boss Rush to take over a second time
                self.assertEqual((r["backup"] / where / "Nioh3BossRematch_favorites.txt").read_bytes(), old)

    def test_favorites_an_update_converted_stay(self):
        self.old_install()
        self.put(self.game, {"Mods/Tools/Bosses/Nioh3Bosses_favorites.txt": b"R1\r\nMINE\r\n"})  # the update took the old file away
        self.assertEqual((self.clean()["layout"].mods / "Tools/Bosses/Nioh3Bosses_favorites.txt").read_bytes(), b"R1\r\nMINE\r\n")

    def test_arena_points_of_boss_rush_itself(self):
        self.old_install()
        self.put(self.game, {"Mods/BossRush/Nioh3BossRematch_arenas.tsv": b"new", "Mods/BossRematch/Nioh3BossRematch_arenas.tsv": b"old"})
        self.assertEqual((self.clean()["layout"].mods / "BossRush/Nioh3BossRematch_arenas.tsv").read_bytes(), b"new")

    def test_a_newer_favorites_list_wins(self):
        self.old_install()
        self.put(self.game, {"Mods/BossRematch/Nioh3BossRematch_favorites.txt": b"B OLD\r\n"})
        r = self.clean()
        self.assertEqual((r["layout"].mods / "Tools/Bosses/Nioh3Bosses_favorites.txt").read_bytes(), b"R1CBC\r\nE-12\r\n")

    def check_result(self, r):
        lay, backup = r["layout"], r["backup"]
        for rel, data in OURS.items():
            self.assertEqual((backup / rel).read_bytes(), data, rel)
        for rel, data in DATA.items():
            self.assertEqual((backup / rel).read_bytes(), data, rel)  # the original too
        for rel, data in STAY.items():
            self.assertEqual((self.game / rel).read_bytes(), data, rel)
        for rel, data in CARRY.items():
            self.assertEqual((lay.engine / rel).read_bytes(), data, rel)
        for rel, data in MADE.items():
            self.assertEqual((backup / rel).read_bytes(), data, rel)
            self.assertFalse((lay.engine / rel).exists() or (self.game / rel).exists(), rel)
        for rel, data in OTHERS.items():
            self.assertEqual(lay.target(rel).read_bytes(), data, rel)
        self.assertEqual((lay.mods / "StyleMeter/Nioh3StyleMeter_scores.tsv").read_bytes(), b"scores")
        self.assertFalse((lay.engine / "Nioh3Training_scores.tsv").exists())
        self.assertEqual((lay.mods / "Tools/Combat/Nioh3Combat_learned.ini").read_bytes(), b"learned")
        rush = lay.mods / "BossRush"
        self.assertEqual((rush / "Nioh3BossRush_records.tsv").read_bytes(), b"rush records")
        self.assertEqual((rush / "Nioh3BossRush_lists.txt").read_bytes(), b"rush lists")
        self.assertEqual((lay.mods / "Tools/Bosses/Nioh3Bosses_favorites.txt").read_bytes(), b"R1CBC\r\nE-12\r\n")
        self.assertEqual((lay.mods / "Training/Nioh3Training_learned.ini").read_bytes(), b"learned")
        self.assertEqual({p.name: p.read_bytes() for p in (lay.engine / "Performance/EngineFix/Nioh3EngineFix_pj").iterdir()},
                         {"pj_win_dgpu_sm68.bin": b"learned shaders", "pj_win_apu_sm68.bin": b"apu shaders"})
        for rel in m.FILES:  # default settings, new files
            if rel != "Nioh3Engine.ini":
                self.assertEqual(lay.target(rel).read_bytes(), self.files[rel], rel)
        self.assertEqual(e.detect(self.game).kind, "tidy")
        left = {p.name for p in self.game.iterdir()}
        self.assertEqual(left, {rel.split("/")[0] for rel in STAY} | {"dinput8.dll", "Nioh3Engine.asi", "Nioh3Engine"})
        self.assertEqual({p.name for p in (self.game / "Mods").iterdir()}, {"0x1234.g1t", "loose pack"})
        self.assertEqual((self.saves / "1/SAVEDATA.BIN").read_bytes(), b"SAVE")
        self.assertEqual(json.loads((backup / "moved.json").read_text(encoding="utf-8"))["state"], "done")
        # nothing at all is lost
        now = list(tree(self.game).values()) + (list(tree(lay.mods).values()) if lay.moved_mods else [])
        for rel, data in self.before.items():
            self.assertIn(data, now, rel)

    def test_2027_install_with_other_mods(self):
        self.old_install()
        self.check_result(self.clean())
        self.assertFalse(c.has_old_install(self.game) and not e.detect(self.game).tidy)
        self.install()  # later update, in place

    def test_mods_folder_elsewhere(self):
        self.old_install()
        self.check_result(self.clean(self.root / "Моды"))

    def test_mods_folder_on_another_disk(self):
        self.old_install()
        real = os.stat
        other = self.root / "D"
        other.mkdir()

        def stat(p, *a, **k):
            s = real(p, *a, **k)
            if str(p) == str(other):
                return type("S", (), {"st_dev": s.st_dev + 1})()
            return s
        with patch.object(c.os, "stat", stat):
            r = self.clean(other / "Mods")
        self.assertEqual((r["backup"] / "Mods/CoolMod/Cool.dll").read_bytes(), b"cool")
        self.assertEqual((other / "Mods/CoolMod/Cool.dll").read_bytes(), b"cool")

    def same_as_before(self):
        self.assertEqual(tree(self.game), self.before)
        self.assertFalse((self.game / "Nioh3Engine").exists())
        self.assertFalse(e.detect(self.game).tidy)

    def test_rollback_when_the_install_fails(self):
        self.old_install({"dinput8.dll": b"a standalone proxy", "version.dll": UAL + b"second"}.items())
        real = os.replace

        def fail(src, dst):
            if Path(dst).name == "Nioh3BossRush.dll":
                raise OSError("disk full")
            return real(src, dst)

        def broken(layout):
            with patch.object(m.os, "replace", fail):
                return self.install(layout)
        with self.assertRaisesRegex(OSError, "disk full"):
            self.clean(install=broken)
        self.same_as_before()
        self.install()  # and the old layout still updates
        self.assertEqual(e.detect(self.game).kind, "classic")

    def test_rollback_when_a_move_fails(self):
        self.old_install()
        real, seen = os.replace, []

        def fail(src, dst):
            if str(dst).endswith("Nioh3EngineFix.ini") and not seen:
                seen.append(1)
                raise PermissionError("in use")
            return real(src, dst)
        with patch.object(c.os, "replace", fail), self.assertRaises(PermissionError):
            self.clean(self.root / "Mods2")
        self.assertTrue(seen)
        self.same_as_before()

    def test_rollback_after_a_finished_install_step_fails(self):
        self.old_install()

        def late(layout):
            self.install(layout)
            raise RuntimeError("late")
        # the new files are the installer's; without its own rollback only they remain beside the old ones
        with self.assertRaises(RuntimeError):
            self.clean(install=late)
        for rel, data in self.before.items():
            if rel != "dinput8.dll":
                self.assertEqual((self.game / rel).read_bytes(), data, rel)

    def test_power_cut_is_undone_at_the_next_start(self):
        self.old_install()

        class Cut(BaseException):
            pass
        real, n = os.replace, [0]

        def cut(src, dst):
            n[0] += 1
            if n[0] == 25:
                raise Cut()
            return real(src, dst)
        with patch.object(c, "undo", lambda *a: (_ for _ in ()).throw(Cut())), patch.object(c.os, "replace", cut), self.assertRaises(Cut):
            self.clean()
        self.assertNotEqual(tree(self.game), self.before)
        self.assertTrue(c.recover(self.game))
        self.same_as_before()
        self.assertFalse(c.recover(self.game))

    def test_refusals_change_nothing(self):
        self.old_install({"shrine-vanilla.json": b"{}"}.items())
        with self.assertRaisesRegex(RuntimeError, "Vanilla"):
            self.clean()
        (self.game / "shrine-vanilla.json").unlink()
        self.before = tree(self.game)
        with self.assertRaisesRegex(RuntimeError, "Close Nioh"):
            c.run(self.game, None, self.install, running=lambda: True)
        self.same_as_before()

    def test_parked_by_restore_vanilla(self):
        self.put(self.game, {"dinput8.dll.mod-off": UAL + b"old", "Nioh3Engine.asi.mod-off": b"old", "Mods/Training/Nioh3Training.dll": b"t"})
        self.assertTrue(c.has_old_install(self.game))
        r = self.clean()
        self.assertEqual((r["backup"] / "dinput8.dll.mod-off").read_bytes(), UAL + b"old")
        self.assertEqual(sorted(p.name for p in self.game.iterdir()), ["Nioh3.exe", "Nioh3Engine", "Nioh3Engine.asi", "dinput8.dll"])

    def test_only_other_mods_is_not_an_old_install(self):
        self.put(self.game, STAY)
        self.assertFalse(c.has_old_install(self.game))
        self.assertEqual(c.find(self.game)["ours"], [])


class SetupChoice(Base):
    def setUp(self):
        super().setUp()
        import setup
        self.setup = setup

    def answers(self, *a):
        it = iter(a)
        return lambda prompt: next(it)

    def test_choices(self):
        ch = self.setup.choose_layout
        tidy = e.Layout(self.game, "tidy")
        self.assertEqual(ch(self.game), (tidy, False))  # fresh, --silent
        self.assertEqual(ch(self.game, ask=self.answers("")), (tidy, False))
        mods = self.root / "M"
        self.assertEqual(ch(self.game, ask=self.answers("rel", str(mods))), (e.Layout(self.game, "tidy", mods), False))
        self.old_install()
        self.assertEqual(ch(self.game), (tidy, True))  # --silent, or no console: never new files over the old ones
        self.assertEqual(ch(self.game, ask=self.answers("")), (tidy, True))  # asks only for the Mods folder
        self.assertEqual(ch(self.game, mods_dir=mods), (e.Layout(self.game, "tidy", mods), True))
        self.clean()
        self.assertEqual(ch(self.game, ask=self.answers()), (tidy, False))  # no question

    def test_a_link_stops_setup_with_what_to_do(self):
        self.old_install()
        for rel in ("Mods", "Mods/Training/marks"):
            with self.subTest(rel), patch.object(c, "_is_link", lambda p: Path(str(p).replace("\\\\?\\", "")) == self.game / rel):
                with self.assertRaisesRegex(RuntimeError, "is a link to .*nothing was changed.*(?s:.*)Delete the link.*(?s:.*)Copy what it pointed to"):
                    self.setup.choose_layout(self.game, ask=self.answers())
            self.assertEqual(tree(self.game), self.before)

    def test_install_mod_refuses_an_older_install(self):
        self.old_install()
        args = ["install_mod.py", "--game-dir", str(self.game), "--save-root", str(self.saves), "--package", str(self.package)]
        with patch.object(sys, "argv", args), patch("sys.stderr"):
            self.assertEqual(m.main(), 1)
        self.assertEqual(tree(self.game), self.before)

    def test_run_prints_every_folder(self):
        import io
        import zipfile
        self.old_install()
        buf = io.BytesIO()
        with zipfile.ZipFile(buf, "w") as z:
            for p in self.package.rglob("*"):
                if p.is_file():
                    z.write(p, p.relative_to(self.package).as_posix())
        s, out = self.setup, []
        self.quiet.stop()
        with patch.object(s.updater, "wait_stopped", lambda: None), patch.object(s, "_create_windows_start_shortcut", lambda x: None), \
                patch.object(s, "wait_forge_closed", lambda w: None), patch.object(s.install_mod, "game_running", no), \
                patch.object(s.install_mod.install, "__defaults__", (no, False, None)), patch.object(c.run, "__defaults__", (no, lambda t: None)), \
                patch("builtins.print", lambda *a, **k: out.append(" ".join(map(str, a)))), \
                patch.object(s, "enable_loader", lambda p: True), patch.object(s.Path, "home", lambda: self.root):
            s.run(self.game, saves=self.saves, payload=buf.getvalue(), launch=False, ask=self.answers(""))
        self.quiet.start()
        text = "\n".join(out)
        for want in (str(self.game), str(self.game / "Nioh3Engine"), str(self.game / "Nioh3Engine" / "Mods"),
                     str(self.game / "Nioh3Engine" / "Backup"), "Nioh3Training_scores.tsv", "Mods/CoolMod", "loose pack"):
            self.assertIn(want, text)


if __name__ == "__main__":
    unittest.main()
