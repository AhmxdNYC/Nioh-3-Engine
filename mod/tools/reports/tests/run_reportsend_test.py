"""Offline test of the Report box sender (#64882), and one report out of a whole install sent to a fake site on this PC. Optional: REPORT_TEST_URL=http://127.0.0.1:8792/api/report for a POST to a server on this PC (nothing else is reachable)."""
import json
import os
import pathlib
import subprocess
import sys
import tempfile
import threading
from http.server import BaseHTTPRequestHandler, HTTPServer

ROOT = pathlib.Path(__file__).resolve().parent.parent
REPO = ROOT.parents[2]
OUT = ROOT / "build" / "reportsendtest"
OUT.mkdir(parents=True, exist_ok=True)
setup = next((p for p in (REPO / "tools/msvc/setup_x64.bat",
    pathlib.Path(r"tools\msvc\setup_x64.bat")) if p.exists()), None)
source = ROOT / "tests/reportsend_test.cpp"
exe = OUT / "reportsend_test.exe"
cmd = (f'cl /nologo /O2 /MT /EHsc /std:c++17 /W4 /permissive- /DUNICODE /D_UNICODE "{source}" "{ROOT / "src/crashupload.cpp"}" "{ROOT / "src/crashblame.cpp"}" /Fo"{OUT}\\\\" /Fe"{exe}" '
       f'/link kernel32.lib user32.lib winhttp.lib bcrypt.lib version.lib advapi32.lib')
stub = OUT / "stub.dll"
(OUT / "stub.cpp").write_text('extern "C" __declspec(dllexport) int Stub() { return 1; }\n')
cmd += f'\nif errorlevel 1 exit /b 1\ncl /nologo /LD /MT "{OUT / "stub.cpp"}" /Fo"{OUT / "stub.obj"}" /Fe"{stub}"'
batch = OUT / "build.cmd"
batch.write_text('@echo off\n' + (f'call "{setup}" >nul\n' if setup else '') + cmd + '\nexit /b %errorlevel%\n')
r = subprocess.run(["cmd.exe", "/d", "/c", str(batch)], capture_output=True, text=True)
if r.returncode or any("warning" in l for l in r.stdout.splitlines()):
    print(r.stdout[-4000:], r.stderr[-2000:])
    sys.exit("reportsend test build failed or warned")
r = subprocess.run([str(exe), str(stub)], capture_output=True, text=True, timeout=60, cwd=str(OUT), env=os.environ)
print(r.stdout.strip())
if r.returncode or "ALL PASSED" not in r.stdout:
    sys.exit("reportsend test failed")
# #174910: the body the client builds (every log long, 230 KB snapshot) must pass the site's own validator
sys.path.insert(0, str(REPO / "site" / "feedback-api"))
import report_api  # noqa: E402
rec = report_api.validate((OUT / "report_body_174910.json").read_bytes())
print("site validate: OK, %d events, snapshot %d chars" % (len(rec["events"]), len(rec["snapshot"])))

# 2.0.28: one report out of a whole install, sent to a fake site on this PC
sys.path.insert(0, str(ROOT / "tests"))
import report_fixture as fx  # noqa: E402

got = []


class Site(BaseHTTPRequestHandler):
    def do_POST(self):
        got.append(self.rfile.read(int(self.headers["Content-Length"])))
        reply = b'{"ok":true,"ref":"test"}'
        self.send_response(200)
        self.send_header("Content-Length", str(len(reply)))
        self.end_headers()
        self.wfile.write(reply)

    def log_message(self, *a):
        pass


