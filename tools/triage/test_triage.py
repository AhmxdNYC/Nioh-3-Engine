"""Offline tests for tools/triage (no network, no gh). The fixtures are synthetic: they copy the shapes of real reports
(issue record split into parts, crash issue, Mod Forge bundle, loaded-module list) with every value invented.
Run: python -I tools/triage/test_triage.py"""
import io
import json
import os
import sys
import tempfile
import unittest
import zipfile
from contextlib import redirect_stdout
from unittest import mock

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.normpath(os.path.join(HERE, "..", "..", "launcher", "shrine", "linux")))
sys.path.insert(0, HERE)
import report_index as ri  # noqa: E402
import triage  # noqa: E402
import triage_extra as tx  # noqa: E402
import triage_inputs as ti  # noqa: E402

FIX = os.path.join(HERE, "fixtures")


def load(name):
    with open(os.path.join(FIX, name), encoding="utf-8") as f:
        return json.load(f)


def write(path, data):
    with open(path, "wb") as f:
        f.write(data)


def bundle_report():
    rep = triage.Report()
    rep.label = "bundle"
    triage.add_folder(rep, os.path.join(FIX, "bundle"))
    return rep


class IssueParsing(unittest.TestCase):
    def test_player_record_joins_parts(self):
        rec, kind = ti.issue_record(load("issue_player.json"))
        self.assertEqual(kind, "player")
        self.assertEqual(rec["player_text"], "The assets show up very late.")
        self.assertIn("-- asset loading --", rec["snapshot"])

    def test_missing_part_is_not_a_crash(self):
        issue = load("issue_player.json")
        issue["comments"] = []
        rec, kind = ti.issue_record(issue)
        self.assertIsNone(rec)
        srcs, meta = ti.issue_sources(issue, 7)
        self.assertEqual(meta["player_text"], "The assets show up very late.")
        self.assertEqual([s.path for s in srcs], ["issue.md"])

    def test_player_sources_and_meta(self):
        srcs, meta = ti.issue_sources(load("issue_player.json"), 7)
        self.assertEqual([s.path for s in srcs], ["snapshot.txt", "events.log"])
        self.assertEqual(srcs[1].kind, "events")
        self.assertTrue(all("\t" in l for l in srcs[1].lines))
        self.assertEqual((meta["mod_version"], meta["engine_fix"]), ("2.0.90", "2.0.90"))
        perf = meta["settings"]["snapshot/Nioh3EngineFix.ini(perf line)"]
        self.assertEqual(perf["ExtraPerf"]["XLOD"], "1")
        self.assertEqual(perf["Tuning"]["FileLoadPrio_Stream"], "1")

    def test_crash_issue(self):
        srcs, meta = ti.issue_sources(load("issue_crash.json"), 8)
        self.assertEqual(meta["kind"], "crash")
        self.assertEqual(meta["crash"]["at"], "Nioh3.exe+0x1234ab")
        self.assertEqual(meta["crash"]["stack"][1], "Nioh3.exe+0x1234a0")
        self.assertEqual(meta["game_stamp"], "0x6B223E95")
        self.assertEqual(srcs[0].path, "crash.txt")
        self.assertIn("  ExampleFix.asi 22222222", srcs[0].text)
        self.assertEqual(meta["settings"]["crash-settings/BossRematch.ini"]["Spirit"]["SoulCoreForms"], "0")

    def test_asset_patterns(self):
        issue = {"body": "x", "comments": [{"body": "Private draft release `report-attachments`, assets "
                                                    "`report-7-00000000-000000000000.zip*`."}]}
        self.assertEqual(ti.issue_asset_patterns(issue), ["report-7-00000000-000000000000.zip"])

    def test_snapshot_settings_section(self):
        text = ("-- mod settings (Nioh3EngineFix.ini), comments removed --\n  [General]\n  Enabled = 1\n"
                "  AutoContinueLoad =1\n  [Patches]\n  FileLinger = 1\n-- next --\n  [Nope]\n  X = 1\n")
        got = ti.snapshot_settings(text)
        self.assertEqual(got, {"snapshot/Nioh3EngineFix.ini": {"General": {"Enabled": "1", "AutoContinueLoad": "1"},
                                                                "Patches": {"FileLinger": "1"}}})


