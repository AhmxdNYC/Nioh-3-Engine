"""Unified deployment imports and report storage checks; all network calls mocked."""
import importlib.util
import io
import json
import os
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch

SITE = Path(__file__).resolve().parents[1]


def load(name, path):
    spec = importlib.util.spec_from_file_location(name, path)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


class MergedReport(unittest.TestCase):
    def setUp(self):
        self.api = load("merged_report_logic", SITE / "feedback-api/report_api.py")
        self.record = {"kind": "player", "id": "a" * 32, "player_text": "Test report",
                       "snapshot": r"C:\Users\Example\log.txt 76561198012345678", "ver": "test"}

    def test_deployment_imports(self):
        with patch.dict(os.environ, {}, clear=True):
            report = load("merged_report_entry", SITE / "api/report.py")
            crash = load("merged_crash_entry", SITE / "api/crash.py")
        self.assertTrue(callable(report.handler))
        self.assertTrue(callable(crash.handler))
        config = json.loads((SITE / "vercel.json").read_text())
        include = config["functions"]["api/report.py"]["includeFiles"]
        self.assertTrue((SITE / include).is_file())
        self.assertFalse((SITE / "feedback-api/vercel.json").exists())

    def test_local_report_and_redaction(self):
        with tempfile.TemporaryDirectory() as d, patch.dict(os.environ, {"LOCALAPPDATA": d}, clear=True):
            code, response = self.api.handle(json.dumps(self.record).encode(), "127.0.0.1")
            self.assertEqual(code, 202, response)
            saved = list(Path(d).rglob("*.json"))
            self.assertEqual(len(saved), 1)
            text = saved[0].read_text()
            self.assertNotIn("Example", text)
            self.assertNotIn("76561198012345678", text)
            self.assertIn(self.record["id"], text)

    def test_github_without_external_server_module(self):
        calls = []

        def post(request, timeout):
            calls.append((request.full_url, json.loads(request.data)))
            return io.BytesIO(json.dumps({"number": 42, "html_url": "https://example.invalid/42"}).encode())

        self.record["snapshot"] = "x" * 120000
        with patch.dict(os.environ, {"GITHUB_TOKEN": "test-only", "GITHUB_REPO": "fixture/repo"}, clear=True), \
                patch.object(self.api.urllib.request, "urlopen", post):
            result = self.api.store_github(self.record)
        self.assertEqual(result, "#42")
        self.assertEqual(calls[0][0], "https://api.github.com/repos/fixture/repo/issues")
        self.assertIn("mod-report", calls[0][1]["labels"])
        self.assertGreater(len(calls), 1)
        self.assertTrue(all(url.endswith("/issues/42/comments") for url, _ in calls[1:]))

    def github(self, calls):
        """stands for GitHub: issues are 42, the draft release is there from the second look on"""
        def answer(request, timeout):
            url, method = request.full_url, request.get_method()
            calls.append((method, url, request.data))
            if url.endswith("/releases?per_page=100"):
                made = any(m == "POST" and u.endswith("/releases") for m, u, _ in calls)
                return io.BytesIO(json.dumps([{"name": "report-attachments", "draft": False, "id": 1}] + ([{"name": "report-attachments", "draft": True, "id": 7}] if made else [])).encode())
            return io.BytesIO(json.dumps({"number": 42, "id": 7}).encode())
        return patch.object(self.api.urllib.request, "urlopen", answer)

    def test_the_zip_goes_to_the_private_repo_only(self):
        for ver, issues in (("3.0.0", "Nioh-3-Engine-Mod-Forge"), ("2.0.31", "Nioh-3-Engine-Mod-Forge")):
            calls, zipped = [], b"PK\x03\x04" + b"z" * (self.api.ATTACH_PART + 100000)
            self.api.RATE.clear()
            with patch.dict(os.environ, {"GITHUB_TOKEN": "test-only", "VERCEL": "1"}, clear=True), self.github(calls):
                code, reply = self.api.handle(json.dumps(dict(self.record, ver=ver, via="modforge")).encode(), "1.2.3.4")
                self.assertEqual((code, reply["ref"], reply["attach"]["url"]), (202, "#42", "/api/report-attach"))
                size, n = self.api.ATTACH_PART, 2
                for i in (1, 2):
                    head = {"X-Nioh3-Install": self.record["id"], "X-Attach-Token": reply["attach"]["token"], "X-Attach-Part": f"{i}/{n}", "X-Attach-Sha256": "b" * 64}
                    code, done = self.api.handle_attach(head, zipped[(i - 1) * size:i * size], "1.2.3.4")
                    self.assertEqual(code, 200, done)
                bad = dict(head, **{"X-Nioh3-Install": "c" * 32})
                self.assertEqual(self.api.handle_attach(bad, zipped[:size], "1.2.3.4")[0], 403)  # another install cannot use the token
            uploads = [(u, d) for m, u, d in calls if u.startswith("https://uploads.github.com/")]
            self.assertEqual(b"".join(d for _, d in uploads), zipped)
            for m, url, data in calls:
                if "/releases" in url:
                    self.assertIn("/repos/AhmxdNYC/nioh3-engine/", url)
                elif data and "/comments" in url or url.endswith("/issues"):
                    self.assertIn(f"/repos/AhmxdNYC/{issues}/", url)
            self.assertEqual(sum(m == "POST" and u.endswith("/releases") for m, u, _ in calls), 1)
            self.assertTrue(json.loads([d for m, u, d in calls if u.endswith("/releases") and m == "POST"][0])["draft"])

    def test_the_game_gets_no_zip_token(self):
        with tempfile.TemporaryDirectory() as d, patch.dict(os.environ, {"LOCALAPPDATA": d}, clear=True):
            self.assertNotIn("attach", self.api.handle(json.dumps(dict(self.record, via="pad")).encode(), "127.0.0.1")[1])


if __name__ == "__main__":
    unittest.main()
