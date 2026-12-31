"""site/api/latest.py: the updater's lists, with the files on the player's release (as up to 2.0.29) or on files-vX.Y.Z.
No network, no real release. Run: py -I -B site/tests/latest_api_test.py"""
import importlib.util
import json
import tempfile
import unittest
import urllib.error
from pathlib import Path

spec = importlib.util.spec_from_file_location("latest", Path(__file__).resolve().parents[1] / "api" / "latest.py")
api = importlib.util.module_from_spec(spec)
spec.loader.exec_module(api)
SUMS = "".join(f"{c * 64}  {n}\n" for c, n in (("a", "Core.dll"), ("b", "Weather-manifest.ini"), ("c", "Nioh3EngineFix.asi"),
                                              ("d", "Nioh3ModForge.exe"))).encode()


class Lists(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.addCleanup(setattr, api, "FALLBACK", api.FALLBACK)
        api.FALLBACK = Path(tmp.name)
        old = {"schema": 2, "version": "2.0.27", "news": "n", "files": [{"name": "Common/Core.dll"}, {"name": "Mods/Weather/manifest.ini"}]}
        (api.FALLBACK / "stable2.json").write_text(json.dumps(old))
        (api.FALLBACK / "stable.json").write_text(json.dumps({"schema": 1, "version": "1.8.46", "files": [{"name": "Nioh3EngineFix.asi"}]}))

    def sums(self, there):
        def get(url, *a):
            if there not in url:
                raise urllib.error.HTTPError(url, 404, "Not Found", None, None)
            return url, SUMS
        return lambda tag: api.release_sums(tag, get)

    def lists(self, there):
        return [f(*a, fetch_tag=lambda: "v2.0.30", fetch_sums=self.sums(there), fetch_note=lambda t: "New")
                for f, a in ((api.build2, ()), (api.build, ("stable",)))]

    def test_split_release_points_at_the_files_release(self):
        for doc, live in self.lists("/files-v2.0.30/"):
            self.assertTrue(live)
            self.assertEqual(doc["version"], "2.0.30")
            for f in doc["files"] + doc.get("extras", []):
                self.assertIn("/releases/download/files-v2.0.30/", f["url"])
                self.assertEqual(len(f["sha256"]), 64)
        self.assertEqual([f["name"] for f in doc["extras"]], ["Nioh3ModForge.exe"])

    def test_a_release_as_before_still_works(self):
        for doc, live in self.lists("/v2.0.30/"):
            self.assertTrue(live)
            for f in doc["files"]:
                self.assertIn("/releases/download/v2.0.30/", f["url"])

    def test_an_error_that_is_not_404_is_no_reason_to_look_elsewhere(self):
        def get(url, *a):
            raise urllib.error.HTTPError(url, 503, "busy", None, None)
        with self.assertRaises(urllib.error.HTTPError):
            api.release_sums("v2.0.30", get)

    def test_nothing_there_serves_the_last_list(self):
        doc, live = self.lists("/nowhere/")[0]
        self.assertFalse(live)
        self.assertEqual(doc["version"], "2.0.27")

    def newest(self, tag, note="New"):
        asked = []
        def sums(t):
            asked.append(t)
            return api.release_sums(t, lambda url, *a: (url, SUMS))
        kw = dict(fetch_tag=lambda: tag, fetch_sums=sums, fetch_note=lambda t: note)
        return api.build("stable", **kw)[0], api.build2(**kw)[0], api.build("version", **kw)[0], asked

    def test_after_the_last_old_version_only_the_notice_goes_on(self):
        for tag, old in (("v2.0.29", "2.0.29"), ("v2.0.30", "2.0.30"), ("v2.0.31", "2.0.31"), ("v2.1.0", "2.0.31"), ("v3.0.0", "2.0.31")):
            one, two, notice, asked = self.newest(tag)
            self.assertEqual((one["version"], two["version"], notice["version"]), (old, old, tag[1:]))
            self.assertTrue(all("v" + old + "/" in f["url"] for f in one["files"] + two["files"]))
            self.assertEqual(set(asked), {"v" + old})  # the new release needs none of the old files

    def test_the_new_updaters_list_follows_the_newest(self):
        (api.FALLBACK / "stable3.json").write_text(json.dumps({"schema": 2, "version": "2.0.30", "files": [{"name": "Common/Core.dll"}]}))
        doc, live = api.build2(fetch_tag=lambda: "v2.1.0", fetch_sums=self.sums("/files-v2.1.0/"), fetch_note=lambda t: "New", kind="stable3")
        self.assertTrue(live)
        self.assertEqual(doc["version"], "2.1.0")

    def test_before_its_first_list_the_new_updater_sees_the_old_one(self):
        doc, live = api.build2(fetch_tag=lambda: "v2.0.27", fetch_sums=self.sums("/v2.0.27/"), fetch_note=lambda t: "New", kind="stable3")
        self.assertEqual((doc["version"], live), ("2.0.27", False))

    def test_names_the_first_2_0_updaters_refuse_are_left_out(self):
        f = api.FALLBACK / "stable2.json"
        old = json.loads(f.read_text())
        old["files"].append({"name": "Mods/Jumpscare/Nioh3Jumpscare.dll"})
        f.write_text(json.dumps(old))
        for doc in (self.newest("v2.0.30")[1], self.lists("/nowhere/")[0][0]):
            self.assertEqual(len(doc["files"]), 2)

    def test_the_notice_fits_into_what_the_game_reads(self):
        for note in ("x" * 1000, "\u2014" * 400, "\u30cb " * 300, "short"):
            for tag in ("v2.0.30", "v2.1.0"):
                doc = self.newest(tag, note)[2]
                self.assertLessEqual(len(api.encode(doc)), 511)
                self.assertGreaterEqual(len(doc["notes"]), 5)
        self.assertEqual(doc["notes"], "short")


if __name__ == "__main__":
    unittest.main()
