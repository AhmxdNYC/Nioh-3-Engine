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


if __name__ == "__main__":
    unittest.main()
