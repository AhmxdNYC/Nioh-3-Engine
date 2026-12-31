"""Unit and integration tests for tools/arch/archlib/runtime.py and the /runtime endpoints."""
import json
import sys
import tempfile
import threading
import unittest
import urllib.error
import urllib.request
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / "tools" / "arch"))

from archlib import runtime, server


class FakeStatic:
    def __init__(self, modules, links):
        self.modules = modules
        self.links = links


class RuntimeCaptureTests(unittest.TestCase):
    def test_parse_engine_log_uses_final_session_only(self):
        with tempfile.TemporaryDirectory() as td:
            log = Path(td) / "Nioh3Engine.log"
            log.write_text(
                "\n".join([
                    "[00:01:00.000] [core][info][core] Core: Core v4: services ready (registry, hook owners, tick, ctx)",
                    "[00:01:00.010] [loader][info][update] Loader: OldMod loaded + init (7)",
                    "[00:12:12.021] [core][info][core] Core: Core v4: services ready (registry, hook owners, tick, ctx)",
                    "[00:12:12.022] [loader][info][update] Loader: single instance: active copy Nioh3Engine.asi (pid 4242)",
                    "[00:12:12.053] [loader][warn][update] Loader: plugins\\CustomPlugin.dll: nioh3_plugin_initialize false, unloaded",
                    "[00:12:12.059] [core][info][core] Core: service 'bosses' v8 (224 bytes) published by Bosses",
                    "[00:12:12.060] [loader][info][update] Loader: tool Bosses loaded + init (1)",
                    "[00:12:12.100] [core][dbg][core] Core: hook site +539FBC (5 bytes) owned by Core.Tick",
                    "[00:12:12.100] [core][info][core] Core: tick: pump call +539FBC chained (previous target 00007FF65D3B9520)",
                    "[00:12:12.122] [core][info][core] Core: tick: Bosses order 40 -> handle 8",
                    "[00:12:12.123] [core][dbg][core] Core: service 'bosses' acquired by BossRush -> 1",
                    "[00:12:12.124] [loader][info][update] Loader: BossRush loaded + init (7)",
                    "[00:12:15.500] [core][info][core] Core: live: [Mods] Weather=0 (Nioh3Engine.ini changed on disk)",
                ]),
                encoding="utf-8",
            )
            parsed = runtime.parse_engine_log(log)
            self.assertIsNotNone(parsed)
            self.assertEqual(parsed["pid"], 4242)
            self.assertEqual(parsed["tick_state"], 1)
            names = {m["name"] for m in parsed["modules"]}
            self.assertIn("Bosses", names)
            self.assertIn("BossRush", names)
            self.assertIn("CustomPlugin.dll", names)
            self.assertNotIn("OldMod", names)
            svcs = {s["name"]: s for s in parsed["services"]}
            self.assertEqual(svcs["bosses"]["owner"], "Bosses")
            self.assertEqual(svcs["bosses"]["acquired_by"], ["BossRush"])
            self.assertEqual(len(parsed["ticks"]), 1)
            self.assertEqual(parsed["ticks"][0]["owner"], "Bosses")
            self.assertEqual(len(parsed["hooks"]), 1)
            self.assertEqual(parsed["hooks"][0]["rva"], "+0x539FBC")
            self.assertEqual(len(parsed["live_flips"]), 1)
            self.assertEqual(len(parsed["warnings"]), 1)

    def test_capture_game_live_vs_snapshot_and_diff(self):
        with tempfile.TemporaryDirectory() as td:
            ed = Path(td) / "Nioh3Engine"
            ed.mkdir()
            snap = {
                "schema": 1,
                "source": "core_live",
                "captured_utc": "2026-12-28T02:30:00Z",
                "pid": 7777,
                "uptime_ms": 12345,
                "ini_generation": 2,
                "tick_state": 1,
                "exiting": False,
                "modules": [
                    {"name": "Core", "kind": "core", "state": "loaded", "version": "", "file": "Common\\Core.dll", "fault_code": 0},
                    {"name": "Bosses", "kind": "tool", "state": "loaded", "version": "1.0", "file": "Mods\\Tools\\Bosses\\Nioh3Bosses.dll", "fault_code": 0},
                    {"name": "BossRush", "kind": "mod", "state": "loaded", "version": "1.7.0", "file": "Mods\\BossRush\\Nioh3BossRush.dll", "fault_code": 0},
                    {"name": "BrokenPlug.dll", "kind": "plugin", "state": "failed", "version": "", "file": "plugins\\BrokenPlug.dll", "fault_code": 126},
                ],
                "services": [
                    {"name": "bosses", "owner": "Bosses", "version": 8, "size": 224, "watched": True, "acquired_by": ["BossRush"], "called_by": ["BossRush", "ThirdParty"]},
                ],
                "hooks": [{"rva": "+0x539FBC", "len": 5, "owner": "Core.Tick"}],
                "ticks": [{"handle": 1, "order": 40, "owner": "Bosses", "active": True, "faulted": False, "calls": 900}],
                "combos": [],
                "ctx": {"session.mode": 2},
                "live_flags": {"BossRush": 1},
            }
            (ed / "Nioh3Runtime.json").write_text(json.dumps(snap), encoding="utf-8")

            # Live PID match
            g_live = runtime.capture_game(ed, {"game": {"running": True, "pid": 7777}}, force=False)
            self.assertEqual(g_live["mode"], "live")
            self.assertEqual(len(g_live["edges"]), 3)  # acquire + 2 get

            # Game not running -> snapshot mode
            g_snap = runtime.capture_game(ed, {"game": None}, force=False)
            self.assertEqual(g_snap["mode"], "snapshot")

            # Static vs Runtime diff
            static_cur = FakeStatic(
                modules={"core": {"name": "Core"}, "bosses": {"name": "Bosses"}, "bossrush": {"name": "BossRush"}},
                links=[
                    {"kind": "service", "from": "bossrush", "to": "bosses", "name": "bosses"},
                    {"kind": "service", "from": "bossrush", "to": "bosses", "name": "summon"},
                ],
            )
            diff = runtime.compute_diff(static_cur, g_live)
            self.assertTrue(any(e["from"] == "bossrush" and e["service"] == "bosses" for e in diff["verified"]))
            self.assertTrue(any(e["service"] == "summon" for e in diff["dormant"]))
            self.assertTrue(any(e["from"] == "ThirdParty" for e in diff["runtime_only"]))
            self.assertTrue(any(tp["name"] == "BrokenPlug.dll" for tp in diff["third_party"]))
            self.assertTrue(any(f["name"] == "BrokenPlug.dll" for f in diff["faults"]))

    def test_capture_forge_reads_switches_inventory_and_activity(self):
        with tempfile.TemporaryDirectory() as td:
            game_root = Path(td)
            ed = game_root / "Nioh3Engine"
            (ed / "Mods" / "Tools" / "GameState").mkdir(parents=True)
            (ed / "Mods" / "BossRush").mkdir(parents=True)
            (ed / "Performance" / "Diagnostics").mkdir(parents=True)
            (ed / "plugins").mkdir(parents=True)
            (ed / "Mods" / "Tools" / "GameState" / "Nioh3GameState.dll").write_bytes(b"MZ" + b"\0" * 100)
            (ed / "Mods" / "BossRush" / "Nioh3BossRush.dll").write_bytes(b"MZ" + b"\0" * 200)
            (ed / "Performance" / "Diagnostics" / "Nioh3Diagnostics.dll").write_bytes(b"MZ" + b"\0" * 150)
            (ed / "plugins" / "ExtraMod.dll").write_bytes(b"MZ" + b"\0" * 80)
            (game_root / "dinput8.dll").write_bytes(b"MZ" + b"\0" * 64)
            (ed / "Nioh3Engine.ini").write_text("[Mods]\nBossRush=1\nWeather=0\n", encoding="utf-8")
            (ed / "shrine-activity.log").write_text("[2026-12-27] Toggle Weather -> OFF\n", encoding="utf-8")

            f = runtime.capture_forge(ed, {"forge": None})
            self.assertEqual(f["mode"], "disk")
            self.assertEqual(f["switches_on"], 1)
            self.assertEqual(f["switches_off"], 1)
            self.assertEqual(len(f["installed"]["tools"]), 1)
            self.assertEqual(len(f["installed"]["mods"]), 1)
            self.assertEqual(len(f["installed"]["performance"]), 1)
            self.assertEqual(len(f["installed"]["plugins"]), 1)
            self.assertEqual(len(f["installed"]["proxies"]), 1)
            self.assertEqual(len(f["activity_log"]), 1)

    def test_trigger_game_recapture_handshake(self):
        with tempfile.TemporaryDirectory() as td:
            ed = Path(td)
            snap = ed / "Nioh3Runtime.json"
            trig = ed / "Nioh3Runtime.trigger"
            snap.write_text('{"schema":1}', encoding="utf-8")

            def fake_core():
                import time
                for _ in range(50):
                    if trig.is_file():
                        try:
                            trig.unlink()
                        except OSError:
                            time.sleep(0.02)
                            continue
                        time.sleep(0.03)
                        snap.write_text('{"schema":1,"fresh":true}', encoding="utf-8")
                        return
                    time.sleep(0.02)

            t = threading.Thread(target=fake_core, daemon=True)
            t.start()
            ok = runtime.trigger_game_recapture(ed, timeout=1.0)
            t.join(timeout=1.0)
            self.assertTrue(ok)
            self.assertIn("fresh", snap.read_text(encoding="utf-8"))

    def test_server_runtime_endpoints_and_token_guard(self):
        srv, st, url_str = server.start(ROOT, port=0, toast=False)
        t = threading.Thread(target=srv.serve_forever, daemon=True)
        t.start()
        try:
            base, q = url_str.split("?", 1)
            # Without token -> 403
            with self.assertRaises(urllib.error.HTTPError) as ctx:
                urllib.request.urlopen(base + "runtime", timeout=5)
            self.assertEqual(ctx.exception.code, 403)
            # With token -> GET /runtime returns real payload
            with urllib.request.urlopen(base + "runtime?" + q, timeout=10) as resp:
                data = json.loads(resp.read().decode("utf-8"))
            self.assertIn("game", data)
            self.assertIn("forge", data)
            self.assertIn("diff", data)
            # POST /runtime/capture?target=forge returns updated history
            req = urllib.request.Request(base + "runtime/capture?target=forge&" + q, method="POST", data=b"")
            with urllib.request.urlopen(req, timeout=10) as resp:
                cap = json.loads(resp.read().decode("utf-8"))
            self.assertEqual(cap["target"], "forge")
            self.assertGreaterEqual(len(cap.get("history") or []), 2)
        finally:
            st.stop.set()
            srv.shutdown()
            srv.server_close()


if __name__ == "__main__":
    unittest.main(verbosity=2)
