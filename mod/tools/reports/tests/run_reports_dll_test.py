"""run_reports_dll_test.py - the built Nioh3Reports.dll under the built loader and Core, in a stand-in game (dll_game.cpp).

    py -I tests/run_reports_dll_test.py      -> "ALL PASSED"

Build the loader, Reports and Engine Fix first. Each case has its own folder and process; the only server is one on this PC.
  * Engine Fix missing, or switched off: a crash, a snapshot and the Report box all work.
  * A crash filter the game sets after ours: the report is written, and the game's filter still runs.
  * Share data missing, empty, 0 or a word: nothing is sent, by the crash or by the Report box. 1: one request each.
  * The question about data: asked once, noted before the answer; a switch in Mod Forge counts in the running game.
  * Engine Fix ends the process of a closed game: the heartbeat file says it was a clean end; a killed game's does not.
  * Two modules fault while they load (LoadFirst and Engine Fix's place): a file on this PC, never a request.
"""
import http.server
import json
import pathlib
import re
import shutil
import subprocess
import sys
import tempfile
import threading

HERE = pathlib.Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
from _msvc import ROOT, msvc_prefix  # noqa: E402

MOD = ROOT.parents[1]
LOADER, CORE = MOD / "n3engine/bin/Nioh3Engine.asi", MOD / "n3engine/bin/Common/Core.dll"
REPORTS, EF = ROOT / "build/Nioh3Reports.dll", MOD / "Nioh3EngineFix/bin/Nioh3EngineFix.asi"
STUB = MOD / "n3engine/build/stub_fault.dll"  # faults in its DllMain or its Nioh3Mod_Init, by its own file name
ACCESS_VIOLATION = 0xC0000005


LIBRARY = "run/media/janeroe/Spiele \u0418\u0432\u0430\u043d"


class Server(http.server.ThreadingHTTPServer):
    """Stands for the report site: keeps what it is sent."""
    def __init__(self):
        self.got = []

        class H(http.server.BaseHTTPRequestHandler):
            def do_POST(self):  # noqa: N802
                body = self.rfile.read(int(self.headers.get("Content-Length") or 0))
                self.server.got.append((self.path, body.decode("utf-8", "replace")))
                out = b'{"ok":true,"ref":"T-1"}'
                self.send_response(200)
                self.send_header("Content-Length", str(len(out)))
                self.end_headers()
                self.wfile.write(out)

            def log_message(self, *a):
                pass
        super().__init__(("127.0.0.1", 0), H)
        threading.Thread(target=self.serve_forever, daemon=True).start()


class Case:
    def __init__(self, tmp, name, exe, what, share=None, engine_fix=None, fault=None, below=None, keys=None):
        self.name, self.what, self.server = name, what, Server()
        self.dir = tmp / (below or ".") / name
        rep = self.dir / "Mods/Tools/Reports"
        rep.mkdir(parents=True)
        (self.dir / "Common").mkdir()
        shutil.copyfile(exe, self.dir / "Nioh3.exe")
        shutil.copyfile(LOADER, self.dir / "Nioh3Engine.asi")
        shutil.copyfile(CORE, self.dir / "Common/Core.dll")
        shutil.copyfile(REPORTS, rep / "Nioh3Reports.dll")
        shutil.copyfile(ROOT / "manifest.ini", rep / "manifest.ini")
        ini = (ROOT / "Nioh3Reports.ini").read_text(encoding="utf-8")
        base = f"http://127.0.0.1:{self.server.server_port}"
        for key, value in {"ShareData": share, "Url": base, "CrashUrl": base + "/api/crash", "ReportUrl": base + "/api/report", **(keys or {})}.items():
            lines = [line for line in ini.splitlines() if not line.replace(" ", "").startswith(key + "=")]
            assert len(lines) < len(ini.splitlines()) or key in (keys or {}), key
            if value is not None:
                lines.insert(lines.index("[Report]") + 1, f"{key} = {value}")
            ini = "\n".join(lines) + "\n"
        (rep / "Nioh3Reports.ini").write_text(ini, encoding="utf-8")
        mods = ""
        if engine_fix is not None:
            ef = self.dir / "Performance/EngineFix"
            ef.mkdir(parents=True)
            shutil.copyfile(EF, ef / "Nioh3EngineFix.dll")
            shutil.copyfile(MOD / "Nioh3EngineFix/manifest.ini", ef / "manifest.ini")
            shutil.copyfile(MOD / "Nioh3EngineFix/Nioh3EngineFix.ini", ef / "Nioh3EngineFix.ini")
            mods = f"EngineFix={engine_fix}\n"
        for n in fault or ():
            d = self.dir / "Mods" / n
            d.mkdir()
            shutil.copyfile(STUB, d / f"{n}.dll")
            (d / "manifest.ini").write_text(f"[Mod]\nName={n}\nDll={n}.dll\nVersion=1.2.3\n", encoding="utf-8")
        (self.dir / "Nioh3Engine.ini").write_text("[Mods]\n" + mods, encoding="utf-8")

    def run(self):
        r = subprocess.run([str(self.dir / "Nioh3.exe"), self.what], cwd=self.dir, capture_output=True, text=True, timeout=180)
        self.code, self.out = r.returncode & 0xFFFFFFFF, r.stdout
        self.server.shutdown()

    def files(self, kind):
        return [p for p in self.dir.glob(f"Nioh3EngineFix-{kind}-*.txt") if "latest" not in p.name]

    def text(self, kind):
        f = self.files(kind)
        assert len(f) == 1, (self.name, kind, [p.name for p in f], self.out, sorted(str(p.relative_to(self.dir)) for p in self.dir.rglob("*")))
        return f[0].read_text(encoding="utf-8", errors="replace")


