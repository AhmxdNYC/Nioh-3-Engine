r"""test_one_mod.py - a change inside one mod runs all that can notice it, and nothing is reused that is not proved the same.

    py -I tools\fastrel\tests\test_one_mod.py

The table is suites.json "one_mod", the planner fastrel.py one_mod() / build_jobs() / built_key(). Builds nothing."""
import ast
import importlib.util
import re
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
LINKS = re.compile(r"^(guard|matrix):|^build:link_check$")  # as in tools/arch/archlib/ask.py
NOT_A_LINK_CHECK = {"guard:new_mod"}  # tries the tools with a made-up extra mod; the links of the real mods are checked by all the others


def load(rel, name):
    p = ROOT / rel
    spec = importlib.util.spec_from_file_location(name, p)
    m = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(m)
    return m


fr = load("tools/fastrel/fastrel.py", "one_mod_fastrel")
SUITES = fr.load_json("suites.json")
TABLE = {k: v for k, v in SUITES["one_mod"].items() if not k.startswith("_")}
BY_ID = {s["id"]: s for s in SUITES["suites"]}
MODS = [m for m in fr.modules() if (ROOT / "mod" / m / "manifest.ini").is_file() and not m.startswith("tools/")]


def plan(*files, **more):
    info, jobs = fr.plan("", more.pop("full", False), files=list(files), **more)
    return info, {j.id: j for j in jobs}, {s["id"]: s for s in info["suites"]}


class Table(unittest.TestCase):
    maxDiff = None

    def test_entries(self):
        self.assertEqual(set(TABLE) - set(BY_ID), set(), "no such suite")
        for i, e in TABLE.items():
            self.assertTrue(set(e) in ({"reads", "why"}, {"args"}), i)
            if "why" in e:
                self.assertGreaterEqual(len(e["why"].split()), 5, i)
                self.assertNotIn("module", BY_ID[i], f"{i} runs only for its own mod anyway")
                for r in e["reads"]:
                    self.assertTrue(r in MODS or r.startswith(("has:", "says:", "changed:")), f"{i}: {r} is no mod")

    def test_no_link_check_is_left_out(self):
        self.assertEqual({i for i, e in TABLE.items() if LINKS.search(i) and "why" in e}, NOT_A_LINK_CHECK)

    # names a mod in made-up changed files only, never opens it
    NAMES_ONLY = {"release:fastrel-reuse"}

    def test_a_suite_that_opens_a_mod_reads_it(self):
        """a suite whose test opens a file of a mod (mod/<folder>/ in its code, not in a comment) has that mod in its reads"""
        way = re.compile(r"""\bmod["']?\s*[/\\,]+\s*["']?(\w+)|parents\[\d\] / "(\w+)\"""")
        bad, seen = [], 0
        for i, e in TABLE.items():
            if "why" not in e or i in self.NAMES_ONLY:
                continue
            for c in BY_ID[i]["cmd"]:
                at = ROOT / BY_ID[i].get("cwd", ".") / c
                for p in at.glob("*.cs") if at.is_dir() else [q for q in (at, at.with_name(at.name + ".py")) if q.suffix == ".py" and q.is_file()]:
                    text = p.read_text(encoding="utf-8-sig")
                    code = re.sub(r"//[^\n]*", "", text) if p.suffix == ".cs" else ast.unparse(NoText().visit(ast.parse(text)))
                    named = {x for m in way.finditer(code) for x in m.groups() if x} | {m for m in MODS if p.suffix == ".cs" and re.search(rf'\bmod\("{m}"|"\w+={m}"', code)}
                    seen += len(named & set(MODS))
                    bad += [f"{i}: {p.name} opens mod/{m}/, add it to its reads" for m in sorted(named & set(MODS) - set(e["reads"]))]
        self.assertEqual(bad, [])
        self.assertGreater(seen, 10, "the search finds nothing any more")


class NoText(ast.NodeTransformer):
    """without the strings that are comments"""
    def visit_Expr(self, n):
        return ast.Expr(ast.Constant(0)) if isinstance(n.value, ast.Constant) else self.generic_visit(n)