class ZipSafety(unittest.TestCase):
    def _zip(self, d, members):
        p = os.path.join(d, "t.zip")
        with zipfile.ZipFile(p, "w") as z:
            for name, data in members:
                z.writestr(name, data)
        return p

    def test_rejects_escape(self):
        with tempfile.TemporaryDirectory() as d:
            for bad in ("../evil.txt", "/abs.txt", "C:/x.txt", "a/../../b.txt"):
                p = self._zip(d, [("ok.txt", "1"), (bad, "2")])
                with self.assertRaises(ValueError):
                    ti.safe_extract(p, os.path.join(d, "out-" + str(abs(hash(bad)))))
            self.assertFalse(os.path.exists(os.path.join(d, "evil.txt")))

    def test_extract_and_join_parts(self):
        with tempfile.TemporaryDirectory() as d:
            p = self._zip(d, [("logs/a.log", "[01:02:03.004] ASSETS: SLOW 0x1 type 0x2 82 ms\n"), ("report.txt", "r\n")])
            with open(p, "rb") as f:
                data = f.read()
            parts = []
            for i, chunk in enumerate((data[:100], data[100:]), 1):
                pp = os.path.join(d, "r.zip.part%dof2" % i)
                write(pp, chunk)
                parts.append(pp)
            joined = ti.join_parts(list(reversed(parts)), os.path.join(d, "j.zip"))
            self.assertEqual(ti.safe_extract(joined, os.path.join(d, "x")), ["logs/a.log", "report.txt"])

    def test_binary_files_skipped(self):
        with tempfile.TemporaryDirectory() as d:
            write(os.path.join(d, "a.dll"), b"MZ\x00\x00" * 10)
            write(os.path.join(d, "b.log"), b"x\n")
            srcs, _ = ti.folder_sources(d)
            self.assertEqual([s.path for s in srcs], ["b.log"])