site = HTTPServer(("127.0.0.1", 0), Site)
threading.Thread(target=site.serve_forever, daemon=True).start()
with tempfile.TemporaryDirectory(prefix="n3-report-game-") as folder:
    game = pathlib.Path(folder).resolve()
    dlls = fx.build(game, stub)
    ini = game / "Nioh3Reports.ini"
    env = {**os.environ, **fx.PC}
    # the skip notes carry the process id of the running game: the test program puts its own in
    for share, on in ((None, 0), ("", 0), ("0", 0), ("yes", 0), ("2", 0), ("1", 1)):
        ini.write_text(f"[Report]\nReportUrl=http://127.0.0.1:{site.server_port}/api/report\n" + ("" if share is None else f"ShareData={share}\n"))
        r = subprocess.run([str(exe), "game", str(game) + os.sep, str(ini), *dlls], capture_output=True, text=True, timeout=90, env=env)
        assert r.returncode == 0 and f"GAME sent={on}" in r.stdout, (share, r.stdout, r.stderr)
        assert len(got) == on, f"ShareData={share!r}: {len(got)} request(s)"
        assert on or "InstallId" not in ini.read_text()
    ini.write_text(ini.read_text().replace("ShareData=0", "ShareData=1"))  # the run before switched it off at its end
    r = subprocess.run([str(exe), "game", str(game) + os.sep, str(ini), *dlls], capture_output=True, text=True, timeout=90,
                       env={**env, **fx.PC_ODD, "N3_TEST_NAMES": "1"})
    assert r.returncode == 0 and len(got) == 2, (r.stdout, r.stderr)
    fx.check_odd(json.dumps(report_api.validate(got[1]), ensure_ascii=False))
    # an address that is not this PC (192.0.2.1 is reserved for examples and leads nowhere): refused by the sender itself, at once
    ini.write_text("[Report]\nReportUrl=http://192.0.2.1/api/report\nShareData=1\n")
    r = subprocess.run([str(exe), "game", str(game) + os.sep, str(ini), *dlls], capture_output=True, text=True, timeout=90,
                       env={**env, "N3_TEST_BLOCKED": "1"})
    assert r.returncode == 0 and "may only reach this PC" in r.stdout and len(got) == 2, (r.stdout, r.stderr)
print("Share data missing, empty, 0, unclear: nothing sent; 1: sent once; an account named User on a PC named red: scrubbed once")
rec = report_api.validate(got[0])
raw = got[0].decode()
snap = rec["snapshot"]
fx.check_private(raw)
for mark in ("<user>", "<pc>", "<steamid>", "<mail>"):
    assert mark in snap, mark
assert "<mail>" in rec["player_text"]
mods = snap[snap.index("-- loaded mods and tools ("):snap.index("-- newest log lines of each")]
for line in ("EngineFix (no version) (Nioh3EngineFix.dll)", "Streaming 2.1 (Nioh3Streaming.dll)", "Weather 1.0 (Nioh3Weather.dll)", "BossRush 1.5.6 (Nioh3BossRush.dll)",
             "Combat (no version) (Nioh3Combat.dll) - tool", "PlayerLog 1.1 (Nioh3PlayerLog.dll) - tool",
             "Nioh3FancyHud 3.2 (Nioh3FancyHud.dll) - not one of ours", "HudTool 7.7 (HudTool.dll) - not one of ours", "OtherMod.asi (no version) - not one of ours",
             "installed, not loaded: Jumpscare"):
    assert f"  {line}" in mods, (line, mods)
for _, base, _, _ in fx.OURS:  # log tail and skip notes of each, tools included
    name = base[5:]
    assert snap.count(f"  [{name}] [12:00:0") >= len(fx.PRIVATE), name
    assert f"skipped, pattern not found: {name} SKIP_{name}" in snap, name
# the log a manifest names, Core's log by tag, and the last lines of the session before
assert "  [Kite] [12:00:01.000] KITE_NOW" in snap and "KITE_WRONG_FILE" not in snap
assert "[Kite-prev] [11:59:59.000] KITE_BEFORE_THE_HANG" in snap and "kite-notes-prev.txt, last written " in snap
lantern = [l for l in snap.splitlines() if l.startswith("  [Lantern] ")]
assert len(lantern) == 2 and "LANTERN_ONE" in lantern[0] and "LANTERN_TWO" in lantern[1] and "NOT_LANTERN" not in "".join(lantern), lantern
assert "-- player log (Nioh3PlayerLog.txt" in snap and snap.count(" PLAYERLOG ") == len(fx.PRIVATE)
print("ALL PASSED: a report carries every module, the player log and nothing private")
