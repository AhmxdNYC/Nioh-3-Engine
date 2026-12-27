"""ReportIndex.cs (Windows Mod Forge) vs report_index.py / area_rules.py (the reference).

TableParity runs everywhere: it reads the C# tables out of launcher/forge-core/ReportIndex.cs, with what the mods declare in catalog.json
("reportAreas"), and compares them with area_rules.py.
BuildParity runs on Windows when csc.exe (.NET Framework 4) is present: it builds tests/reportindex_cli.cs + ReportIndex.cs,
runs both builders over one fixture (the sample() of test_report_index.py) and compares the indexes.

Run: python -m unittest -v test_reportindex_parity   (from launcher/shrine/linux)
"""
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import area_rules as ar  # noqa: E402
import report_index as ri  # noqa: E402
import test_report_index as tri  # noqa: E402

CS = os.path.join(HERE, "..", "..", "forge-core", "ReportIndex.cs")
CATALOG = os.path.join(HERE, "..", "..", "forge-core", "ModCatalog.cs")
SETTINGS = os.path.join(HERE, "..", "..", "forge-core", "SettingsCatalog.cs")
DECLARED = os.path.join(HERE, "..", "..", "..", "mod", "settings", "catalog.json")
CLI = os.path.join(HERE, "..", "tests", "reportindex_cli.cs")
FX = os.path.join(os.environ.get("WINDIR", r"C:\Windows"), "Microsoft.NET", "Framework64", "v4.0.30319")
CSC = os.path.join(FX, "csc.exe")


def _block(src, name):
    m = re.search(r"\b" + name + r"\s*=\s*(?:(?:\w+\()?new[ \[][^{]*)?\{", src)
    assert m, name
    i, depth, in_str, verb = m.end(), 1, False, False
    while depth:
        c = src[i]
        if in_str:
            if verb and c == '"' and src[i + 1:i + 2] == '"':
                i += 1
            elif not verb and c == "\\":
                i += 1
            elif c == '"':
                in_str = False
        elif c == '"':
            in_str, verb = True, src[i - 1] == "@"
        elif c == "{":
            depth += 1
        elif c == "}":
            depth -= 1
        i += 1
    return src[m.end():i - 1]


_STR = re.compile(r'@"((?:[^"]|"")*)"|"((?:[^"\\]|\\.)*)"')


def _strings(text):
    out = []
    for m in _STR.finditer(text):
        out.append(m.group(1).replace('""', '"') if m.group(1) is not None else bytes(m.group(2), "utf-8").decode("unicode_escape"))
    return out


def _entries(block):
    """Top-level '{ ... }' / 'new[] { ... }' entries of a table block, as raw texts."""
    out, depth, start, in_str, verb, i = [], 0, None, False, False, 0
    while i < len(block):
        c = block[i]
        if in_str:
            if verb and c == '"' and block[i + 1:i + 2] == '"':
                i += 1
            elif not verb and c == "\\":
                i += 1
            elif c == '"':
                in_str = False
        elif c == '"':
            in_str, verb = True, i > 0 and block[i - 1] == "@"
        elif c == "{":
            if depth == 0:
                start = i + 1
            depth += 1
        elif c == "}":
            depth -= 1
            if depth == 0:
                out.append(block[start:i])
        i += 1
    return out


def declared():
    """[(mod, area, {"settings": [...], "tags": [...], "words": [...]})] in the order of catalog.json"""
    with open(DECLARED, encoding="utf-8") as fh:
        return [(mod, area, says) for mod, d in json.load(fh).items() for area, says in d.get("reportAreas", {}).items()]


def own(area, what):
    return [w for _, a, says in declared() if a == area for w in says.get(what, [])]


def rule_parts(rule):
    """(the first words, the rest) of a TAG_RULES regex; the order of the words says nothing"""
    m = re.match(r"\^\((.*?)\)\\b", rule)
    return (sorted(m.group(1).split("|")), rule[m.end():]) if m else ([], rule)