class Bundle(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.rep = bundle_report()
        cls.idx = triage.build(cls.rep)

    def test_versions(self):
        v = self.idx["versions"]
        self.assertEqual((v["mod_pack"], v["mod_forge"], v["game_exe_stamp"], v["game_version"]),
                         ("2.0.90", "2.0.90", "6B223E95", "3.00.02"))

    def test_mods_and_skips(self):
        m = self.idx["mods"]
        self.assertTrue(m["StyleMeter"]["loaded"])
        self.assertFalse(m["Training"]["loaded"])
        self.assertEqual(m["EngineFix"]["hooks_missing"], 5)

    def test_crash_order_and_groups(self):
        self.assertTrue(self.idx["crash"]["latest"]["file"].endswith("20300104-115900.txt")
                        or self.idx["crash"]["latest"]["file"].endswith("crash-latest.txt"))
        g = tx.crash_groups(self.rep.sources)
        self.assertEqual(g[0]["at"], "Nioh3.exe+0xabc123")
        self.assertEqual(g[0]["count"], 1, "the -latest copy is the same text and counts once")
        self.assertIn("THE GAME", g[0]["verdict"])

    def test_settings_diff_uses_shipped_defaults(self):
        ch = {c["setting"]: c for c in self.idx["settings_changed"]}
        self.assertEqual(ch["General.AutoContinueLoad"]["default"], "0")
        self.assertNotIn("Patches.FileLinger", ch)

    def test_third_party_from_tree(self):
        third, dups = tx.module_findings(tx.game_modules(self.rep.sources, self.rep.listings))
        self.assertEqual([p for p, _ in third], ["ExampleFix.asi"])
        self.assertEqual(dups, {}, "backup folders are not loaded copies")

    def test_area_view_ends_with_other_areas(self):
        out = triage.area_view(self.rep, self.idx, "stream", 1, 200)
        self.assertIn("== area stream", "\n".join(out))
        self.assertTrue(out[-1].endswith("--all)") or out[-1] == "No other area has errors.")
        self.assertTrue(any(l.startswith("  Patches.FileLinger = 0  (default)") for l in out))


class Extras(unittest.TestCase):
    def test_duplicate_loader_and_third_party(self):
        with open(os.path.join(FIX, "snapshot_modules.txt"), encoding="utf-8") as f:
            text = f.read()
        mods = tx.game_modules([ri.Source("snapshot.txt", text, kind="snapshot")], {})
        third, dups = tx.module_findings(mods)
        self.assertEqual(dups["nioh3engine.asi"], ["Nioh3Engine.asi", "scripts/Nioh3Engine.asi", "update/Nioh3Engine.asi"])
        self.assertEqual(sorted(p for p, _ in third), ["ExampleProxy.asi", "plugins/ExampleHotkey.dll", "plugins/ExampleLoader.dll"])

    def test_loader_copy_wording(self):
        with open(os.path.join(FIX, "snapshot_modules.txt"), encoding="utf-8") as f:
            src = ri.Source("snapshot.txt", f.read(), kind="snapshot")
        f = "\n".join(tx.facts({}, [src], {}))
        self.assertIn("3 copies of Nioh3Engine.asi (only the one whose folder has Common\\Core.dll is active): "
                      "Nioh3Engine.asi (folder (game folder), has Common\\Core.dll); scripts/Nioh3Engine.asi (folder scripts); "
                      "update/Nioh3Engine.asi (folder update)", f)
        self.assertNotIn("hooks", f)
        idx = {"loader_copies": {"mapped": 2, "registered": 2, "active": "Nioh3Engine.asi", "inert": [r"scripts\Nioh3Engine.asi"],
                                 "unguarded": 0, "moved": [], "copies": [], "note": "", "refs": ["snapshot.txt:9"]}}
        f = tx.facts(idx, [src], {})
        i = f.index("2 copies of Nioh3Engine.asi (snapshot.txt:9)")
        self.assertEqual(f[i + 1:i + 3], ["  active Nioh3Engine.asi", "  inert  scripts\\Nioh3Engine.asi"])
        self.assertNotIn("only the one whose folder", "\n".join(f))
        old = {"loader_copies": {"mapped": 3, "registered": None, "active": None, "inert": [], "unguarded": 3, "moved": [],
                                 "copies": ["E:/G/Nioh3Engine.asi", "E:/G/scripts/Nioh3Engine.asi"], "note": "N", "refs": []}}
        f = tx.facts(old, [src], {})
        self.assertIn("  copy   E:/G/scripts/Nioh3Engine.asi (folder E:/G/scripts)", f)
        self.assertIn("  unguarded 3: N", f)
        self.assertEqual(tx.facts({"loader_copies": None}, [src], {}).count("3 copies"), 0)

    def test_is_ours(self):
        for n in ("Nioh3EngineFix.dll", "Nioh3CamKiProbe.dll", "Nioh3Engine.asi", "Core.dll", "Nioh3StyleMeter.dll"):
            self.assertTrue(tx.is_ours(n), n)
        for n in ("Nioh3Fix.asi", "ExampleProxy.asi", "BodyPartMask.dll"):
            self.assertFalse(tx.is_ours(n), n)

    def test_defaults_drop_conflicts_and_read_manifest_rows(self):
        d = tx.defaults_from_texts([("a.ini", "[General]\nEnabled = 1\nX = 2\n"), ("b.ini", "[General]\nEnabled = 0\n"),
                                    ("m/manifest.ini", "[Mod]\nName=S\n[Row]\nSection=StyleMeter\nKey=ShowMeter\nDefault=1\n")])
        self.assertEqual(d, {"General.X": "2", "StyleMeter.ShowMeter": "1"})

    def test_player_issue_index(self):
        srcs, meta = ti.issue_sources(load("issue_player.json"), 7)
        idx = ri.build_index(srcs, meta, {})
        self.assertEqual(idx["versions"]["game_version"], "3.00.01")
        self.assertEqual(idx["player_text"], "The assets show up very late.")

    def test_facts_are_hard_facts_only(self):
        rep = bundle_report()
        idx = triage.build(rep)
        f = "\n".join(rep.meta["_facts"])
        self.assertIn("Missing patterns: EngineFix 5", f)
        self.assertIn("Third-party modules: ExampleFix.asi", f)
        self.assertIn("Nioh3.exe+0xabc123 x1  THE GAME", f)
        self.assertNotIn("likely", f.lower())

    def test_redact(self):
        s = triage.redact(r"C:\Users\Someone\AppData x 76561198000000001 /home/bob/x")
        self.assertNotIn("Someone", s)
        self.assertNotIn("bob", s)
        self.assertIn("<steamid>", s)


class OneMod(unittest.TestCase):
    ALIASES = {"soulcores": r"\bsoul ?cores?\b", "stylemeter": r"\bstyle ?meter"}

    def test_mods_named_and_resolve(self):
        with mock.patch.object(tx, "mod_aliases", return_value=self.ALIASES):
            self.assertEqual(tx.mods_named("the Style Meter vanished after soul cores"), ["stylemeter", "soulcores"])
            self.assertEqual(tx.resolve_mod("soul cores", {}), "soulcores")
        self.assertEqual(tx.resolve_mod("Nioh3SoulCores", {}), "soulcores")
        self.assertEqual(tx.resolve_mod("style meter", {}), "stylemeter")
        self.assertEqual(tx.mods_named("x", {"mods_named": ["Jumpscare"]}), ["jumpscare"])

    def test_mod_view_on_bundle(self):
        rep = bundle_report()
        idx = triage.build(rep)
        out = "\n".join(triage.mod_view(rep, idx, "stylemeter", 0, 100))
        self.assertIn("== mod StyleMeter (area meters) ==", out)
        self.assertIn("loaded True", out)
        self.assertRegex(out, r"report\.txt:\d+:   OK      StyleMeter \(loaded \+ init \(7\)\)")
        out = "\n".join(triage.mod_view(rep, idx, "enginefix", 0, 100))
        self.assertIn("hooks found 0, missing 5", out)
        self.assertIn("Patches.FileLinger = 0  (default)", out)

    def test_overview_names_mod(self):
        srcs, meta = ti.issue_sources(load("issue_player.json"), 7)
        meta["player_text"] = "the style meter is gone"
        rep = triage.Report()
        rep.label, rep.sources, rep.meta = "t", srcs, meta
        idx = triage.build(rep)
        with mock.patch.object(tx, "mod_aliases", return_value=self.ALIASES):
            text = "\n".join(triage.overview(rep, idx))
        self.assertIn("Player names: stylemeter (--mod stylemeter)", text)
        self.assertIn("area        err  warn stall crash  lines   mod", text)


class Cli(unittest.TestCase):
    def run_cli(self, argv):
        buf = io.BytesIO()
        fake = mock.Mock()
        fake.buffer = buf
        with mock.patch.object(triage.sys, "stdout", fake):
            self.assertEqual(triage.main(argv), 0)
        return buf.getvalue().decode("utf-8")

    def test_issue_offline_overview_area_and_cache(self):
        issue = load("issue_player.json")
        with tempfile.TemporaryDirectory() as d, \
                mock.patch.object(triage, "_gh", return_value=json.dumps(issue)) as gh:
            out = self.run_cli(["7", "--scratch", d])
            self.assertIn("cache built", out)
            self.assertIn("Game exe 3.00.01 (stamp 6B1FC343), not the latest 3.00.02.", out)
            self.assertIn("Filters: --area", out)
            self.assertNotIn("ranked", out.lower())
            self.assertEqual(gh.call_args_list[0][0][0][:2], ["issue", "view"])
            self.assertNotIn("--comments", gh.call_args_list[0][0][0])
            runs = os.listdir(os.path.join(d, "7"))
            self.assertTrue(os.path.isfile(os.path.join(d, "7", runs[0], "issue.json")))
            out = self.run_cli(["7", "--area", "stream", "--scratch", d])
            self.assertIn("cache hit", out)
            self.assertEqual(gh.call_count, 1, "a second view reuses the downloaded run")
            self.assertIn("-- report sections (loading times, asset loading) --", out)
            self.assertIn("FileLinger: kept", out)
            self.assertIn("not in this report's settings", out)
            out = self.run_cli(["7", "--grep", "SLOW", "--scratch", d])
            self.assertIn("events.log:2:", out)
            self.run_cli(["7", "--fetch", "--scratch", d])
            self.assertEqual(gh.call_count, 2)
            self.assertEqual(len(os.listdir(os.path.join(d, "7"))), 2, "--fetch downloads into a new run folder")

    def test_folder_overview_mod_and_json(self):
        with tempfile.TemporaryDirectory() as d:
            out = self.run_cli([os.path.join(FIX, "bundle"), "--scratch", d])
            self.assertIn("Mods loaded (3): Diagnostics, EngineFix, StyleMeter", out)
            self.assertIn("crash", out)
            out = self.run_cli([os.path.join(FIX, "bundle"), "--mod", "Training", "--scratch", d])
            self.assertIn("status: off ([Mods] Training=0)", out)
            js = json.loads(self.run_cli([os.path.join(FIX, "bundle"), "--json", "--scratch", d]))
            self.assertIn("facts", js["triage"])
            self.assertEqual(js["versions"]["mod_pack"], "2.0.90")

    def test_fresh_dirs_never_reused(self):
        with tempfile.TemporaryDirectory() as d:
            a, b = triage.fresh_dir(d, "7"), triage.fresh_dir(d, "7")
            self.assertNotEqual(a, b)


if __name__ == "__main__":
    unittest.main()
