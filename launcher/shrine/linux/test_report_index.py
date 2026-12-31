"""report_index / area_rules tests (pure logic: no game folder, no network). Windows and Linux.

Run: python -m unittest -v test_report_index   (from launcher/shrine/linux)
"""
import json
import os
import re
import sys
import unittest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import area_rules as ar  # noqa: E402
import report_index as ri  # noqa: E402

S = ri.Source

ENGINE_LOG = """01:55:08.408 [INF] Loader: Nioh3Engine loader, Core API v2
01:55:16.198 [INF] Loader: ColorFilters off ([Mods] ColorFilters=0)
01:55:16.815 [INF] Loader: Diagnostics loaded + init (7)
01:55:17.821 [INF] Loader: Streaming loaded + init (7)
01:55:18.414 [WRN] Loader: EngineFix skipped: old Nioh3EngineFix.asi in the game folder; delete it
01:55:18.500 [WRN] Loader: StyleMeter needs MeterHost, which is off: it does nothing this launch
01:55:46.124 [INF] Loader: Jumpscare loaded + init (7)
01:55:46.200 [INF] Loader: done: 4 of 6 modules loaded (0 from manifests)
"""

EF_LOG = """[02:00:00.000] Nioh3EngineFix 2.0.28 (built Dec 20 2026) - native port
[02:00:01.000] FileLinger: kept 10, evicted 5 (busy 0)
[02:00:02.000] FileLinger: open failed for slot 7
[02:00:03.000] FileLinger: open failed for slot 9
[02:00:04.000] STALL: mission load not back in the field after 60 s
[02:00:05.000] CRASHREPORT: wrote C:\\Users\\Bob\\Nioh3\\x.txt (unhandled exception 0xC0000005 ACCESS_VIOLATION)
[02:00:06.000] stats/s GF: fence waits 170, fallbacks 0
[02:00:07.000] [enginefix][err][fps] FRAMEPROBE present failed
"""

JS_LOG = """[03:00:00.000] [jumpscare][info][rush] Nioh3Jumpscare v2.0.28
[03:00:01.000] [jumpscare][warn][rush] spawn failed: boss table missing
[03:00:02.000] [jumpscare][warn][rush] spawn failed: boss table missing
"""

INI = """[Mods]
Jumpscare=1
ColorFilters=0
StyleMeter=1
[Perf]
FileLinger=0
StreamAhead=1
"""


def sample():
    return [
        S("logs/Nioh3Engine.log", ENGINE_LOG, mtime="2026-12-20T01:55:46Z"),
        S("logs/Performance/EngineFix/Nioh3EngineFix.log", EF_LOG, size=99999999, trimmed=123),
        S("logs/Mods/Jumpscare/Nioh3Jumpscare.log", JS_LOG),
        S("logs/Performance/EngineFix/Nioh3EngineFix.skipped.txt",
          "pid=1\nskipped, pattern not found: EngineFix OLD ([Patches] X)\npid=2\nskipped, pattern not found: EngineFix P1E7 ([Patches] P1E7)\n"),
        S("crashes/Performance/EngineFix/Nioh3EngineFix-crash-20261220-031829.txt",
          "Nioh 3 mod crash report\nreason:    unhandled exception 0xC0000005 ACCESS_VIOLATION\n  Nioh3.exe+0x382835\n",
          mtime="2026-12-20T03:18:29Z"),
        S("configs/Performance/EngineFix/Nioh3EngineFix.ini", INI),
        S("report.txt", "Mod Forge: 2.0.28   category: x\nGame build: Nioh3.exe 3.0.2.0, PE stamp 0x6B223E95 (DLC2 v3.00.02)\n"
                        "OS: Microsoft Windows NT 10.0 (64-bit)\nGPU 1: NVIDIA GeForce RTX 4060 (vendor 0x10DE device 0x2882)\n"),
    ]