def cs_tables():
    with open(CS, encoding="utf-8") as fh:
        src = fh.read()
    t = {}
    t["AREAS"] = []
    for e in _entries(_block(src, "Areas")):
        e = re.sub(r'" \+ Declared\("(\w+)", "(\w+)"\)\.First\(\) \+ "', lambda m: own(m.group(1), m.group(2))[0], e)
        t["AREAS"].append(tuple(_strings(e)))
    t["LEVEL_ALIASES"] = dict(tuple(_strings(e)) for e in _entries(_block(src, "LevelAliases")))
    t["MOD_AREA"] = dict(tuple(_strings(e)) for e in _entries(_block(src, "ModArea")))
    t["PLAYERLOG_KINDS"] = dict(tuple(_strings(e)) for e in _entries(_block(src, "PlayerlogKinds")))

    def rules(name):
        out = []
        for e in _entries(_block(src, name)):
            s = _strings(e)
            out.append((s[0], "".join(s[1:])))
        return out
    t["TAG_RULES"] = []
    for area, rule in rules("TagRules"):
        first, rest = rule_parts(rule)
        t["TAG_RULES"].append((area, sorted(first + [w.replace("*", r"\w*") for w in own(area, "tags")]), rest))
    t["ENGINEFIX_WORDS"] = [(w, area) for mod, area, says in declared() if mod == "Nioh3EngineFix" for w in says.get("words", [])]
    t["MOD_ALIASES"] = dict(tuple(_strings(e)) for e in _entries(_block(src, "ModAliases")))
    t["SECTION_AREA"] = [tuple(_strings(e)) for e in _entries(_block(src, "SectionArea"))]
    t["FIRST_PARTY"] = _strings(_block(src, "FirstParty"))
    switches = dict(tuple(_strings(e)) for e in _entries(_block(src, "Switches")))
    t["AREA_SETTINGS"] = {a[0]: sorted(own(a[0], "settings") + [s for area, s in switches.items() if area == a[0]]) for a in t["AREAS"]}
    t["GAME_BUILDS"] = {int(m.group(1), 16): m.group(2) for m in re.finditer(r'\{\s*0x([0-9A-Fa-f]+),\s*"([^"]+)"\s*\}', _block(src, "GameBuilds"))}
    t["GPU_VENDORS"] = dict(tuple(_strings(e)) for e in _entries(_block(src, "GpuVendors")))
    m = re.search(r'LatestGame\s*=\s*"([^"]+)"', src)
    t["LATEST_GAME"] = m.group(1) if m else None
    return t


class TableParity(unittest.TestCase):
    def test_tables_equal(self):
        t = cs_tables()
        self.assertEqual(t["AREAS"], [tuple(a) for a in ar.AREAS])
        self.assertEqual(t["LEVEL_ALIASES"], ar.LEVEL_ALIASES)
        self.assertEqual(t["MOD_AREA"], ar.OTHER_MOD_AREA)  # the modules: from their manifests (gen_modules.py)
        self.assertEqual(t["PLAYERLOG_KINDS"], ar.PLAYERLOG_KINDS)
        self.assertEqual(t["TAG_RULES"], [(a, *rule_parts(r)) for a, r in ar.TAG_RULES])
        self.assertEqual(t["ENGINEFIX_WORDS"], [tuple(r) for r in ar.ENGINEFIX_WORDS])
        self.assertEqual(t["MOD_ALIASES"], ar.OTHER_MOD_ALIASES)
        self.assertEqual(list(t["MOD_ALIASES"]), list(ar.OTHER_MOD_ALIASES))
        self.assertEqual(t["SECTION_AREA"], [tuple(r) for r in ar.SECTION_AREA])
        self.assertEqual(t["FIRST_PARTY"], ar.OTHER_FIRST_PARTY)
        self.assertEqual(t["AREA_SETTINGS"], {a: sorted(s) for a, s in ar.OTHER_AREA_SETTINGS.items()})
        self.assertEqual(t["GAME_BUILDS"], ar.GAME_BUILDS)
        self.assertEqual(t["GPU_VENDORS"], ar.GPU_VENDORS)
        self.assertEqual(t["LATEST_GAME"], ar.LATEST_GAME)