def main(tmp):
    for p in (LOADER, CORE, REPORTS, EF, STUB):
        if not p.is_file():
            sys.exit(f"not built: {p}")
    exe = tmp / "dll_game.exe"
    cmd = msvc_prefix() + f'cl /nologo /O2 /MT /EHsc /std:c++17 /W4 /WX "{HERE / "dll_game.cpp"}" /Fo"{tmp}\\\\" /Fe"{exe}" /link kernel32.lib'
    r = subprocess.run('cmd /s /c "' + cmd + '"', capture_output=True, text=True, cwd=tmp)
    if r.returncode:
        sys.exit("compile failed\n" + r.stdout[-4000:] + r.stderr[-1000:])
    unclear = {"none": None, "empty": "", "zero": "0", "word": "yes"}
    c = {n: Case(tmp, n, exe, *a, **k) for n, a, k in [
        ("missing-crash", ("crash",), {}), ("missing-calls", ("calls",), {}),
        ("off-crash", ("crash",), {"engine_fix": 0}), ("off-calls", ("calls",), {"engine_fix": 0}),
        ("filter", ("filter",), {}), ("on-crash", ("crash",), {"share": "1"}), ("on-calls", ("calls",), {"share": "1"}),
        ("ask-new", ("ask",), {}), ("ask-yes", ("ask",), {"share": "1"}), ("ask-again", ("ask",), {"keys": {"ShareAsked": "1"}}),
        ("closed", ("closed",), {}), ("killed", ("killed",), {}),
        ("faults", ("leave",), {"share": "1", "fault": ("DllFault", "InitFault")}),
        ("private-abort", ("abort",), {"share": "1", "below": LIBRARY}),
        ("private-calls", ("calls",), {"share": "1", "below": LIBRARY, "keys": {"CrashBypass": "SECRET-ONE", "ReportBypass": "SECRET-TWO"}}),
        *[(f"share-{n}-{w}", (w,), {"share": v}) for n, v in unclear.items() for w in ("crash", "calls")]]}
    ts = [threading.Thread(target=x.run) for x in c.values()]
    for t in ts:
        t.start()
    for t in ts:
        t.join()

    for x in c.values():
        assert "service 1" in x.out and "engine fix 0" in x.out, (x.name, x.code, x.out)
        asked = [p for p, _ in x.server.got]
        want = {"on-crash": ["/api/crash"], "on-calls": ["/api/report"], "private-abort": ["/api/crash"], "private-calls": ["/api/report"]}.get(x.name, [])
        assert asked == want, (x.name, "requests", asked)
        if x.what in ("crash", "filter"):
            assert x.code == ACCESS_VIOLATION, (x.name, hex(x.code), x.out)
            t = x.text("crash")
            assert "0xC0000005" in t and "Nioh3.exe" in t and "0x5150" in t.lower().replace("0000000000005150", "0x5150"), (x.name, t[:1500])
            assert (x.dir / "Nioh3EngineFix-crash-latest.txt").is_file()
        elif x.what == "calls":
            assert x.code == 0 and "snapshot 1 " in x.out, (x.name, x.code, x.out)
            first = min(x.files("report")).read_text(encoding="utf-8", errors="replace")  # the Report box writes a newer one
            assert "a line only this test writes" in first, (x.name, first[-3000:])
            on = x.name in ("on-calls", "private-calls")
            assert f"share {int(on)}\nsnap" in x.out and f"send {int(on)} " in x.out and f"status {2 if on else 0}" in x.out, (x.name, x.out)
    for n, want in (("ask-new", "share 0 asked 0 ask 1 asked 1 ask 0 share 0"), ("ask-yes", "share 1 asked 1 ask 0 asked 1 ask 0 share 1"),
                    ("ask-again", "share 0 asked 1 ask 0 asked 1 ask 0 share 0")):
        x = c[n]
        assert x.code == 0 and "v3 1 " + want in x.out and "file 1 share 1\nfile 0 share 0\nsend 0" in x.out, (n, x.code, x.out)
        ini = (x.dir / "Mods/Tools/Reports/Nioh3Reports.ini").read_text(encoding="utf-8")
        assert ("ShareAsked=1" in ini.replace(" ", "")) == (n != "ask-yes"), ini[:900]
    assert "game filter ran" in c["filter"].out, c["filter"].out
    assert "the camera shakes" in c["on-calls"].server.got[0][1]
    user = pathlib.Path.home().name
    short = pathlib.Path(tempfile.gettempdir()).parts[2]  # "NAME~1" when Windows hands out the short form
    for n in ("on-crash", "on-calls"):
        body = re.sub(r"\\[rnt]", " ", c[n].server.got[0][1].lower())  # JSON line ends are no letters of a name
        for name in {user.lower(), short.lower()}:  # whole names: an account called "User" is in every "Users" and "<user>"
            m = re.search(r"(?<![\w<])" + re.escape(name) + r"(?![\w>])", body)
            assert not m, (n, "the user's folder name was sent", body[max(0, m.start() - 200):][:400])
    # a library on a Linux drive of somebody whose name is not the account's, with letters outside ASCII in the folder
    a, b = c["private-abort"], c["private-calls"]
    record = json.loads(a.server.got[0][1])
    typed = json.loads(b.server.got[0][1])
    local = a.text("crash") + min(b.files("report")).read_text(encoding="utf-8")
    for what, sent in (("crash record", json.dumps(record, ensure_ascii=False)), ("typed report", json.dumps(typed, ensure_ascii=False)), ("report file", local)):
        for name in ("janeroe", "\u0418\u0432\u0430\u043d", "SECRET-"):
            assert name not in sent, (what, name, sent[max(0, sent.find(name) - 300):][:500])
    for t in (a.text("crash"), typed["snapshot"].replace("\r\n", "\n")):  # the module list names files below the game folder
        assert re.search(r"  0x[0-9a-f]{16} +[0-9a-f]+  <game>\\Nioh3\.exe", t) and "<game>\\Mods\\Tools\\Reports\\Nioh3Reports.dll" in t, t[-4000:]
    for n, state in (("closed", "state=exit"), ("killed", "state=run")):
        beat = b"".join(p.read_bytes() for p in c[n].dir.rglob("*eartbeat*") if p.is_file())
        assert c[n].code == 0 and state.encode() in beat, (n, c[n].code, beat[:300], c[n].out)
    # an abort of a mod says where it was
    assert a.code == 0 and "submit 1" in a.out, (a.code, a.out)
    assert record["fields"]["module"] == "Nioh3.exe" and int(record["fields"]["offset"], 16) > 0 and record["fields"]["code"] == "0x40000015", record["fields"]
    assert record["registers"]["Rip"] != "0x0" and record["stack"][0].startswith("Nioh3.exe+0x"), record["stack"]
    assert "code:      0x40000015 ABORT" in a.text("crash") and "-- registers --" in a.text("crash") and "#00 0x" in a.text("crash")
    f = c["faults"]
    assert f.code == 0 and len(f.files("loadfault")) == 2 and not f.files("crash"), (f.code, f.files("*"), f.out)
    got = "".join(p.read_text(encoding="utf-8", errors="replace") for p in f.files("loadfault"))
    assert "DllFault faulted in" in got and "InitFault faulted in" in got, got[:3000]
    print(f"ALL PASSED: the real Reports DLL, {len(c)} cases")


with tempfile.TemporaryDirectory(prefix="n3reports-dll-", ignore_cleanup_errors=True) as d:
    main(pathlib.Path(d))
