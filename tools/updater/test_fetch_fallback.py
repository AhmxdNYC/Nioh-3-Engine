"""Download fallback for "[SSL: INVALID_SESSION_ID] invalid session id" (player report after 2.0.12).

The bundled OpenSSL refuses a TLS 1.3 ServerHello whose session id echo was rewritten, which HTTPS-scanning
antivirus / proxies do. fetch() must retry with a fresh context, then TLS 1.2, then Windows' own downloader,
with no player action, and update() must still hash-check whatever arrives.
"""
import json
from pathlib import Path
import ssl
import subprocess
import tempfile
import unittest
import urllib.error
from unittest.mock import patch
import updater as u

URL = "https://updates.example/a.bin"


def session_error():
    e = ssl.SSLError(1, "[SSL: INVALID_SESSION_ID] invalid session id (_ssl.c:1077)")
    e.reason = "INVALID_SESSION_ID"
    return urllib.error.URLError(e)


class FetchFallbackTests(unittest.TestCase):
    def setUp(self):
        patch.object(u, "_preferred", 0).start()
        self.sleeps = []
        patch.object(u, "_sleep", self.sleeps.append).start()
        self.addCleanup(patch.stopall)
        self.calls = []

    def transport(self, script):
        """script: transport name -> list of results (Exception raised, bytes returned) consumed in order."""
        def attempt(transport, url, limit):
            self.calls.append(transport)
            r = script[transport].pop(0) if script.get(transport) else b"ok-" + transport.encode()
            if isinstance(r, BaseException):
                raise r
            return r
        patch.object(u, "_attempt", side_effect=attempt).start()

    def test_session_error_twice_then_tls12_and_it_sticks(self):
        self.transport({"python": [session_error(), session_error()]})
        self.assertEqual(u.fetch(URL), b"ok-python-tls12")
        self.assertEqual(self.calls, ["python", "python", "python-tls12"])
        self.assertEqual(self.sleeps, [1, 2])  # backoff between attempts
        self.calls.clear()
        self.assertEqual(u.fetch(URL), b"ok-python-tls12")
        self.assertEqual(self.calls, ["python-tls12"])  # no repeated failures for the next 44 files

    def test_transient_error_recovers_on_fresh_retry(self):
        self.transport({"python": [session_error()]})
        self.assertEqual(u.fetch(URL), b"ok-python")
        self.assertEqual(self.calls, ["python", "python"])

    def test_all_openssl_attempts_fail_then_windows_downloader(self):
        err = session_error()
        self.transport({"python": [err, err], "python-tls12": [ssl.SSLEOFError()]})
        self.assertEqual(u.fetch(URL), b"ok-system")
        self.assertEqual(self.calls, ["python", "python", "python-tls12", "system"])
        self.assertEqual(u.TRANSPORTS[u._preferred], "system")

    def test_preferred_transport_failing_later_wraps_to_the_others(self):
        u._preferred = u.TRANSPORTS.index("system")
        self.transport({"system": [OSError("curl: exit 35")]})
        self.assertEqual(u.fetch(URL), b"ok-python")
        self.assertEqual(self.calls, ["system", "python"])

    def test_everything_fails_gives_actionable_message(self):
        self.transport({t: [session_error()] * 2 for t in set(u.TRANSPORTS)})
        with self.assertRaises(OSError) as cm:
            u.fetch(URL)
        msg = str(cm.exception)
        self.assertIn("INVALID_SESSION_ID", msg)
        self.assertIn("manual-setup zip", msg)
        self.assertIn("releases/latest", msg)
        self.assertEqual(len(self.calls), len(u.TRANSPORTS))

    def test_http_404_and_size_limit_are_not_retried(self):
        self.transport({"python": [urllib.error.HTTPError(URL, 404, "Not Found", {}, None)]})
        with self.assertRaises(urllib.error.HTTPError):
            u.fetch(URL)
        self.assertEqual(self.calls, ["python"])
        self.calls.clear()
        self.transport({"python": [ValueError("Download exceeds size limit")]})
        with self.assertRaises(ValueError):
            u.fetch(URL)
        self.assertEqual(self.calls, ["python"])

    def test_http_503_is_retried(self):
        self.transport({"python": [urllib.error.HTTPError(URL, 503, "busy", {}, None)]})
        self.assertEqual(u.fetch(URL), b"ok-python")

    def test_http_url_refused_before_any_transport(self):
        self.transport({})
        with self.assertRaises(ValueError):
            u.fetch("http://updates.example/a.bin")
        self.assertEqual(self.calls, [])

    def test_python_transport_uses_a_fresh_context_and_tls12_cap(self):
        seen = []
        real = u._ssl_context

        def ctx(tls12=False):
            c = real(tls12)
            seen.append(c)
            return c

        class Resp:
            def __enter__(self): return self
            def __exit__(self, *a): return False
            def geturl(self): return URL
            def read(self, n): return b"data"

        with patch.object(u, "_ssl_context", side_effect=ctx), \
             patch("urllib.request.OpenerDirector.open", return_value=Resp()):
            u._fetch_python(URL, 100)
            u._fetch_python(URL, 100, tls12=True)
        self.assertIsNot(seen[0], seen[1])
        self.assertEqual(seen[1].maximum_version, ssl.TLSVersion.TLSv1_2)
        self.assertNotEqual(seen[0].maximum_version, ssl.TLSVersion.TLSv1_2)
        self.assertEqual(seen[0].verify_mode, ssl.CERT_REQUIRED)  # still verified
        self.assertTrue(seen[1].check_hostname)


