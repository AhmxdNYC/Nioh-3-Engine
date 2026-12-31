"""Build crashupload_test and check crash recording, API validation and localhost retry.

Run from an MSVC developer environment. No game process or external endpoint used.
"""
from pathlib import Path
import importlib.util
import json
import os
import re
import subprocess
import sys
import tempfile
import threading
import time
import shutil
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

ROOT = Path(__file__).resolve().parents[4]
MOD = ROOT / "mod/tools/reports"


def run(args, **kwargs):
    result = subprocess.run(args, capture_output=True, text=True, timeout=90, **kwargs)
    if result.returncode:
        print(result.stdout, result.stderr)
        raise RuntimeError(f"command failed: {args[0]} ({result.returncode})")
    return result.stdout


class Slow(BaseHTTPRequestHandler):
    """Takes its time, and counts how many senders are here at once."""
    lock, now, most, bodies, flag = threading.Lock(), 0, 0, [], None

    def do_POST(self):
        with Slow.lock:
            Slow.now += 1
            Slow.most = max(Slow.most, Slow.now)
        body = self.rfile.read(int(self.headers["Content-Length"]))
        Slow.flag.touch()
        time.sleep(1.5)
        with Slow.lock:
            Slow.now -= 1
            Slow.bodies.append(body)
        self.send_response(200)
        self.send_header("Content-Length", "0")
        self.end_headers()

    def log_message(self, *a):
        pass