EXTRA = [  # beyond test_report_index.sample(): spam, Sites lines, events-free in-game style lines, odd stamps
    ri.Source("logs/Nioh3Training.log", "".join("[01:00:%02d.000] GPUOPT: VRS draw frame=%d i=1\n" % (i % 60, i) for i in range(1200)) +
              "[01:10:00.000] Sites FIGHT   6/6 resolved (moved vs v2.02: pattern scan)\n"
              "[01:10:00.000] Sites BOSSLOG 25/27 resolved\n"
              "[01:10:01.000] hook StageAreasObjectsReady 3B3A28 ok (x)\n"
              "[01:10:02.000] hook Foo 123456 failed (bytes differ)\n"),
    ri.Source("logs/Nioh3Fix.log", "[2026-12-20 02:57:03] [info] Nioh3Fix v0.0.6\n[2026-12-20 02:57:04] [error] could not open d3d12 hook\n"),
    ri.Source("configs/Mods/StyleMeter/manifest.ini", "[Module]\nName=StyleMeter\nRequires=MeterHost,Diagnostics\n"),
]


# Nioh3PlayerLog.txt (+ .old, a stray copy under Mods\Tools\PlayerLog\, the plugin's own .log): every KIND, the "| fps" tail,
# error words in a timeline line, a line that is not the player-log shape
_PL = ("12:00:00.000  +0       LOG  Nioh3 player log (human #122228): PAD = controller edges (no XInput: actions only)\n"
       "12:00:00.001  +1       SET  [Record] PlayerLog Nioh3EngineFix.asi none\n"
       "12:00:00.100  +100     PAD  down A  | 61 fps 16.4 ms\n12:00:00.300  +300     PAD  up   A  held 200 ms  | 61 fps 16.4 ms\n"
       "12:00:00.400  +400     ACT  0x61D7 -> 0x61D8 (prev ran 100 ms)  | 61 fps 16.4 ms\n12:00:00.500  +500     WPN  no player\n"
       "12:00:00.600  +600     HITSTOP  start  act 0x61D7  speed 0.30  | fps 80  tier 120  VRR armed 1  HitStopFix 1\n"
       "12:00:00.700  +700     SPD  slow 0x61D7 300 ms  anim 0.50x (min 0.40x)  step 1.00x  t 1.0 -> 2.0\n"
       "12:00:00.800  +800     SPDW 0x61D7  no read\n12:00:01.000  +1000    CLK  wall 1000 ms  game 990 ms  ratio 0.99  failed 3\n"
       "12:00:01.100  +1100    PADX not a kind, load failed\n")
PLAYERLOG = [ri.Source("logs/Nioh3PlayerLog.txt", _PL, trimmed=5000), ri.Source("logs/Nioh3PlayerLog.txt.old", _PL),
             ri.Source("logs/Mods/Tools/PlayerLog/Nioh3PlayerLog.txt", _PL),
             ri.Source("logs/Nioh3PlayerLog.log", "[12:00:00.000] PLAYERLOG: writing Nioh3PlayerLog.txt (pad XInputGetState)\n[12:00:00.001] PLAYERLOG: cannot open x - off\n")]


