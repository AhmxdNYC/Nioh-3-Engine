import sys, unittest
from pathlib import Path
sys.path.insert(0, str(Path(__file__).parent))
import publish_github as p


class Guard(unittest.TestCase):
    def test_refuses_private_repo(self):
        for bad in ("AhmxdNYC/nioh3-engine", "someone/Nioh-3-Engine-Mod-Forge", ""):
            with self.assertRaises(SystemExit):
                p.check_repo(bad)

    def test_accepts_public_repo(self):
        self.assertEqual(p.check_repo("ahmxdnyc/nioh-3-engine-mod-forge"), p.PUBLIC_REPO)

    def test_private_repo_refused_before_any_gh_call(self):
        with self.assertRaises(SystemExit) as e:
            p.main(["--tag", "v0", "--notes", "x", "--dir", "nowhere", "--repo", "AhmxdNYC/nioh3-engine"])
        self.assertIn("REFUSED", str(e.exception))

    def test_source_guard_refuses_stale_public_source(self):
        with self.assertRaises(SystemExit) as e:
            p.check_source("v1.8.46", "1.8.40", p.PUBLIC_REPO, "main")
        self.assertIn("REFUSED", str(e.exception))
        with self.assertRaises(SystemExit):
            p.check_source("v1.8.46", "", p.PUBLIC_REPO, "main")

    def test_source_guard_accepts_matching_version(self):
        p.check_source("v1.8.46", "1.8.46", p.PUBLIC_REPO, "main")


class NewVersion(unittest.TestCase):
    TAKEN = ["v2.0.9", "v2.0.28", "v2.0.27", "nightly"]

    def refused(self, tag, taken=None):
        with self.assertRaises(SystemExit) as e:
            p.check_new_version(tag, self.TAKEN if taken is None else taken, p.PUBLIC_REPO)
        return str(e.exception)

    def test_a_public_or_lower_version_is_refused(self):
        self.assertIn("already published", self.refused("v2.0.28"))
        self.assertIn("already published", self.refused("2.0.9"))
        self.assertIn("not higher than v2.0.28", self.refused("v2.0.10"))
        self.assertIn("not a version", self.refused("v2.0"))
        self.assertIn("lists no version", self.refused("v2.0.29", ["nightly"]))

    def test_a_higher_version_passes(self):
        for tag in ("v2.0.29", "v2.1.0", "v3.0.0"):
            p.check_new_version(tag, self.TAKEN, p.PUBLIC_REPO)

    def test_tags_and_releases_are_both_read_and_an_error_refuses(self):
        import types
        from unittest import mock
        reply = lambda cmd, **k: types.SimpleNamespace(returncode=0, stdout="v1.0.0\n" if "releases" in cmd[3] else "v1.0.1\n", stderr="")
        with mock.patch.object(p.subprocess, "run", side_effect=reply):
            self.assertEqual(p.public_tags("r"), ["v1.0.0", "v1.0.1"])
        with mock.patch.object(p.subprocess, "run", return_value=types.SimpleNamespace(returncode=1, stdout="", stderr="offline")), \
             self.assertRaises(SystemExit) as e:
            p.public_tags("r")
        self.assertIn("cannot be checked", str(e.exception))

    def test_a_dry_run_stops_too(self):
        from unittest import mock
        with mock.patch.object(p, "public_tags", return_value=self.TAKEN), self.assertRaises(SystemExit) as e:
            p.main(["--tag", "v2.0.28", "--notes", "n", "--dir", "nowhere", "--dry-run"])
        self.assertIn("already published", str(e.exception))