class Parse(unittest.TestCase):
    def test_new_tag_format(self):
        ln = ri.parse_line("[12:00:00.123] [jumpscare][warn][rush] spawn failed")
        self.assertEqual((ln.stamp, ln.mod, ln.level, ln.area), ("12:00:00.123", "jumpscare", "W", "rush"))

    def test_explicit_area_beats_keywords(self):
        ln = ri.parse_line("[12:00:00.123] [enginefix][info][menu] FileLinger: x")
        self.assertEqual(ln.area, "menu")

    def test_core_format(self):
        ln = ri.parse_line("01:55:18.414 [WRN] Loader: EngineFix skipped: old Nioh3EngineFix.asi in the game folder; delete it")
        self.assertEqual((ln.level, ln.area, ln.mod), ("W", "update", "Loader"))

    def test_owner_before_stamp(self):
        ln = ri.parse_line("[Training] [01:15:34.067] FIGHT start: boss 210803")
        self.assertEqual((ln.mod, ln.stamp, ln.area), ("Training", "01:15:34.067", "rush"))

    def test_untagged_keyword_rules(self):
        cases = {
            "[02:00:01.000] FileLinger: kept 10": "stream",
            "[02:00:01.000] STALL: load 60 s": "load",
            "[02:00:01.000] CRASHREPORT: wrote x": "crash",
            "[02:00:01.000] AITIMER120: installed": "fps",
            "[02:00:01.000] STYLE rank S": "meters",
            "[02:00:01.000] SoulCoreUse form 3": "rush",
            "[02:00:01.000] KIBREAK boss": "training",
            "[02:00:01.000] SKIN applied": "outfit",
            "[02:00:01.000] MENU open": "menu",
            "[02:00:01.000] INSTALL: incomplete": "update",
        }
        for line, area in cases.items():
            self.assertEqual(ri.parse_line(line).area, area, line)

    def test_playerlog_lines(self):  # Nioh3PlayerLog.txt: owner playerlog, KIND = tag, level I, area by KIND not the "| fps" tail
        ln = ri.parse_line("12:00:00.000  +1234    PAD  down A  | 61 fps 16.4 ms", "")
        self.assertEqual((ln.stamp, ln.mod, ln.tag, ln.level, ln.area, ln.msg),
                         ("12:00:00.000", "playerlog", "PAD", "I", "training", "PAD  down A  | 61 fps 16.4 ms"))
        self.assertEqual(ri.parse_line("12:00:01.000  +2000    CLK  wall 1000 ms  failed 3", "x").area, "fps")
        self.assertEqual(ri.parse_line("12:00:01.000  +2000    CLK  wall 1000 ms  failed 3", "x").level, "I")
        self.assertEqual(ri.parse_line("12:00:01.000  +2000    SPDW 0x61D7  no read").tag, "SPDW")
        self.assertEqual(ri.parse_line("12:00:01.000  +2000    HITSTOP  end    act 0x61D7").area, "fps")
        self.assertEqual(set(ar.PLAYERLOG_KINDS), {"LOG", "SET", "PAD", "ACT", "WPN", "HITSTOP", "SPD", "SPDW", "CLK"})
        self.assertTrue(set(ar.PLAYERLOG_KINDS.values()) <= set(ar.AREA_IDS))
        other = ri.parse_line("12:00:01.000  +2000    PADX load failed", "Foo")  # not a KIND: the normal rules
        self.assertEqual((other.mod, other.level), ("Foo", "E"))
        for p in ("logs/Nioh3PlayerLog.txt", "logs/Nioh3PlayerLog.txt.old", "logs/Mods/Tools/PlayerLog/Nioh3PlayerLog.txt",
                  "logs/Nioh3PlayerLog.log"):
            self.assertEqual(ri.mod_of_path(p), "playerlog")
            self.assertEqual(ri.guess_kind(p), "log")
        idx = ri.build_index([S("logs/Nioh3PlayerLog.txt", "12:00:00.100  +100     PAD  down A  | 61 fps 16.4 ms\n", trimmed=9)])
        self.assertEqual(idx["files"][0]["mod"], "playerlog")
        self.assertEqual(idx["errors"], [])

    def test_mod_default_area(self):
        self.assertEqual(ri.parse_line("[02:00:01.000] something happened", "StyleMeter").area, "meters")
        self.assertEqual(ri.parse_line("[02:00:01.000] something happened", "Nioh3BossRush").area, "rush")
        self.assertEqual(ri.parse_line("[02:00:01.000] something happened", "UnknownThing").area, "core")

    def test_zero_counters_are_not_errors(self):
        self.assertEqual(ri.parse_line("[1:00:00.0] ASSETS 30s: failed 0, lookup misses 0, game errors 0").level, "I")
        self.assertEqual(ri.parse_line("[01:00:00.000] stats: errors=0 dropped 0").level, "I")
        self.assertEqual(ri.parse_line("[01:00:00.000] hook X failed").level, "W")
        self.assertEqual(ri.parse_line("[01:00:00.000] Nioh3Mod_Init faulted").level, "E")

    def test_norm_message_folds_numbers(self):
        self.assertEqual(ri.norm_message("open failed for slot 7 at 0x1234"), ri.norm_message("open failed for slot 9 at 0xBEEF"))

    def test_every_area_id_known(self):
        ids = set(ar.AREA_IDS)
        self.assertEqual(len(ids), 11)
        self.assertTrue(set(ar.MOD_AREA.values()) <= ids)
        self.assertTrue({a for a, _ in ar.TAG_RULES} <= ids)
        self.assertTrue({a for _, a in ar.SECTION_AREA} <= ids)
        self.assertTrue(set(ar.AREA_SETTINGS) <= ids)
        self.assertTrue(set(ar.MOD_ALIASES) <= set(ar.MOD_AREA))
        for rx in [r for _, r in ar.TAG_RULES] + list(ar.MOD_ALIASES.values()):
            re.compile(rx)
        self.assertFalse(hasattr(ar, "SCORE_WEIGHTS"))  # a filter, not a ranking engine

    def test_enginefix_words(self):
        self.assertEqual(ri.parse_line("[01:00:00.000] LoadStats: 12 loads", "EngineFix").area, "load")
        self.assertEqual(ri.parse_line("[01:00:00.000] FgSpin trim", "Nioh3EngineFix").area, "fps")  # "Fg*" prefix
        self.assertEqual(ri.parse_line("[01:00:00.000] ReadFix on", "Training").area, "training")  # EngineFix lines only
        self.assertTrue({a for _, a in ar.ENGINEFIX_WORDS} <= set(ar.AREA_IDS))

    def test_crash_bookkeeping_lines_are_info(self):
        self.assertEqual(ri.parse_line("[02:00:05.000] CRASHREPORT: wrote x.txt (unhandled exception 0xC0000005)").level, "I")
        self.assertEqual(ri.parse_line("[02:00:05.000] CRASHUPLOAD: armed (share data 1)").level, "I")
        self.assertEqual(ri.parse_line("[02:00:05.000] CRASHUPLOAD: send failed, error 12002").level, "E")
        crash = S("crashes/Nioh3EngineFix-crash-1.txt", "reason: x\naddress:  0x1 = Nioh3SoulCores.asi+0x99\n")
        mt = {r["mod"]: r for r in ri.build_index([crash])["mod_table"]}
        self.assertEqual(mt["SoulCores"]["crashes"], 1)

    def test_loader_copies(self):
        snap = S("report.txt", "loader:    3 copies of Nioh3Engine.asi registered (3 mapped), active F:\\G\\Nioh3Engine.asi; "
                 "inert duplicate F:\\G\\scripts\\Nioh3Engine.asi; inert duplicate F:\\G\\update\\Nioh3Engine.asi\n"
                 "\n-- loaded modules --\n  0x1 1  F:\\G\\Nioh3.exe\n  0x2 2  F:\\G\\Nioh3Engine.asi\n"
                 "  0x3 2  F:\\G\\scripts\\Nioh3Engine.asi\n  0x4 2  F:\\G\\update\\Nioh3Engine.asi\n")
        log = S("logs/Nioh3Engine.log", "12:00:00.000 [INF] Loader: Nioh3Engine loader, Core API 3\n"
                "12:00:00.001 [WRN] Loader: duplicate scripts\\Nioh3Engine.asi moved to Nioh3-old-asi-backup\\20261220-010000\\scripts\\Nioh3Engine.asi (it was loaded inert this launch); the next launch has one copy\n")
        lc = ri.build_index([snap, log])["loader_copies"]
        self.assertEqual((lc["mapped"], lc["registered"], lc["unguarded"]), (3, 3, 0))
        self.assertEqual(lc["active"], "F:\\G\\Nioh3Engine.asi")
        self.assertEqual(lc["inert"], ["F:\\G\\scripts\\Nioh3Engine.asi", "F:\\G\\update\\Nioh3Engine.asi"])
        self.assertEqual(lc["moved"], ["scripts\\Nioh3Engine.asi"])
        self.assertEqual(lc["copies"][1], "F:\\G\\scripts\\Nioh3Engine.asi")
        self.assertEqual(lc["note"], "")
        self.assertEqual(lc["refs"], ["report.txt:1", "report.txt:5", "logs/Nioh3Engine.log:2"])  # 1-based
        md = ri.render_summary(ri.build_index([snap, log]))
        self.assertIn("- Nioh3Engine.asi copies: 3; active F:\\G\\Nioh3Engine.asi; inert F:\\G\\scripts", md)
        old = S("report.txt", "loader:    2 copies of Nioh3Engine.asi mapped, no single-instance guard (loader before report #303)\n")
        lc = ri.build_index([old])["loader_copies"]
        self.assertEqual((lc["mapped"], lc["unguarded"]), (2, 2))
        self.assertIn("Common\\Core.dll", lc["note"])
        self.assertNotIn("every copy runs", lc["note"])
        one = S("report.txt", "-- loaded modules --\n  0x2 2  F:\\G\\Nioh3Engine.asi\n")
        self.assertEqual(ri.build_index([one])["loader_copies"]["mapped"], 1)
        self.assertNotIn("Nioh3Engine.asi copies", ri.render_summary(ri.build_index([one])))
        self.assertIsNone(ri.build_index([S("logs/Nioh3Training.log", "[01:00:00.000] hi\n")])["loader_copies"])

    def test_mod_aliases(self):
        self.assertEqual(ri.mod_for_words("my soul cores vanish and the Style Meter is gone"), ["soulcores", "stylemeter"])
        self.assertEqual(ri.mod_for_words("jumpscare never spawns"), ["jumpscare"])

    def test_honest_counts(self):
        neutral = ["  session: 131883 creates (avg 1.00 ms), 0 failed, 0 lookup misses, 0 game error lines (0 inflate)",
                   "  AssetLog 1 | hooks: create 5/5, lookup 24/24, game error lines 18/19",
                   "  load  start         total s  set->ready  fail err infl miss slow  slowest",
                   "[03:28:20.613] stats/s GF: fence waits 170, avg wait 213 us, skipped 2, dropped 0.0/frame",
                   "game RVAs (rvas.json, 300 entries): 299 resolved by pattern, 0 missing, 1 without a pattern",
                   "CamYawDeg -180..180: 0 or missing = today's camera"]
        for l in neutral:
            self.assertEqual(ri.parse_line(l).level, "I", l)

    def test_section_headers_are_not_lines(self):
        snap = S("snapshot.txt", "-- previous session key log lines (prev.log; STALL lines say where a hang sat; #292) --\n"
                                 "  [01:00:00.000] FIGHT start\n-- loading times --\n  #21   03:25:06.182     29.2 slow\n"
                                 "-- mod settings (Nioh3EngineFix.ini) --\n  [General]\n  Enabled=1\n")
        lines = dict(ri.iter_lines(snap))
        self.assertNotIn(1, lines)
        self.assertEqual(lines[4].area, "load")  # a table row takes its section's area
        self.assertEqual(lines[6].mod, "")       # "[General]" is an ini header, not an owner
        idx = ri.build_index([snap])
        self.assertEqual(idx["stalls"], [])