# Snapshot-only report (no logs/): sections, "===" rules, table rows, a bare [General] line, counters, headers, crash twins.
SNAP_ONLY = [
    ri.Source("report.txt",
              "Nioh 3 Mod Forge report\n==========\n-- loading times --\n  area 3 took 12.0 s, timeout 0, errors 0\n"
              "  load failed in table row\n-- asset loading --\n  P12 waits 4 dropped 0.0/frame\n  queue stalled: cannot read x\n"
              "-- performance --\n  stats/s GF: skipped 2 dropped 3\n  heartbeat late, error lines 0\n"
              "-- installed mods --\n  C:\\Games\\Nioh3\\Nioh3.exe\n  C:\\Games\\Nioh3\\scripts\\Nioh3Engine.asi missing\n"
              "  C:\\Games\\Nioh3\\Nioh3Engine.asi, OtherMod.asi (Nioh3Fix.asi)\n"
              "-- training session --\n  [Training] [01:15:34.067] FIGHT start: boss\n  [General]\n  STALL 5.0 s in load\n"
              "  no new crashes or missing files\n  the quick brown fox jumps over lazy dog\n-- who crashed\n  ReShade.dll+0x1234 failed\n"),
    ri.Source("crashes/Nioh3EngineFix-crash-latest.txt", "reason: twin\n  address: 0x1 = Nioh3.exe+0x10\n", mtime="2026-12-20T03:00:00Z"),
    ri.Source("crashes/Nioh3EngineFix-crash-20261220.txt",
              "reason: unhandled exception\n-- stack --\n==\n  at: Foo.dll+0x20\n  address: 0x7FF = Nioh3SoulCores.asi+0x99\n",
              mtime="2026-12-20T03:00:00Z"),
    ri.Source("crashes/Nioh3CrashReports/crash-1.txt", "reason: x\nfaulting module Bar.dll+0x5\n", mtime="2026-12-19T03:00:00Z"),
    ri.Source("logs/shrine-activity.log",
              "2026-12-20 01:57:22 [LAUNCH_RESULT] ok\n2026-12-20 01:58:00 [LAUNCH_FAIL] STALL in loader\n"
              "2026-12-20 01:58:01 [UPDATE_ERROR] update failed\n2026-12-20 01:58:02 [LAUNCH_CRASH] crash file written\n", kind="activity"),
]

EF_WORDS = [ri.Source("logs/Performance/EngineFix/Nioh3EngineFix.log",
                      "".join("[01:00:00.000] %s: value 1 failed\n" % w for w, _ in ar.ENGINEFIX_WORDS) +
                      "[01:00:00.000] HidPollX: pad lost\n[01:00:00.000] FgSomething: fail\n[01:00:00.000] Xanadu: missing\n"
                      "[01:00:00.000] Zzz: unknown word, error\n[01:00:00.000] STALL 3.0 s on load\n")]

TREE = ["Nioh3.exe", "Nioh3Engine.asi", "scripts\\Nioh3Engine.asi", "update/Nioh3Engine.asi", "dinput8.dll", "winmm.dll", "other.dll",
        "Mods/Foo/Foo.dll", "Mods/StyleMeter/Nioh3StyleMeter.asi", "plugins/Nioh3Fix.asi", "./scripts/ReShadeHelper.asi",
        "Nioh3-old-asi-backup/Nioh3Engine.asi", "n3bak/x/Nioh3Engine.asi", "backup2/Nioh3Engine.asi", "Mods/x/y.asi.shrine-off",
        "Performance/EngineFix/Nioh3EngineFix.asi", "data/thing.dll", "NOEXT", "Mods/Foo/Foo.DLL"]

# report #303: Nioh3Engine.asi copies (snapshot "loader:" line, "-- loaded modules --", loader log lines), old unguarded loaders
_LC_SNAP = ("loader:    3 copies of Nioh3Engine.asi registered (3 mapped), active F:\\G\\Nioh3Engine.asi; "
            "inert duplicate F:\\G\\scripts\\Nioh3Engine.asi; inert duplicate F:\\G\\update\\Nioh3Engine.asi; 1 older copy without the guard\n"
            "\n-- loaded modules --\n  0x1 1  F:\\G\\Nioh3.exe\n  0x2 2  F:\\G\\Nioh3Engine.asi\n"
            "  0x3 2  F:\\G\\scripts\\Nioh3Engine.asi\n  0x4 2  F:\\G\\update\\Nioh3Engine.asi\n")