class Uploads(unittest.TestCase):
    def files(self, n):
        return [Path(f"asset{i}.bin") for i in range(n)]

    def test_retries_a_transient_failure(self):
        calls = {}
        def up(f):  # asset1 fails twice (HTTP 408 style), then works
            calls[f.name] = calls.get(f.name, 0) + 1
            return (f.name != "asset1.bin" or calls[f.name] > 2), "HTTP 408: Upload body timed out"
        slept = []
        self.assertEqual(p.upload_all(self.files(5), up, jobs=3, retries=3, sleep=slept.append), [])
        self.assertEqual(calls["asset1.bin"], 3)
        self.assertEqual(calls["asset0.bin"], 1)
        self.assertEqual(slept, [5, 15])

    def test_reports_assets_that_never_upload(self):
        up = lambda f: (f.name != "asset2.bin", "boom")
        self.assertEqual(p.upload_all(self.files(4), up, jobs=2, retries=1, sleep=lambda s: None), ["asset2.bin"])

    def test_runs_in_parallel(self):
        import threading, time
        live, peak, lock = [0], [0], threading.Lock()
        def up(f):
            with lock:
                live[0] += 1; peak[0] = max(peak[0], live[0])
            time.sleep(0.05)
            with lock:
                live[0] -= 1
            return True, ""
        p.upload_all(self.files(8), up, jobs=4, retries=0)
        self.assertGreater(peak[0], 1)
        self.assertLessEqual(peak[0], 4)

    def test_refuses_republishing_a_published_release(self):
        import tempfile
        from unittest import mock
        with tempfile.TemporaryDirectory() as d:
            (Path(d) / "a.bin").write_bytes(b"x")
            (Path(d) / "SHA256SUMS.txt").write_text("00  a.bin\n")
            with mock.patch.object(p, "public_version", return_value="9.9.9"), \
                 mock.patch.object(p, "public_tags", return_value=["v9.9.8"]), \
                 mock.patch.object(p, "launch_gate"), \
                 mock.patch.object(p, "find_release", return_value={"id": 1, "draft": False}):
                with self.assertRaises(SystemExit) as e:
                    p.main(["--tag", "v9.9.9", "--notes", "n", "--dir", d])
        self.assertIn("already published", str(e.exception))


    def test_source_pending_only_softens_a_dry_run(self):
        import tempfile
        from unittest import mock
        with tempfile.TemporaryDirectory() as d:
            (Path(d) / "a.bin").write_bytes(b"x")
            (Path(d) / "SHA256SUMS.txt").write_text("00  a.bin\n")
            base = ["--tag", "v9.9.9", "--notes", "n", "--dir", d]
            with mock.patch.object(p, "public_version", return_value="9.9.8"), mock.patch.object(p, "launch_gate") as lg, \
                 mock.patch.object(p, "public_tags", return_value=["v9.9.8"]), \
                 mock.patch.object(p, "find_release", side_effect=AssertionError("no gh release call in a dry run")):
                self.assertEqual(p.main(base + ["--dry-run", "--source-pending"]), 0)
                lg.assert_called_once()  # the rest of the dry run still ran
                with self.assertRaises(SystemExit):
                    p.main(base + ["--dry-run"])  # the plain dry run stops, as before
                with self.assertRaises(SystemExit) as e:
                    p.main(base + ["--source-pending"])  # never on a real publish
                self.assertIn("--dry-run only", str(e.exception))


class FindDraft(unittest.TestCase):
    def test_looks_again_for_a_just_created_draft(self):
        import json, types
        lists = [[], [], [{"tag_name": "v9", "id": 7, "draft": True}]]
        saved = p.subprocess.run
        p.subprocess.run = lambda *a, **k: types.SimpleNamespace(stdout=json.dumps(lists.pop(0)), returncode=0)
        try:
            self.assertEqual(p.find_release("r", "v9", tries=5, sleep=lambda s: None)["id"], 7)
            lists[:] = [[]] * 3
            self.assertIsNone(p.find_release("r", "v9", tries=3, sleep=lambda s: None))
        finally:
            p.subprocess.run = saved