class SystemDownloaderTests(unittest.TestCase):
    def run_with(self, downloaders, results):
        cmds = []

        def run(cmd, **kw):
            cmds.append((cmd, kw))
            code, body = results.pop(0)
            if code == 0:
                out = cmd[cmd.index("--output") + 1] if "--output" in cmd else kw["env"]["NIOH3_UPDATER_OUT"]
                Path(out).write_bytes(body)
            return subprocess.CompletedProcess(cmd, code, "", "" if code == 0 else "schannel: failed")

        with patch.object(u, "_system_downloaders", return_value=iter(downloaders)):
            return u._fetch_system(URL, 100, run=run), cmds

    def test_curl_is_https_only_and_size_limited(self):
        data, cmds = self.run_with([("curl", "curl.exe")], [(0, b"payload")])
        self.assertEqual(data, b"payload")
        cmd = cmds[0][0]
        for flag, val in (("--proto", "=https"), ("--proto-redir", "=https"), ("--max-filesize", "100")):
            self.assertEqual(cmd[cmd.index(flag) + 1], val)
        self.assertIn("--fail", cmd)
        self.assertEqual(cmd[-1], URL)

    def test_curl_failure_falls_to_powershell_with_url_in_env_not_code(self):
        data, cmds = self.run_with([("curl", "curl.exe"), ("powershell", "powershell.exe")],
                                   [(35, b""), (0, b"payload")])
        self.assertEqual(data, b"payload")
        ps_cmd, kw = cmds[1]
        self.assertNotIn(URL, " ".join(ps_cmd))
        self.assertEqual(kw["env"]["NIOH3_UPDATER_URL"], URL)

    def test_oversize_and_total_failure(self):
        with self.assertRaises(ValueError):
            self.run_with([("curl", "curl.exe")], [(0, b"x" * 101)])
        with self.assertRaises(OSError) as cm:
            self.run_with([("curl", "curl.exe")], [(7, b"")])
        self.assertIn("schannel: failed", str(cm.exception))

    def test_no_temp_files_left(self):
        before = set(Path(tempfile.gettempdir()).glob("nioh3-dl-*"))
        self.run_with([("curl", "curl.exe")], [(0, b"payload")])
        with self.assertRaises(OSError):
            self.run_with([("curl", "curl.exe")], [(7, b"")])
        self.assertEqual(set(Path(tempfile.gettempdir()).glob("nioh3-dl-*")), before)


class UpdateThroughFallbackTests(unittest.TestCase):
    """update() over the real fetch(): first attempts hit the SSL error, files still hash-checked."""

    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name)
        self.payload = b"new binary"
        self.manifest = {"schema": 1, "version": "1.2.3", "news": "New release",
                         "files": [{"name": "Nioh3EngineFix.asi", "sha256": u.digest(self.payload),
                                    "url": "https://updates.example/engine.asi"}]}
        patch.object(u, "_preferred", 0).start()
        patch.object(u, "_sleep", lambda s: None).start()
        patch.object(u, "game_running", return_value=False).start()
        self.addCleanup(patch.stopall)

    def serve(self, payload):
        def attempt(transport, url, limit):
            if transport.startswith("python"):
                raise session_error()
            return json.dumps(self.manifest).encode() if url.endswith("manifest.json") else payload
        patch.object(u, "_attempt", side_effect=attempt).start()

    def test_update_completes_via_windows_downloader(self):
        self.serve(self.payload)
        result = u.update(self.root, "https://updates.example/manifest.json", lambda m: None)
        self.assertEqual(result["changed"], 1)
        self.assertEqual((self.root / "Nioh3EngineFix.asi").read_bytes(), self.payload)

    def test_fallback_download_still_hash_checked(self):
        (self.root / "Nioh3EngineFix.asi").write_bytes(b"old")
        self.serve(b"tampered by proxy")
        with self.assertRaisesRegex(ValueError, "SHA256 mismatch"):
            u.update(self.root, "https://updates.example/manifest.json", lambda m: None)
        self.assertEqual((self.root / "Nioh3EngineFix.asi").read_bytes(), b"old")


if __name__ == "__main__":
    unittest.main()