_LC_LOG = ("12:00:00.000 [INF] Loader: Nioh3Engine loader, Core API 3\n"
           "12:00:00.001 [WRN] Loader: duplicate scripts\\Nioh3Engine.asi moved to Nioh3-old-asi-backup\\20261220-010000\\scripts\\Nioh3Engine.asi\n"
           "12:00:00.002 [WRN] Loader: inert duplicate F:\\G\\plugins\\Nioh3Engine.asi: Nioh3Engine.asi already runs from F:\\G\\Nioh3Engine.asi in this process\n"
           "12:00:00.003 [WRN] Loader: x mapped, no single-instance guard\n")
LOADER_CASES = [
    [ri.Source("report.txt", _LC_SNAP), ri.Source("logs/Nioh3Engine.log", _LC_LOG)],
    [ri.Source("report.txt", "loader:    2 copies of Nioh3Engine.asi mapped, no single-instance guard (loader before report #303)\n")],
    [ri.Source("report.txt", "-- loaded modules --\n  0x2 2  F:\\G\\Nioh3Engine.asi\n")],
    [ri.Source("report.txt", "-- loaded modules --\n  0x2 2  F:\\G\\Nioh3Engine.asi\n  0x3 2  F:\\G\\scripts\\Nioh3Engine.asi\n")],
    [ri.Source("crashes/Nioh3EngineFix-crash-1.txt", "reason: x\naddress:  0x1 = Nioh3SoulCores.asi+0x99\n" + _LC_SNAP, mtime="2026-12-20T01:00:00Z"),
     ri.Source("crashes/Nioh3EngineFix-crash-latest.txt", "reason: y\nloader:    1 copy of Nioh3Engine.asi registered (1 mapped)\n",
               mtime="2026-12-20T02:00:00Z")],
    [ri.Source("logs/Nioh3Engine.log", _LC_LOG), ri.Source("logs/Nioh3Training.log",
     "[02:00:05.000] CRASHREPORT: wrote x.txt (unhandled exception 0xC0000005)\n[02:00:05.000] CRASHUPLOAD: armed (share data 1)\n"
     "[02:00:05.000] CRASHUPLOAD: send failed, error 12002\n")],
]