class Index(unittest.TestCase):
    def setUp(self):
        self.idx = ri.build_index(sample(), {"player_text": "the assets load very late", "via": "test"},
                                  defaults={"Perf.FileLinger": "1", "Perf.StreamAhead": "1"})

    def test_versions(self):
        v = self.idx["versions"]
        self.assertEqual((v["engine_fix"], v["mod_forge"], v["game_exe_stamp"], v["game_version"], v["gpu_vendor"]),
                         ("2.0.28", "2.0.28", "6B223E95", "3.00.02", "NVIDIA"))
        self.assertFalse(v["game_up_to_date"])  # 3.01.01 is the latest

    def test_mods_and_requires(self):
        m = self.idx["mods"]
        self.assertFalse(m["ColorFilters"]["enabled"])
        self.assertTrue(m["Jumpscare"]["loaded"])
        self.assertFalse(m["EngineFix"]["loaded"])
        self.assertEqual(m["StyleMeter"]["requires"][0]["mod"], "MeterHost")
        self.assertFalse(m["StyleMeter"]["requires"][0]["ok"])

    def test_health_uses_latest_pid_block(self):
        ef = self.idx["mods"]["EngineFix"]
        self.assertEqual(ef["hooks_missing"], 1)
        self.assertIn("P1E7", ef["missing"][0])

    def test_dedup_counts_and_refs(self):
        g = next(e for e in self.idx["errors"] if "spawn failed" in e["text"])
        self.assertEqual(g["count"], 2)
        self.assertEqual(g["first"], "logs/Mods/Jumpscare/Nioh3Jumpscare.log:2")
        self.assertEqual(g["last"], "logs/Mods/Jumpscare/Nioh3Jumpscare.log:3")
        fl = next(e for e in self.idx["errors"] if "open failed" in e["text"])
        self.assertEqual((fl["count"], fl["area"]), (2, "stream"))

    def test_per_area_counts(self):
        a = self.idx["areas"]
        self.assertEqual(set(a), set(ar.AREA_IDS))
        self.assertEqual(a["stream"]["warnings"], 2)
        self.assertEqual(a["rush"]["warnings"], 2)
        self.assertEqual((a["crash"]["errors"], a["crash"]["crashes"]), (0, 1))  # CRASHREPORT: wrote is bookkeeping
        self.assertIn("logs/Performance/EngineFix/Nioh3EngineFix.log:3", a["stream"]["refs"])

    def test_area_and_mod_tables_sorted_by_errors(self):
        at = self.idx["area_table"]
        self.assertEqual([r["area"] for r in at][:2], ["fps", "crash"])
        self.assertEqual([r["errors"] for r in at], sorted((r["errors"] for r in at), reverse=True))
        crash = at[1]
        self.assertEqual((crash["errors"], crash["crashes"]), (0, 1))
        load = next(r for r in at if r["area"] == "load")
        self.assertEqual(load["stalls"], 1)
        self.assertEqual(self.idx["areas"]["load"]["stall_refs"], ["logs/Performance/EngineFix/Nioh3EngineFix.log:5"])
        mt = {r["mod"].lower(): r for r in self.idx["mod_table"]}
        self.assertEqual((mt["jumpscare"]["warnings"], mt["jumpscare"]["refs"][0]), (2, "logs/Mods/Jumpscare/Nioh3Jumpscare.log:2"))
        self.assertEqual(mt["game"]["crashes"], 1)  # the newest crash sits in Nioh3.exe
        self.assertNotIn("areas_ranked", self.idx)

    def test_modules_third_party_and_duplicates(self):
        m = ri.modules(["Nioh3Engine.asi", "scripts/Nioh3Engine.asi", "update/Nioh3Engine.asi", "Nioh3Fix.asi", "dinput8.dll",
                        "Mods/StyleMeter/Nioh3StyleMeter.dll", "plugins/SomeOther.dll", "steam_api64.dll",
                        "Nioh3-old-asi-backup/x/Nioh3Training.asi", "Mods/X/Cool.asi.shrine-off"])
        self.assertEqual(m["third_party"], ["Nioh3Fix.asi", "plugins/SomeOther.dll"])
        self.assertEqual(m["duplicates"], [{"module": "Nioh3Engine.asi",
                                            "copies": ["Nioh3Engine.asi", "scripts/Nioh3Engine.asi", "update/Nioh3Engine.asi"]}])
        idx = ri.build_index([S("snapshot.txt", "  0x7ff 59000  F:\\Games\\Nioh_3\\Nioh3.exe\n  0x7ff 59000  F:\\Games\\Nioh_3\\Nioh3Engine.asi\n"
                                                "  0x7ff 59000  F:\\Games\\Nioh_3\\scripts\\Nioh3Engine.asi\n")])
        self.assertEqual(idx["modules"]["duplicates"][0]["copies"], ["Nioh3Engine.asi", "scripts/Nioh3Engine.asi"])

    def test_no_errors_gives_empty_tables(self):
        idx = ri.build_index([S("logs/x.log", "[01:00:00.000] all fine\n")])
        self.assertEqual(idx["mod_table"], [])
        self.assertTrue(all(r["errors"] == 0 for r in idx["area_table"]))

    def test_settings(self):
        self.assertEqual(self.idx["settings_changed"], [{"setting": "Perf.FileLinger", "value": "0", "default": "1",
                                                         "file": "configs/Performance/EngineFix/Nioh3EngineFix.ini"}])

    def test_crash_stalls_trimmed_files(self):
        self.assertEqual(self.idx["crash"]["count"], 1)
        self.assertEqual(self.idx["crash"]["latest"]["at"], "Nioh3.exe+0x382835")
        self.assertEqual(len(self.idx["stalls"]), 1)
        self.assertTrue(self.idx["trimmed"]["any"])
        self.assertEqual(self.idx["trimmed"]["files"], ["logs/Performance/EngineFix/Nioh3EngineFix.log"])
        f = next(x for x in self.idx["files"] if x["path"].endswith("Nioh3Jumpscare.log"))
        self.assertEqual((f["mod"], f["lines"], f["warnings"]), ("Jumpscare", 3, 2))

    def test_where_to_look_points_at_real_lines(self):
        srcs = {s.path: s for s in sample()}
        self.assertTrue(self.idx["where_to_look"])
        for w in self.idx["where_to_look"]:
            path, _, rng = w["ref"].rpartition(":")
            self.assertIn(path, srcs, w)
            self.assertGreaterEqual(int(rng.split("-")[0]), 1)

    def test_privacy(self):
        blob = json.dumps(self.idx) + ri.render_summary(self.idx)
        self.assertNotIn("Bob", blob)
        self.assertEqual(ri.redact("C:\\Users\\Bob\\x and /home/alice/y mail a.b@ex.com ip 192.168.10.20"),
                         "C:\\Users\\<user>\\x and /home/<user>/y mail <email> ip <ip>")
        self.assertEqual(ri.redact("game 3.0.2.0 driver 32.0.16.2147"), "game 3.0.2.0 driver 32.0.16.2147")

    def test_summary_is_short_and_complete(self):
        md = ri.render_summary(self.idx)
        self.assertLessEqual(len(md.splitlines()), 111)
        for want in ("| crash | 0 | 0 | 0 | 1 |", "## Counts by mod", "Engine Fix 2.0.28", "Game 3.00.02", "TRIMMED", "## Where to look", "StyleMeter needs MeterHost"):
            self.assertIn(want, md)

    def test_json_round_trip(self):
        self.assertEqual(json.loads(json.dumps(self.idx)), self.idx)