with tempfile.TemporaryDirectory(prefix="n3-crash-merge-") as folder:
    temp = Path(folder)
    dll_source = temp / "inventory.cpp"
    dll_source.write_text('extern "C" __declspec(dllexport) int InventoryProbe() { return 1; }')
    run(["cl", "/nologo", "/LD", "/MT", str(dll_source), f"/Fe{temp / 'inventory.dll'}"], cwd=temp)
    for name in [f"inventory-{i:02d}.dll" for i in range(70)] + ["gameoverlayrenderer64.dll", "System32/excluded-system.dll", "WinSxS/excluded-sxs.dll"]:
        target = temp / name
        target.parent.mkdir(exist_ok=True)
        shutil.copyfile(temp / "inventory.dll", target)
    exe = temp / "crashupload_test.exe"
    run(["cl", "/nologo", "/O2", "/MT", "/EHsc", "/std:c++17", "/DUNICODE", "/D_UNICODE",
         str(MOD / "tests/crashupload_test.cpp"), str(MOD / "src/crashupload.cpp"), str(MOD / "src/crashblame.cpp"),
         f"/Fe{exe}", "/link", "kernel32.lib", "user32.lib", "winhttp.lib", "bcrypt.lib", "version.lib"], cwd=temp)
    # Never inherit production storage credentials or Vercel mode into local tests.
    for key in ("GITHUB_TOKEN", "GH_TOKEN", "BLOB_READ_WRITE_TOKEN", "VERCEL", "VERCEL_ENV"):
        os.environ.pop(key, None)
    os.environ["CRASH_INBOX"] = str(temp / "inbox")
    spec = importlib.util.spec_from_file_location("local_crash_api", ROOT / "site/api/crash.py")
    api = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(api)
    server = ThreadingHTTPServer(("127.0.0.1", 0), api.handler)
    thread = threading.Thread(target=server.serve_forever, daemon=True)
    thread.start()
    ini = temp / "test.ini"
    # src/site_format.h is a copy of what the site takes: every key of it is in the site's list, and the other way round
    fmt = (MOD / "src/site_format.h").read_text()
    site = (ROOT / "site/api/crash.py").read_text()
    names = lambda text: {x.lower() for x in re.findall(r'"(\w+)"', text)}
    for ours, theirs in (("kSummon[] = {", "summon = {"), ("kTraining[] = {", "training = {")):
        pick = lambda text, at: text[text.index(at) + len(at):text.index("}", text.index(at) + len(at))]
        assert names(pick(fmt, ours)) == names(pick(site, theirs)), ours
    groups = set(re.findall(r'\{"(\w+)", L"\w+", (?:true|false)', fmt)) | {re.search(r'kSuite = "(\w+)"', fmt)[1]}
    assert groups <= api.LOG_KEYS and groups | {"Updater"} == api.LOG_KEYS, groups
    try:
        # 1.8.41 opt-in: with no [Report] ShareData (an old ini) nothing is sent, unsent records are deleted, no install id is made.
        ini.write_text(f"[Report]\nCrashUrl=http://127.0.0.1:{server.server_port}/api/crash\nCrashUpload=1\nCrashSendDelayMs=600000\n")
        (temp / "Nioh3CrashReports/pending").mkdir(parents=True, exist_ok=True)
        (temp / "Nioh3CrashReports/pending/crash-old.json").write_text("{}")
        output = run([str(exe), str(ini), "send"], cwd=temp)
        assert "share data 0" in output and "sent 0 pending 0" in output, output
        assert not list((temp / "Nioh3CrashReports/pending").glob("*.json"))
        assert "InstallId" not in ini.read_text() and not list((temp / "inbox").glob("**/*.json"))
        print("opt-out: nothing sent, old record dropped, no install id")
        ini.write_text(f"[Report]\nShareData=1\nCrashUrl=http://127.0.0.1:{server.server_port}/api/crash\nCrashUpload=1\nCrashSendDelayMs=600000\n")
        output = run([str(exe), str(ini), "record"], cwd=temp)
        assert "ALL PASSED" in output, output
        pending = list((temp / "Nioh3CrashReports/pending").glob("*.json"))
        assert len(pending) == 1
        record = json.loads(pending[0].read_text())
        artifacts = os.environ.get("CRASH_TEST_ARTIFACTS")
        if artifacts:
            Path(artifacts).mkdir(parents=True, exist_ok=True)
            shutil.copyfile(pending[0], Path(artifacts) / "combined-record.json")
        print("normal bytes", pending[0].stat().st_size, "modules", len(record["modules"]), "Training", record["training_tail"])
        assert record["perf"]["bound"] == "gpu" and record["perf"]["avg_fps"] == 60.0, record.get("perf")  # #97638
        assert record["registers"]["Rdx"] == "0x123456789abcdef0"
        assert len(record["stack_top"]) == 16
        mem = [x["fields"]["line"] for x in record["last"] if x.get("fields", {}).get("line", "").startswith("MEM")]  # #72
        assert mem and mem[0].startswith("MEM fault 0x0: free") and "MEM rbx+00: 1111 2222 3333 4444 5555 6666" in mem and "MEM rbx+30: c0ffee 8888 txt txt bbbb cccc" in mem, mem  # #98728
        assert all(len(m) <= 118 for m in mem), mem
        assert record["training_tail"]["included"] == 20
        # our mods from the module table: same names and order in the record as before; a new mod adds nothing the site would refuse
        assert list(record["log"]) == ["EngineFix", "BossRematch", "Training"], list(record["log"])
        assert record["log"]["BossRematch"] == ["[12:00:11.000] RUSH_LINE"], record["log"]["BossRematch"]
        assert len(record["input"]) == 150 and record["input"][-1]["fields"]["what"] == "b199 <steamid>", record["input"][-1:]
        assert {"Reports", "EngineFix"} <= {x["mod"] for x in record["last"]}, "a line names its module"
        kept = [(v["mod"], v["key"]) for v in record["settings"]["values"]]
        assert record["settings"]["values"][0]["value"] == "1", "SoulCoreForms comes from Soul Cores' ini, not from an old Boss Rematch one"
        assert kept[1] == ("Training", "KiBreakLog") and kept[0] == ("BossRematch", "SoulCoreForms") and len(kept) == 8, kept
        assert record["id"] in ini.read_text()
        assert record["modules_available"] is True
        assert record["modules_truncated"] is True
        assert 1 <= len(record["modules"]) <= 64
        names = [m["name"] for m in record["modules"]]
        assert "inventory-00.dll" in names, names
        assert all("/" not in n and "\\" not in n for n in names)
        assert not any(n.lower() in ("gameoverlayrenderer64.dll", "excluded-system.dll", "excluded-sxs.dll", "kernel32.dll") for n in names)
        assert all(m["image_size"] > 0 for m in record["modules"])
        _, summary = api._issue_text(record, api.signature(record))
        assert "inventory-00.dll" in summary and "image bytes" in summary
        assert "Performance (last 10.0 s): 60.0 fps avg, 55.2 fps 1% low, bound gpu" in summary, summary  # #97638
        for bad in ([{"name": "C:/Users/person/mod.dll", "image_size": 1}], [record["modules"][0]] * 65):
            malformed = dict(record, modules=bad)
            code, _ = api.handle(json.dumps(malformed).encode(), "127.0.0.2")
            assert code == 400, code
        # Validate the exact C++ payload through the supplied API regression suite.
        output = run([sys.executable, str(ROOT / "site/tests/crash_api_test.py"), str(pending[0])], cwd=ROOT / "site")
        assert "ALL PASSED" in output, output
        print(output.strip())
        output = run([str(exe), str(ini), "send"], cwd=temp)
        assert "sent 1 pending 0" in output, output
        assert not list((temp / "Nioh3CrashReports/pending").glob("*.json"))
        slow = ThreadingHTTPServer(("127.0.0.1", 0), Slow)
        threading.Thread(target=slow.serve_forever, daemon=True).start()
        busy, old = temp / "busy.ini", b'{"old": "' + b"x" * 40000 + b'"}'
        busy.write_text(f"[Report]\nShareData=1\nCrashUrl=http://127.0.0.1:{slow.server_port}/api/crash\nCrashUpload=1\nCrashSendDelayMs=600000\n")
        (temp / "Nioh3CrashReports/pending/crash-20260101-000000-0001.json").write_bytes(old)
        Slow.flag = temp / "inside"
        output = run([str(exe), str(busy), "busy"], cwd=temp)
        assert "ALL PASSED" in output, output
        assert Slow.most == 1, "two senders at once: they share one buffer"
        assert len(Slow.bodies) == 2 and Slow.bodies[0] == old and "registers" in json.loads(Slow.bodies[1]), [b[:200] for b in Slow.bodies]
        slow.shutdown()
        print("a crash while an old record is being sent: one sender, both whole")
        for mode in ("badstack", "null", "utf16", "notable", "stress", "bigperf"):
            output = run([str(exe), str(ini), mode], cwd=temp)
            assert "ALL PASSED" in output, output
            sample = max((temp / "Nioh3CrashReports/pending").glob("*.json"), key=lambda p: p.stat().st_mtime_ns)
            variant = json.loads(sample.read_text())
            api.validate(variant)
            assert sample.stat().st_size <= api.MAX_BODY
            assert variant["modules_truncated"] and len(variant["modules"]) <= 64
            if mode == "bigperf":  # #97734: real-size perf (2-6 KB) + log tails at their cap, all inside 64 KB
                perf_len = len(json.dumps(variant["perf"], separators=(",", ":")))
                assert 2000 <= perf_len <= 6000, perf_len
                assert variant["perf"]["busiest_thread"]["tid"] == 4242 and len(variant["perf"]["threads"]) == 5
                assert sample.stat().st_size <= 64 * 1024, sample.stat().st_size
                print("bigperf perf bytes", perf_len)
            if mode == "utf16":  # a word that is text is not sent; a number and an address are
                top = variant["stack_top"]
                assert top[:5] == [None] * 5 and top[5] == "0x000000000000002a" and int(top[6], 16) > 0xffff, top
                assert variant["registers"]["Rcx"] == "0x0" and len(variant["registers"]["Rsp"]) == 18, variant["registers"]
            if mode in ("stress", "bigperf"):
                assert 0 < variant["training_tail"]["included"] < 20
                assert "EVENT24" in variant["log"]["Training"][-1]
            elif mode == "notable":
                assert variant["training_tail"]["included"] == 0 and variant["log"]["Training"] == [] and variant["settings"]["values"] == []
            else:
                assert variant["training_tail"]["included"] == 20
            if artifacts:
                shutil.copyfile(sample, Path(artifacts) / ("combined-" + mode + ".json"))
            print(mode, "bytes", sample.stat().st_size, "modules", len(variant["modules"]), "Training", variant["training_tail"])
        output = run([str(exe), str(ini), "nameleft"], cwd=temp)
        assert "ALL PASSED" in output, output
        print("an account name left in the record is found")
        # 2.0.28: a whole install: every loaded module is in "mods", the side mods' and tools' newest lines are in "last"
        sys.path.insert(0, str(MOD / "tests"))
        import report_fixture as fx
        game = temp / "game"
        game.mkdir()
        dlls = fx.build(game, temp / "inventory.dll")
        shutil.copyfile(exe, game / "Nioh3.exe")
        game_ini = game / "Performance/EngineFix/Nioh3EngineFix.ini"
        shutil.copyfile(ini, game_ini)
        output = run([str(game / "Nioh3.exe"), str(game_ini), "game", *dlls], cwd=game, env={**os.environ, **fx.PC})
        assert "ALL PASSED" in output, output
        sent = next((game / "Nioh3CrashReports/pending").glob("*.json")).read_text()
        record = json.loads(sent)
        api.validate(record)
        fx.check_private(sent)
        mods = {m["name"]: m for m in record["mods"]}
        for _, base, version, _ in fx.OURS:
            m = mods[base + ".dll"]
            assert m["loaded"] and len(m["sha"]) == 8 and m["size"] > 0 and m["ver"] == version, m
        for _, name, version in fx.THEIRS:
            assert mods[name] == {"name": name, "loaded": True, "ver": version or ""}, mods[name]
        assert mods["Nioh3Jumpscare.dll"]["loaded"] is False
        assert record["loaders"] == ["dinput8.dll"], record["loaders"]
        last = [x["mod"] for x in record["last"]]
        assert {"Kite", "PlayerLog", "Combat", "BossRush"} <= set(last) and not {"Streaming", "Weather"} & set(last), last  # the newest four of the module logs, a tool counts like a mod
        assert "<mail>" in sent and "<steamid>" in sent
        for f in (game / "Nioh3CrashReports/pending").glob("*.json"):
            f.unlink()
        output = run([str(game / "Nioh3.exe"), str(game_ini), "game", *dlls], cwd=game, env={**os.environ, **fx.PC_ODD})
        assert "ALL PASSED" in output, output
        fx.check_odd(next((game / "Nioh3CrashReports/pending").glob("*.json")).read_text())
        print("whole install: %d modules in the record, nothing private" % len(mods))
        print("ALL PASSED: six context modes with 70 DLLs, privacy/caps, API, localhost upload and pending removal")
    finally:
        server.shutdown()
        server.server_close()
