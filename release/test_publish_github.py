import sys, unittest
from pathlib import Path
sys.path.insert(0, str(Path(__file__).parent))
import publish_github as p


class Guard(unittest.TestCase):
    def test_refuses_private_repo(self):
        for bad in ("AhmxdNYC/nioh3-engine", "someone/Nioh-3-Engine", ""):
            with self.assertRaises(SystemExit):
                p.check_repo(bad)

    def test_accepts_public_repo(self):
        self.assertEqual(p.check_repo("ahmxdnyc/nioh-3-engine"), p.PUBLIC_REPO)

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


if __name__ == "__main__":
    unittest.main()