class Plan(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        """what a build reads does not change while this runs: look once"""
        read, stamps = {m: fr.module_inputs(m, b) for m, b in fr.modules().items()}, {m: fr.stamp_inputs(b) for m, b in fr.modules().items()}
        cls.real = fr.module_inputs, fr.stamp_inputs
        name = lambda b: b.parent.relative_to(ROOT / "mod").as_posix()
        fr.module_inputs, fr.stamp_inputs = lambda m, b: read[m], lambda b: stamps[name(b)]

    @classmethod
    def tearDownClass(cls):
        fr.module_inputs, fr.stamp_inputs = cls.real

    def test_every_mod(self):
        for m in MODS:
            with self.subTest(m):
                info, jobs, says = plan(f"mod/{m}/manifest.ini")
                self.assertEqual((info["one_mod"], info["full"]), (m, ""))
                self.assertIn("build:" + m, jobs)
                links = {i for i in BY_ID if LINKS.search(i)} - NOT_A_LINK_CHECK
                self.assertEqual(links - set(jobs), set(), "a link check is left out")
                own = {i for i, s in BY_ID.items() if s.get("module") == m and s.get("in_build_of") != m}
                self.assertEqual(own - set(jobs), set(), "a test of the mod itself is left out")
                reads = {i for i, e in TABLE.items() if m in e.get("reads", ()) and BY_ID[i].get("in_build_of") != m and BY_ID[i].get("always")}
                self.assertEqual(reads - set(jobs), set())
                self.assertEqual(jobs["forge:one_manifest"].cmd[-1], m)
                name = re.search(r"(?m)^Name=(\w+)", (ROOT / "mod" / m / "manifest.ini").read_text(encoding="utf-8"))[1]
                cmd = jobs["matrix:mods"].cmd
                self.assertIn(name, cmd[cmd.index("--only"):])
                self.assertEqual(set(BY_ID) - set(says), set())
                for s in says.values():
                    self.assertTrue(len(s["why"].split()) > 1 and s["runs"] == (s["id"] in jobs or "as a part of building" in s["why"]) or "not built" in s["why"], s)

    def test_usual_plan_for_the_rest(self):
        a = "mod/combatcolors/manifest.ini"
        for files, more in (([a, "mod/weather/manifest.ini"], {}), ([a, "mod/shared/n3manifest.h"], {}), ([a, "tools/modlist.py"], {}), ([a, "docs/x.md"], {}),
                            (["mod/combatcolors/ship.ini"], {}), (["mod/tools/menu/manifest.ini"], {}), (["mod/common/combo_calc.h"], {}), (["mod/nothing/manifest.ini"], {}),
                            ([a], dict(full=True)), ([a], dict(forge=True)), ([], {})):
            info, jobs, says = plan(*files, **more)
            self.assertEqual(info["one_mod"], "", files)
            whys = {e["why"] for e in TABLE.values() if "why" in e}
            self.assertEqual([s["id"] for s in says.values() if s["why"] in whys - {fr.why_off(dict(when="launcher"))}], [], files)
            self.assertNotIn("--only", jobs["matrix:mods"].cmd if "matrix:mods" in jobs else [])

    def test_a_new_or_renamed_mod_is_no_small_change(self):
        a, mods = "mod/combatcolors/manifest.ini", fr.modules()
        now = (ROOT / a).read_text(encoding="utf-8")
        self.assertEqual(fr.one_mod([a], mods, lambda p: now.replace("Help=", "Help=Once ").replace("Description=", "Description=Old ")), "combatcolors")
        for old in (None, now.replace("Name=CombatColors", "Name=Colors"), now.replace("DisplayName=", "DisplayName=The "), now.replace("Combo=StyleMeter", "Combo=Weather"),
                    now.replace("Uses=Reports,", "Uses="), now.replace("Order=", "Order=1")):
            self.assertEqual(fr.one_mod([a], mods, lambda p: old), "")

    def test_a_suite_nobody_wrote_down_runs(self):
        more = dict(SUITES, suites=SUITES["suites"] + [dict(id="new:suite", cmd=["{py}"], watch=["mod/"])])
        says = {}
        jobs = fr.build_jobs(fr.modules(), {"weather"}, more, ["mod/weather/manifest.ini"], False, False, "weather", says)
        self.assertIn("new:suite", {j.id for j in jobs})
        self.assertEqual(says["new:suite"], (True, fr.shown_name("weather") + " changed"))

    def test_every_shipped_dll_has_its_module(self):
        made = {f for files in fr.built_files(fr.modules()).values() for f in files}
        self.assertEqual({fr.rel(Path(p)) for p in fr.release_sources().values() if Path(p).suffix in (".dll", ".asi")} - made, set())

    def test_mix_cases(self):
        c = fr.mix_cases({"combatcolors"})
        self.assertEqual(c[0], "CombatColors")
        for x in ("no-dll:StyleMeter", "gone:StyleMeter", "off:StyleMeter", "tool:Menu", "tool-gone:Combat"):
            self.assertIn(x, c)
        self.assertIn("no-dll:CombatColors", fr.mix_cases({"stylemeter"}), "the partner that names it counts too")

    def test_single_mod_release_only_builds_that_mod_and_runs_its_combos(self):
        """A full release of a single mod (with release/VERSION, notes, patchnotes.dat, and Version=-only manifest bumps)
        must build ONLY that 1 mod, reuse Linux Mod Forge, and run its combo/partner mix cases."""
        def fake_old(p):
            fp = ROOT / p
            if not fp.is_file():
                return None
            txt = fp.read_text(encoding="utf-8", errors="replace")
            if p.endswith("/manifest.ini") and p in (
                "mod/Nioh3EngineFix/manifest.ini", "mod/tools/menu/manifest.ini", "mod/tools/reports/manifest.ini"
            ):
                return re.sub(r"(?m)^Version=\S+", "Version=2.0.27", txt)
            return txt

        rel_meta = [
            "release/VERSION",
            "release/notes-v2.0.29.md",
            "release/patch_notes.json",
            "mod/tools/menu/patchnotes.dat",
            "mod/Nioh3EngineFix/manifest.ini",
            "mod/tools/menu/manifest.ini",
            "mod/tools/reports/manifest.ini",
        ]
        # 1. Code edit in weather + full release bookkeeping -> ONLY weather built!
        info, jobs, _ = plan("mod/weather/weather.c", *rel_meta, forge=False, release_one_mod=True, old_text=fake_old)
        self.assertEqual(info["one_mod"], "weather")
        self.assertEqual(info["affected"], ["weather"])
        self.assertEqual(info["forge"]["linux"], "reuse")
        self.assertNotIn("EngineFix:test_no_testkit", jobs)
        self.assertNotIn("reports:our_modules", jobs)
        self.assertNotIn("triage:test_triage", jobs)
        self.assertIn("--only", jobs["matrix:mods"].cmd)

        # 2. Combo mod (combatcolors, Combo=StyleMeter) + full release bookkeeping -> ONLY combatcolors built, StyleMeter combo checked!
        info2, jobs2, _ = plan("mod/combatcolors/manifest.ini", *rel_meta, forge=False, release_one_mod=True, old_text=fake_old)
        self.assertEqual(info2["one_mod"], "combatcolors")
        self.assertEqual(info2["affected"], ["combatcolors"])
        cmd2 = jobs2["matrix:mods"].cmd
        self.assertIn("--only", cmd2)
        self.assertIn("CombatColors", cmd2)
        self.assertIn("no-dll:StyleMeter", cmd2)
        self.assertIn("matrix:row_rules", jobs2)


class Reuse(unittest.TestCase):
    """two checkouts of a made-up repo"""
    def setUp(self):
        t = tempfile.TemporaryDirectory(ignore_cleanup_errors=True)
        self.addCleanup(t.cleanup)
        self.a, self.b = Path(t.name).resolve() / "a", Path(t.name).resolve() / "b"
        self.files = {"mod/one/build.bat": "cl one.c\n", "mod/one/one.c": "1\n", "mod/two/build.bat": "cl two.c\n", "mod/two/two.c": '#include "../shared/s.h"\n',
                      "mod/three/build.bat": "py -I gen.py\ncl three.c\n", "mod/three/gen.py": "open('../one/one.c')\n", "mod/three/three.c": "3\n", "mod/shared/s.h": "s\n", "mod/tests/t.py": "t\n",
                      ".gitignore": "build/\n*.asi\n"}
        for f, text in self.files.items():
            (self.a / f).parent.mkdir(parents=True, exist_ok=True)
            (self.a / f).write_text(text, newline="\n")
        for c in (["init", "-q"], ["add", "-A"], ["commit", "-q", "-m", "x"], ["worktree", "add", "-q", "--detach", str(self.b)]):
            subprocess.run(["git", "-c", "user.name=t", "-c", "user.email=t@example.invalid", "-c", "commit.gpgsign=false", "-c", "core.hooksPath=none", *c], cwd=self.a, check=True, capture_output=True)
        self.old = fr.ROOT, fr.release_sources
        fr.release_sources = lambda: {"one.dll": fr.ROOT / "mod/one/one.asi", "one.ini": fr.ROOT / "mod/one/one.c", **{f"{m}.dll": fr.ROOT / f"mod/{m}/build/{m}.dll" for m in ("two", "three")}}
        self.at(self.a)
        for m in ("one", "two", "three"):
            (self.a / f"mod/{m}/build").mkdir()
            self.dll(m).write_text(m)
        self.build(self.a, "one", "two", "three")

    def tearDown(self):
        fr.ROOT, fr.release_sources = self.old

    def at(self, top):
        fr.ROOT = top

    def dll(self, m):
        return self.a / ("mod/one/one.asi" if m == "one" else f"mod/{m}/build/{m}.dll")  # one of ours is built beside its sources

    def build(self, top, *names, status="PASS", before=None):
        self.at(top)
        jobs = [fr.Job("build:" + m, [], kind="build") for m in names]
        for j in jobs:
            j.status = status
        fr.record_built(jobs, fr.modules(), before or fr.tree_state())

    def found(self):
        self.at(self.b)
        mods = fr.modules()
        return set(fr.find_built(set(mods), mods, {m: fr.module_inputs(m, p) for m, p in mods.items()}))

    def edit(self, f, text="new\n"):
        (self.b / f).write_text(text, newline="\n")

    def test_same_sources(self):
        self.assertEqual(self.found(), {"one", "two", "three"})
        for f, text in self.files.items():
            (self.b / f).write_text(text, newline="\r\n")  # line endings are no change
        self.assertEqual(self.found(), {"one", "two", "three"})
        fr.take_built({"two": self.a})
        self.assertEqual((self.b / "mod/two/build/two.dll").read_text(), "two")
        self.assertEqual(fr.find_built({"two"}, fr.modules(), {"two": fr.module_inputs("two", fr.modules()["two"])}), {"two": self.b}, "now it is here")

    def test_changed_sources(self):
        self.edit("mod/tests/t.py")
        self.assertEqual(self.found(), {"one", "two", "three"}, "a test makes no DLL")
        self.edit("mod/two/two.c")
        self.assertEqual(self.found(), {"one", "three"})
        self.edit("mod/one/one.c")
        self.assertEqual(self.found(), set(), "a build script of the third one names the first")

    def test_shared_code(self):
        for f in ("mod/shared/s.h", "mod/shared/new.h"):
            self.edit(f)
            self.assertEqual(self.found(), set(), f)

    def test_changed_or_half_built_file(self):
        self.dll("one").write_text("other")
        self.assertEqual(self.found(), {"two", "three"})
        (self.a / "build/fastrel/built.json").unlink()
        self.build(self.a, "one", status="FAIL")
        self.build(self.a, "two", before={**fr.tree_state(), "mod/two/two.c": "edited while it was built"})
        self.assertEqual(self.found(), set())

    def test_copy_is_proved(self):
        self.found()
        self.dll("one").write_text("other")
        with self.assertRaises(SystemExit):
            fr.take_built({"one": self.a})


class OneManifest(unittest.TestCase):
    """release/check_one_mod.py on a made-up mod"""
    ROW = "[Row]\nType={}\nLabel={}\nSection=S\nKey={}\nDefault=0\nItems=Off\n"

    def bad(self, rows):
        c = load("release/check_one_mod.py", "one_mod_check")
        with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as t:
            top = Path(t).resolve()
            (top / "mod/made_up").mkdir(parents=True)
            (top / "mod/made_up/manifest.ini").write_text("[Mod]\nName=MadeUp\nDll=Nioh3MadeUp.dll\nIni=Nioh3MadeUp.ini\n" + rows)
            c.ROOT = top
            mods = [c.gen_modules.read_module(top / "mod/made_up/manifest.ini", top)]
            (top / "game").mkdir()
            c.game_folder(top / "game", mods)
            return c.shown(top / "game", mods, ["made_up"])

    def test_rows(self):
        good = self.ROW.format("color", "Glow", "Glow") + self.ROW.format("toggle", "On", "On")
        self.assertEqual(self.bad(good), [])
        for wrong, says in ((self.ROW.format("colour", "Edge", "Edge"), "0 times"), (self.ROW.format("color", "", "Edge"), "0 times"), (self.ROW.format("toggle", "Again", "On"), "2 times")):
            self.assertTrue(any(says in b for b in self.bad(good + wrong)), wrong)


if __name__ == "__main__":
    unittest.main()
