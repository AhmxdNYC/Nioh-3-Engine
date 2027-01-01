"""check_needed.py: a change of Mod Forge always starts its check on GitHub, a change inside a mod does not.
py -I launcher/forge-app/tests/test_check_needed.py"""
from pathlib import Path
import re
import subprocess
import sys
import tempfile
import unittest

sys.path.insert(0, str(Path(__file__).parent))
import check_needed as c  # noqa: E402

OF_A_MOD = re.compile(r"mod/(?!settings/|shared/)[\w/]+/(manifest|Nioh3\w+)\.ini$")  # opened by the core tests, which the release PC runs for a changed mod


class Needed(unittest.TestCase):
    def test_every_file_that_is_named_is_in_the_list(self):
        """what the projects take in from outside launcher/, and what the tests open by its name"""
        named = set()
        for p in (c.ROOT / "launcher").rglob("*.csproj"):
            for path in re.findall(r'Include="(\.\./[^"]+)"', p.read_text(encoding="utf-8-sig")):
                named.add((p.parent / path).resolve().relative_to(c.ROOT).as_posix())
        for folder in ("forge-core-tests", "forge-app/tests", "forge-app/demo"):
            for p in (c.ROOT / "launcher" / folder).glob("*.cs"):
                text = p.read_text(encoding="utf-8-sig")
                named |= set(re.findall(r'[rR]epoFile\("([^"]+\.\w+)"\)', text))
                named |= {"/".join(re.findall(r'"([^"]+)"', m)) for m in re.findall(r"[rR]epoFile\(Path\.Combine\(([^()]+)\)\)", text)}
        self.assertGreater(len(named), 15, "the search finds nothing any more")
        self.assertEqual(sorted(f for f in named if not c.reads(f) and not OF_A_MOD.match(f)), [])
        for f in c.READS:
            self.assertTrue((c.ROOT / f).exists(), f)

    def setUp(self):
        box = tempfile.TemporaryDirectory(ignore_cleanup_errors=True)
        self.addCleanup(box.cleanup)
        self.box = Path(box.name)
        self.git("init", "-q", "-b", "main")
        self.put("mod/weather/manifest.ini", "[Mod]\nName=Weather\nVersion=1.0\n[Row]\nDefault=1\n")
        self.base = self.put("launcher/forge-core/A.cs", "a")

    def git(self, *a):
        return subprocess.run(["git", "-c", "user.name=t", "-c", "user.email=t@t", "-c", "commit.gpgsign=false", "-c", "core.autocrlf=false", *a], cwd=self.box,
                              check=True, capture_output=True, text=True).stdout.strip()

    def put(self, *files):
        for path, text in zip(files[::2], files[1::2]):
            (self.box / path).parent.mkdir(parents=True, exist_ok=True)
            (self.box / path).write_text(text, newline="\n")
        self.git("add", "-A")
        self.git("commit", "-q", "-m", "x")
        return self.git("rev-parse", "HEAD")

    def why(self):
        names = lambda tree: b"".join(ln for p in sorted((tree / "mod").glob("*/manifest.ini")) for ln in p.read_bytes().splitlines() if ln.startswith(b"Name="))
        return c.reason(self.base, self.box, names)

    def test_a_mod_only_change(self):
        self.put("mod/weather/weather.c", "x", "mod/weather/manifest.ini", "[Mod]\nName=Weather\nVersion=1.1\n[Row]\nDefault=2\n", "release/VERSION", "9.9.9",
                 "release/patch_notes.json", "{}", "release/notes-v9.9.9.md", "x", "tools/fastrel/release.py", "x", "docs/BUILDING.md", "x")
        self.assertEqual(self.why(), "")

    def test_a_change_of_mod_forge(self):
        self.put("launcher/forge-core/A.cs", "b")
        self.assertIn("launcher/forge-core/A.cs", self.why())

    def test_also_behind_a_thousand_other_files(self):
        self.put(*[x for i in range(1000) for x in (f"docs/{i}.md", "x")], "release/forge_app.py", "x")
        self.assertIn("release/forge_app.py", self.why())

    def test_a_moved_or_deleted_file(self):
        self.git("mv", "launcher/forge-core/A.cs", "A.cs")
        self.git("commit", "-q", "-m", "moved")
        self.assertIn("launcher/forge-core/A.cs", self.why())

    def test_another_name_or_a_new_mod(self):
        self.put("mod/new/manifest.ini", "[Mod]\nName=New\n")
        self.assertIn("list of the mods", self.why())

    def test_what_cannot_be_compared_runs(self):
        r = subprocess.run([sys.executable, "-I", "-B", c.__file__, "0" * 40], capture_output=True, text=True)
        self.assertTrue(r.returncode == 0 and r.stdout.startswith("yes: cannot compare"), r.stdout + r.stderr)


if __name__ == "__main__":
    unittest.main()