class Filter(unittest.TestCase):
    def test_area_filter_with_context(self):
        out = ri.filter_lines(sample(), area="stream", context=1)
        self.assertIn("logs/Performance/EngineFix/Nioh3EngineFix.log:3: [02:00:02.000] FileLinger: open failed for slot 7", out)
        self.assertIn("logs/Performance/EngineFix/Nioh3EngineFix.log-1- [02:00:00.000] Nioh3EngineFix 2.0.28 (built Dec 20 2026) - native port", out)
        self.assertFalse(any("Jumpscare" in l for l in out))

    def test_grep_file_all_around(self):
        out = ri.filter_lines(sample(), grep="spawn", context=0)
        self.assertEqual(out, ["logs/Mods/Jumpscare/Nioh3Jumpscare.log:2: [03:00:01.000] [jumpscare][warn][rush] spawn failed: boss table missing",
                               "logs/Mods/Jumpscare/Nioh3Jumpscare.log:3: [03:00:02.000] [jumpscare][warn][rush] spawn failed: boss table missing"])
        allj = ri.filter_lines(sample(), file="Nioh3Jumpscare", all_lines=True, context=0)
        self.assertEqual(len(allj), 3)
        ar_ = ri.around(sample(), "Nioh3Jumpscare.log:2", context=1)
        self.assertEqual([l.split(" ", 1)[0] for l in ar_], ["logs/Mods/Jumpscare/Nioh3Jumpscare.log-1-",
                                                             "logs/Mods/Jumpscare/Nioh3Jumpscare.log:2:",
                                                             "logs/Mods/Jumpscare/Nioh3Jumpscare.log-3-"])

    def test_other_areas_pointer(self):
        idx = ri.build_index(sample())
        note = ri.other_areas_note(idx, "stream")
        self.assertRegex(note, r"^\d+ other areas? ha(s|ve) errors: ")
        self.assertIn("crash", note)
        self.assertNotIn("stream", note)

    def test_area_settings(self):
        ini = {"c.ini": ri.parse_ini(INI)}
        got = {s["setting"] for s in ri.area_settings(ini, "stream")}
        self.assertEqual(got, {"Perf.FileLinger", "Perf.StreamAhead"})


if __name__ == "__main__":
    unittest.main()