@unittest.skipUnless(os.name == "nt" and os.path.isfile(CSC), "needs Windows + .NET Framework 4 csc.exe")
class BuildParity(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.mkdtemp(prefix="ri-parity-")
        cls.exe = os.path.join(cls.tmp, "ri.exe")
        shipped = os.path.join(cls.tmp, "ShippedMods.g.cs")
        subprocess.run([sys.executable, "-I", os.path.join(HERE, "..", "..", "..", "release", "gen_modules.py"), "--forge-cs", shipped], check=True)
        r = subprocess.run([CSC, "-nologo", "-out:" + cls.exe, "-r:" + os.path.join(FX, "System.Web.Extensions.dll"),
                            "-resource:" + os.path.abspath(DECLARED) + ",Shrine.catalog.json",
                            os.path.abspath(CS), os.path.abspath(CATALOG), shipped, os.path.abspath(SETTINGS), os.path.abspath(CLI)], capture_output=True, text=True)
        if r.returncode:
            raise AssertionError("csc failed:\n" + r.stdout + r.stderr)

    @classmethod
    def tearDownClass(cls):
        shutil.rmtree(cls.tmp, ignore_errors=True)

    def run_both(self, sources, meta, defaults):
        inp = os.path.join(self.tmp, "in.json")
        with open(inp, "w", encoding="utf-8") as fh:
            json.dump({"sources": [{"path": s.path, "text": s.text, "size": s.size, "mtime": s.mtime, "trimmed": s.trimmed, "kind": s.kind}
                                   for s in sources], "meta": meta, "defaults": defaults}, fh)
        out, md = os.path.join(self.tmp, "out.json"), os.path.join(self.tmp, "out.md")
        r = subprocess.run([self.exe, inp, out, md], capture_output=True, text=True)
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
        with open(out, encoding="utf-8") as fh:
            cs = json.load(fh)
        with open(md, encoding="utf-8") as fh:
            cs_md = fh.read()
        py = ri.build_index(sources, meta, defaults)
        return py, cs, ri.render_summary(py), cs_md

    def compare(self, py, cs):
        for k in ("areas", "area_table", "mod_table", "modules", "loader_copies", "errors", "error_groups_total", "mods", "versions", "files", "crash", "stalls",
                  "settings_changed", "area_settings", "trimmed", "where_to_look", "player_text", "via", "schema"):
            self.assertEqual(json.loads(json.dumps(py[k])), cs[k], k)
        self.assertEqual(list(py.keys()), list(cs.keys()))

    def test_sample(self):
        meta = {"player_text": "the assets load very late", "via": "test", "made_utc": "2026-12-20T00:00:00Z"}
        py, cs, py_md, cs_md = self.run_both(tri.sample(), meta, {"Perf.FileLinger": "1", "Perf.StreamAhead": "1.0"})
        self.compare(py, cs)
        self.assertEqual(py_md, cs_md)

    def test_sample_plus_extra(self):
        py, cs, py_md, cs_md = self.run_both(tri.sample() + EXTRA, {"limit_note": "cut to fit 10 MB"}, {})
        self.compare(py, cs)
        self.assertEqual(py_md, cs_md)
        self.assertTrue(any(f.get("noisy") for f in cs["files"]))
        self.assertEqual(cs["mods"]["Training"]["hooks_missing"], 3)

    def test_snapshot_only_sections_activity_crash(self):
        py, cs, py_md, cs_md = self.run_both(SNAP_ONLY, {"via": "test"}, {})
        self.compare(py, cs)
        self.assertEqual(py_md, cs_md)
        self.assertTrue(cs["modules"]["duplicates"] or cs["modules"]["third_party"])

    def test_enginefix_words(self):
        py, cs, py_md, cs_md = self.run_both(EF_WORDS, {}, {})
        self.compare(py, cs)
        self.assertEqual(py_md, cs_md)

    def test_tree_modules(self):
        py, cs, py_md, cs_md = self.run_both(tri.sample() + SNAP_ONLY, {"tree": TREE}, {})
        self.compare(py, cs)
        self.assertEqual(py_md, cs_md)
        self.assertTrue(cs["modules"]["duplicates"])
        self.assertIn("DUPLICATE", cs_md)

    def test_loader_copies(self):
        for case in LOADER_CASES:
            py, cs, py_md, cs_md = self.run_both(case, {}, {})
            self.compare(py, cs)
            self.assertEqual(json.loads(json.dumps(py["loader_copies"])), cs["loader_copies"])
            self.assertEqual(py_md, cs_md)
        cs_md = self.run_both(LOADER_CASES[0], {}, {})[3]
        self.assertIn("- Nioh3Engine.asi copies: 4; active F:\\G\\Nioh3Engine.asi; inert F:\\G\\scripts", cs_md)

    def test_playerlog(self):
        py, cs, py_md, cs_md = self.run_both(tri.sample() + PLAYERLOG, {}, {})
        self.compare(py, cs)
        self.assertEqual(py_md, cs_md)
        self.assertEqual({f["mod"] for f in cs["files"] if "PlayerLog" in f["path"]}, {"playerlog"})

    def test_lines_one_by_one(self):
        lines = [l for s in tri.sample() + EXTRA for l in s.lines] + [
            "[Training] [01:15:34.067] FIGHT start: boss", "  [12:00:00.000] [jumpscare][dbg][rush] x", "plain text, nothing failed=0",
            "[01:00:00.000] errors=0 dropped 0 but load failed", "user at C:\\Users\\Ann Lee\\x 10.0.0.12 a@b.co", "[General]",
            "stats/s GF: skipped 2", "the quick brown fox has failed now", "dropped 0.0/frame", "no new crashes", "0 error lines",
            "STALL 2.0 s", "[01:00:00.000] [W] STALL x", "Loader: missing = 3", "or missing", "(missing = 100)"]
        src = ri.Source("logs/lines.log", "\n".join(lines) + "\n")
        py, cs, _, _ = self.run_both([src], {}, {})
        self.compare(py, cs)


if __name__ == "__main__":
    unittest.main()