class SplitFiles(unittest.TestCase):
    """--split-files: the player's release and the updater's (release/github-page/DOWNLOADS.md)"""
    PLAYER = ["Nioh3-Setup.exe", "Nioh3-Setup-Linux.pyz", "Nioh3-9.9.9-manual-setup.zip", "Nioh3ModForge.exe"]
    UPDATER = ["Core.dll", "Nioh3Engine.asi", "Nioh3Updater.exe", "Weather-manifest.ini", "Nioh3-9.9.9-combined.zip", "Nioh3-Mod-Forge-Linux.tar.gz"]

    def setUp(self):
        import tempfile
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.dir = Path(tmp.name) / "out"
        self.dir.mkdir()
        self.work = Path(tmp.name) / "work"
        self.write(self.PLAYER + self.UPDATER)

    def write(self, names):
        for n in names:
            (self.dir / n).write_bytes(n.encode())
        if "Nioh3ModForge.exe" in names:
            self.forge("9.9.9")
        (self.dir / p.SUMS).write_text("".join(f"00  {n}\n" for n in names))

    def forge(self, version):
        """a Mod Forge with this version inside, as .NET stores it"""
        (self.dir / "Nioh3ModForge.exe").write_bytes(b"MZ" + f"\0{version}\0".encode("utf-16-le"))

    def test_without_forge_its_programs_are_not_on_the_page(self):
        """an update of single mods: Mod Forge is an earlier one and would offer itself again at every start"""
        self.write(self.PLAYER + self.UPDATER + ["Nioh3ModForge-Linux"])
        self.forge("9.9.8")
        player, updater = p.split_files(p.asset_list(self.dir), self.work, True)
        self.assertEqual([f.name for f in player], ["Nioh3-Setup.exe", "Nioh3-Setup-Linux.pyz", "Nioh3-9.9.9-manual-setup.zip", p.SUMS])
        self.assertNotIn("ModForge", player[-1].read_text())
        self.assertIn("Nioh3ModForge.exe", {f.name for f in updater})  # the updater's list names it
        rc, _, up = self.run_main("--without-forge")
        self.assertEqual((rc, up.count("Nioh3ModForge.exe"), up.count("Nioh3ModForge-Linux")), (0, 1, 0))

    def test_an_earlier_mod_forge_is_refused_unless_the_switch_says_so(self):
        self.forge("9.9.8")
        for more in ((), ("--dry-run",)):
            with self.assertRaises(SystemExit) as e:
                self.run_main(*more)
            self.assertIn("offer it again at every start", str(e.exception))

    def test_the_switch_never_hides_a_new_mod_forge(self):
        with self.assertRaises(SystemExit) as e:
            self.run_main("--without-forge")
        self.assertIn("players would never get it", str(e.exception))
        self.write([n for n in self.PLAYER + self.UPDATER if n != "Nioh3ModForge.exe"])
        with self.assertRaises(SystemExit) as e:
            self.run_main("--without-forge")
        self.assertIn("is missing", str(e.exception))

    def test_the_switch_needs_the_split_release(self):
        with self.assertRaises(SystemExit) as e:
            p.main(["--tag", "v9.9.9", "--notes", "n", "--dir", str(self.dir), "--without-forge"])
        self.assertIn("goes with --split-files", str(e.exception))

    def test_players_see_few_files_and_the_updater_finds_all(self):
        player, updater = p.split_files(p.asset_list(self.dir), self.work)
        self.assertEqual([f.name for f in player], self.PLAYER + [p.SUMS])
        self.assertEqual({f.name for f in updater}, set(self.UPDATER) | {"Nioh3ModForge.exe", p.SUMS})
        for group in (player, updater):  # each list names exactly the files beside it, with their real hashes
            import hashlib
            lines = dict(reversed(ln.split("  ")) for ln in group[-1].read_text().splitlines())
            self.assertEqual(lines, {f.name: hashlib.sha256(f.read_bytes()).hexdigest() for f in group[:-1]})

    def test_every_file_of_the_updaters_list_is_there(self):
        sys.path.insert(0, str(Path(__file__).parent))
        import stage_layout2 as sl
        never = {"dinput8.dll", "Nioh3Engine.ini", "SaveSlots-after-exit.pyz", "Nioh3 Mod Website.url", "Restore Vanilla Game.cmd", "Put the mod back.cmd"}
        names = {sl.asset_name(r) for r in [*sl.SOURCES, *sl.OPTIONAL] if r not in never}
        self.write(sorted(names | set(self.PLAYER)))
        _, updater = p.split_files(p.asset_list(self.dir), self.work)
        self.assertEqual(names - {f.name for f in updater}, set())

    def test_no_newer_version_has_a_zip_the_old_mod_forge_takes(self):
        p.check_zip_names("v2.0.31", ["Nioh3-2.0.31-full-install.zip"])
        p.check_zip_names("v3.0.0", ["Nioh3-3.0.0-manual-setup.zip", "Nioh3-3.0.0-combined.zip", "Nioh3-3.0.0-linux.zip"])
        with self.assertRaises(SystemExit) as e:
            p.check_zip_names("v3.0.0", ["Nioh3-3.0.0-full-install.zip"])
        self.assertIn("Nioh3-3.0.0-manual-setup.zip", str(e.exception))

    def test_a_missing_installer_refuses(self):
        self.write([n for n in self.PLAYER if n != "Nioh3-Setup-Linux.pyz"] + self.UPDATER)
        with self.assertRaises(SystemExit) as e:
            p.split_files(p.asset_list(self.dir), self.work)
        self.assertIn("would miss", str(e.exception))

    def run_main(self, *args, ready=True, rel=None, uploads_ok=True):
        """main() on a pretend GitHub: -> (exit code, the gh commands, the uploads)"""
        import types
        from unittest import mock
        calls, up, state = [], [], {}
        def find(repo, tag, tries=1, sleep=None):
            return state.get(tag) or (rel or {}).get(tag)
        def run(cmd, **k):
            calls.append(cmd)
            if cmd[1:3] == ["release", "create"]:
                state[cmd[3]] = {"id": cmd[3], "draft": True}
            return types.SimpleNamespace(returncode=0, stdout="", stderr="")
        def upload(files, one, jobs, retries):
            up.extend(f.name for f in files)
            return [] if uploads_ok else [files[0].name]
        with mock.patch.object(p, "public_version", return_value="9.9.9"), mock.patch.object(p, "public_tags", return_value=["v9.9.8"]), \
             mock.patch.object(p, "launch_gate"), mock.patch.object(p, "site_ready", return_value=ready), \
             mock.patch.object(p, "find_release", side_effect=find), mock.patch.object(p.subprocess, "run", side_effect=run), \
             mock.patch.object(p, "upload_all", side_effect=upload), mock.patch.object(p, "check_digests", return_value=0), \
             mock.patch.object(p, "remote_digests", side_effect=lambda repo, rid: self.remote(up)):
            rc = p.main(["--tag", "v9.9.9", "--notes", "n", "--dir", str(self.dir), "--split-files", *args])
        return rc, calls, up

    def remote(self, up):
        import hashlib
        out = {n: "sha256:" + hashlib.sha256((self.dir / n).read_bytes()).hexdigest() for n in up if n != p.SUMS}
        return Digests(out)

    def test_the_updaters_files_go_public_first_and_never_as_latest(self):
        rc, calls, _ = self.run_main()
        self.assertEqual(rc, 0)
        self.assertEqual([c[3] for c in calls if c[1:3] == ["release", "create"]], ["files-v9.9.9", "v9.9.9"])
        shown = [c for c in calls if "PATCH" in c]
        self.assertIn("prerelease=true", shown[0])  # Mod Forge skips pre-releases, and GitHub never calls one Latest
        self.assertIn("make_latest=false", shown[0])
        self.assertIn("make_latest=true", shown[1])
        self.assertNotIn("prerelease=true", shown[1])

    def test_a_failed_first_half_shows_players_nothing(self):
        rc, calls, _ = self.run_main(uploads_ok=False)
        self.assertEqual(rc, 1)
        self.assertEqual([c[3] for c in calls if c[1:3] == ["release", "create"]], ["files-v9.9.9"])
        self.assertFalse([c for c in calls if "PATCH" in c])

    def test_resume_goes_on_after_the_published_first_half(self):
        rc, calls, _ = self.run_main("--resume", rel={"files-v9.9.9": {"id": 1, "draft": False}})
        self.assertEqual(rc, 0)
        self.assertEqual([c[3] for c in calls if c[1:3] == ["release", "create"]], ["v9.9.9"])

    def test_an_old_site_stops_it(self):
        with self.assertRaises(SystemExit) as e:
            self.run_main(ready=False)
        self.assertIn("Deploy the site first", str(e.exception))
        rc, calls, up = self.run_main("--dry-run", ready=False)
        self.assertEqual((rc, calls, up), (0, [], []))

    def test_the_site_says_so_itself(self):
        self.assertTrue(p.site_ready(lambda: "1"))
        self.assertFalse(p.site_ready(lambda: ""))
        self.assertFalse(p.site_ready(mock_offline))

    def test_replace_is_for_one_release(self):
        with self.assertRaises(SystemExit):
            p.main(["--tag", "v9.9.9", "--notes", "n", "--dir", "x", "--split-files", "--replace", "Core.dll"])


def mock_offline():
    raise OSError("offline")


class Digests(dict):
    """what GitHub says about the uploads; SHA256SUMS.txt is written during the run, so any answer for it is right"""
    def get(self, name, default=None):
        return Same() if name == p.SUMS and self else super().get(name, default)


class Same(str):
    def __eq__(self, other):
        return True

    def __ne__(self, other):
        return False

    __hash__ = str.__hash__


if __name__ == "__main__":
    unittest.main()
