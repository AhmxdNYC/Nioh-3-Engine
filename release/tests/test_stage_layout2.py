"""stage_layout2 -> install_mod -> updater, end to end on fixture bytes (#197332). py release/tests/test_stage_layout2.py"""
import importlib.util
import io
import json
from pathlib import Path
import re
import sys
import tarfile
import tempfile
import unittest
import zipfile

REL = Path(__file__).resolve().parents[1]


def load(name, path):
    spec = importlib.util.spec_from_file_location(name, path)
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


st = load("stage_layout2", REL / "stage_layout2.py")
im = load("install_mod", REL / "install_mod.py")
sys.path.insert(0, str(REL.parent / "tools" / "updater"))
import updater as up  # noqa: E402
sys.path.insert(0, str(REL))
import clean_install as ci  # noqa: E402


class StageLayout2(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.root = Path(self.tmp.name)
        self.src = {}
        for rel in st.SOURCES:
            p = self.root / "built" / rel
            p.parent.mkdir(parents=True, exist_ok=True)
            if rel.endswith("Nioh3SoulCores.dll"):
                data = b"SoulCoreForms Crouch cancel%s sc"
            else:
                data = b"built " + rel.encode()
            p.write_bytes(data)
            self.src[rel] = p

    def test_every_install_file_has_a_source_or_is_optional(self):
        self.assertEqual(set(st.SOURCES) | set(st.OPTIONAL), set(im.FILES))

    def test_drift_guard_kmods_and_manifests_in_sync(self):
        """Single-source-of-truth drift guard: n3modlist.h kMods[] + mod/*/manifest.ini vs install_mod & stage_layout2."""
        repo = REL.parent
        modlist = (repo / "mod/shared/n3modlist.h").read_text(encoding="utf-8")
        kmods = [(n, r.replace("\\\\", "/")) for n, r in re.findall(r'\{L"(\w+)", L"([^"]+)"\}', modlist)]
        self.assertTrue(kmods)
        # hidden tools (Mods/Tools/<Name>/, manifest Tool=1) are loaded by the tool loader, not kMods[]
        mods = [m for m in im.MODULES if not m[1].startswith("Mods/Tools/")]
        self.assertEqual(kmods, mods, "install_mod.MODULES drifted from mod/shared/n3modlist.h kMods[]")
        for mod_name, dll_rel in kmods:
            self.assertIn(dll_rel, st.SOURCES, f"stage_layout2.SOURCES missing {mod_name} ({dll_rel})")
            self.assertIn(dll_rel, im.FILES, f"install_mod.FILES missing {mod_name} ({dll_rel})")
        # Every shipped mod/<dir>/manifest.ini in the repo must be staged and listed in install_mod.FILES. "Ship=0" in the ship.ini
        # beside it: a developer module, which must be in neither (the equality below).
        def ships(manifest):
            ship = manifest.with_name("ship.ini")
            return not (ship.is_file() and re.search(r"^Ship=0\s*$", ship.read_text(encoding="utf-8"), re.M))
        repo_manifests = sorted(p.relative_to(repo).as_posix() for p in [*(repo / "mod").glob("*/manifest.ini"),
                                                                          *(repo / "mod").glob("tools/*/manifest.ini")] if ships(p))
        self.assertGreaterEqual(len(repo_manifests), 6)
        staged_manifests = {
            rel: src.relative_to(repo).as_posix()
            for rel, src in st.SOURCES.items()
            if rel.endswith("/manifest.ini")
        }
        self.assertEqual(sorted(staged_manifests.values()), repo_manifests,
                         "stage_layout2.SOURCES manifest.ini set drifted from mod/*/manifest.ini")
        for rel in staged_manifests:
            self.assertIn(rel, im.FILES, f"install_mod.FILES missing {rel}")
            self.assertFalse(im.is_player_ini(rel), f"{rel} must not be treated as a preserved player INI")
        self.assertNotIn("manifest.ini", im.LEGACY)
        # Flat GitHub release asset names must be 100% unique across all install_mod.FILES.
        asset_names = [st.asset_name(rel) for rel in im.FILES]
        self.assertEqual(len(asset_names), len(set(asset_names)), "Duplicate flat asset_name in install_mod.FILES")

    def test_bosses_tool_table_is_trainings_arena_table(self):
        """The Bosses tool's boss table ships from the one generated arena table (tools/auto_arena.py), so it cannot drift."""
        tool = st.SOURCES["Mods/Tools/Bosses/Nioh3Bosses.tsv"]
        training = REL.parent / "mod/Nioh3Training/Nioh3Training_arenas.tsv"
        self.assertEqual(tool.resolve(), training.resolve())
        self.assertEqual(tool.read_bytes(), training.read_bytes())
        self.assertIn("Mods/Tools/Bosses/Nioh3Bosses.tsv", im.FILES)
        man = (REL.parent / "mod/tools/bosses/manifest.ini").read_text(encoding="utf-8")
        self.assertIn("Tool=1", man)

    def test_bosses_tool_ships_the_catalogue_it_serves(self):
        """The boss catalogue all three boss mods ask the Bosses tool for (bosses v4) is Boss Rush's source file, shipped
        in the tool's folder only; the users open no file of another module and ship no copy."""
        rel = "Mods/Tools/Bosses/Nioh3Bosses_catalog.tsv"
        self.assertEqual(st.SOURCES[rel].resolve(), (REL.parent / "mod/bossrush/Nioh3BossRematch_bosses.tsv").resolve())
        self.assertIn(rel, im.FILES)
        for copy in ("Mods/BossRematch/Nioh3BossRematch_bosses.tsv", "Mods/BossRush/Nioh3BossRush_bosses.tsv", "Mods/BossRush/Nioh3BossRush_arenas.tsv", "Mods/Training/Nioh3Training_arenas.tsv"):
            self.assertNotIn(copy, im.FILES)
        self.assertFalse(im.is_player_ini(rel))
        self.assertIn("Nioh3Bosses_catalog.tsv", (REL.parent / "mod/tools/bosses/bosses.c").read_text(encoding="utf-8"))
        for src in ("mod/training/menu/training_pages.cpp", "mod/training/menu/tr_pages.h", "mod/common/boss_run/bossrush_state.h"):
            text = (REL.parent / src).read_text(encoding="utf-8")
            self.assertNotIn(".tsv\"", text, src)
            for bad in ("Nioh3Bosses", "Nioh3BossRematch_", "N3ModDir", "BossRematch\\\\"):
                self.assertNotIn(bad, text, src)

    def test_player_data_goes_where_the_mods_read_it(self):
        """Every file taken along lands under a name its own module opens (no mod looks for its old data anywhere else)."""
        where = {"StyleMeter": "style_meter", "BossRush": "bossrush", "Roguelike": "roguelike", "Training": "training", "Combat": "tools/combat", "Bosses": "tools/bosses"}
        for dst in {d for _, d in ci.DATA}:
            mod, name = dst.split("/")[-2:]
            src = "".join(p.read_text(encoding="utf-8", errors="replace") for p in (REL.parent / "mod" / where[mod]).rglob("*")
                          if p.suffix in (".h", ".cpp", ".c") and "tests" not in p.parts)
            self.assertIn(name + '"', src, dst)

    def test_the_menu_arrives_with_its_settings_file(self):
        """Fresh install: DLL, manifest and Nioh3Menu.ini are in Mods/Tools/Menu, in the full layout (2.0.28: the ini was never installed)."""
        out = self.root / "out"
        st.stage(out, self.src)
        menu = out / "Mods/Tools/Menu"
        self.assertEqual(sorted(p.name for p in menu.iterdir()), ["Nioh3Menu.dll", "Nioh3Menu.ini", "manifest.ini", "patchnotes.dat"])
        for n in ("Nioh3Menu.dll", "Nioh3Menu.ini", "manifest.ini", "patchnotes.dat"):
            self.assertIn("Mods/Tools/Menu/" + n, im.FILES)
        ini = REL.parent / "mod/tools/menu"
        self.assertEqual({st.SOURCES[f"Mods/Tools/Menu/{n}"] for n in ("Nioh3Menu.ini", "manifest.ini")}, {ini / "Nioh3Menu.ini", ini / "manifest.ini"})

    def test_trips_tool_has_its_own_data(self):
        """Rule 13: the Trips tool reads its own arena table / BGM list (the same sources as Training's copies), never Training's folder."""
        for name in ("arenas", "bgm"):
            tool = st.SOURCES[f"Mods/Tools/Trips/Nioh3Trips_{name}.tsv"]
            training = REL.parent / f"mod/Nioh3Training/Nioh3Training_{name}.tsv"
            self.assertEqual(tool.resolve(), training.resolve())
            self.assertIn(f"Mods/Tools/Trips/Nioh3Trips_{name}.tsv", im.FILES)

    def test_tools_ship_their_own_boss_tables_and_never_read_trainings(self):
        """Audit #26 (coordinator sign-off): a tool never reads a mod's files. The Bosses and Combat tools each ship their own boss
        table from the one generated arena table, in the installer / updater list (install_mod.FILES), and their code opens only it."""
        training = REL.parent / "mod/Nioh3Training/Nioh3Training_arenas.tsv"
        for rel in ("Mods/Tools/Bosses/Nioh3Bosses.tsv", "Mods/Tools/Combat/Nioh3Combat_bosses.tsv"):
            self.assertEqual(st.SOURCES[rel].resolve(), training.resolve(), rel)
            self.assertIn(rel, im.FILES, rel)
            self.assertFalse(im.is_player_ini(rel), rel)
        for src in ("mod/tools/bosses/bosses_game.h", "mod/tools/combat/combat_rush.h"):
            text = (REL.parent / src).read_text(encoding="utf-8")
            self.assertNotIn('Nioh3Training_arenas.tsv"', text, src)
        bat = (REL.parent / "mod/tools/bosses/build.bat").read_text(encoding="utf-8")
        self.assertNotIn("Nioh3Training", bat)

    def test_stage_installs_and_manifest_validates(self):
        files = st.collect(sources=self.src)
        out = self.root / "pkg"
        sums = st.stage(out, files)
        game, saves = self.root / "game", self.root / "saves"
        game.mkdir(); saves.mkdir()
        (game / "Nioh3.exe").write_bytes(b"game")
        (game / "Nioh3EngineFix.asi").write_bytes(b"layout 1")
        (game / "Nioh3EngineFix.ini").write_bytes(b"MY SETTINGS")
        (game / "Mods/DpsMeter").mkdir(parents=True)
        (game / "Mods/DpsMeter/manifest.ini").write_bytes(b"old manifest")
        im.install(out, game, saves, self.root / "backups", running=lambda: False, fresh_ok=True)
        for rel in st.SOURCES:
            if rel.endswith(".ini") and rel.startswith("Performance/EngineFix/"):
                continue
            self.assertEqual((game / rel).read_bytes(), self.src[rel].read_bytes(), rel)
        self.assertEqual((game / "Performance/EngineFix/Nioh3EngineFix.ini").read_bytes(), b"MY SETTINGS")
        self.assertEqual((game / "Mods/DpsMeter/manifest.ini").read_bytes(), self.src["Mods/DpsMeter/manifest.ini"].read_bytes())
        self.assertFalse((game / "Nioh3EngineFix.asi").exists())
        m = st.manifest(sums, "2.0.0", "Layout 2", "https://example.invalid/download/v2.0.0")
        up.validate(json.loads(json.dumps(m)))
        self.assertTrue(all(f["url"].endswith("/" + st.asset_name(f["name"])) for f in m["files"]))

    def test_refuses_missing_module_and_stale_soul_cores(self):
        src = dict(self.src)
        del src["Mods/EnemyAI/Nioh3EnemyAI.dll"]
        with self.assertRaisesRegex(ValueError, "missing: Mods/EnemyAI"):
            st.collect(sources=src)
        self.src["Mods/SoulCores/Nioh3SoulCores.dll"].write_bytes(b"no forms Crouch cancel%s")
        with self.assertRaisesRegex(ValueError, "Nioh3SoulCores.dll has no SoulCoreForms"):
            st.collect(sources=self.src)
        self.src["Mods/SoulCores/Nioh3SoulCores.dll"].write_bytes(b"SoulCoreForms, no crouch cancel")
        with self.assertRaisesRegex(ValueError, "no crouch cancel trainer"):
            st.collect(sources=self.src)

    def test_refuses_non_empty_out(self):
        out = self.root / "pkg"
        out.mkdir()
        (out / "old").write_bytes(b"x")
        with self.assertRaisesRegex(ValueError, "not empty"):
            st.stage(out, st.collect(sources=self.src))


class Audit(unittest.TestCase):
    """stage_layout2.audit: a finished package against the manifests"""

    def setUp(self):
        packed = io.BytesIO()
        with zipfile.ZipFile(packed, "w") as z:
            z.writestr("__main__.py", "print(1)\n")

        def content(rel, src):
            if rel.endswith(st.ARCHIVES):  # the audit looks inside
                return packed.getvalue()
            return Path(src).read_bytes() if str(src).endswith((".ini", ".tsv", ".md", ".url")) else b"MZ\0built " + rel.encode()
        self.files = {rel: content(rel, src) for rel, src in st.SOURCES.items()}

    def wrong(self, player_inis=True, **change):
        files = dict(self.files)
        for name, data in change.get("add", {}).items():
            files[name] = data
        for name in change.get("drop", ()):
            del files[name]
        return "\n".join(st.audit(files, player_inis))

    def test_the_whole_layout_is_clean(self):
        self.assertEqual(self.wrong(), "")

    def test_missing_dll_ini_and_manifest(self):
        for name in ("Mods/Training/Nioh3Training.dll", "Mods/Training/Nioh3Training.ini", "Mods/DpsMeter/manifest.ini"):
            self.assertIn(f"missing: {name}", self.wrong(drop=[name]))

    def test_a_file_of_no_module_and_one_from_an_old_layout(self):
        self.assertIn("belongs to no module", self.wrong(add={"Mods/Training/extra.dll": b"MZ\0"}))
        for name in (next(iter(im.LEGACY)), next(iter(im.RETIRED)), next(iter(im.RELOCATED))):
            self.assertIn(f"left from an old layout: {name}", self.wrong(add={name: b"MZ\0"}))

    def test_another_tree_s_manifest(self):
        name = "Mods/DpsMeter/manifest.ini"
        self.assertIn("not this source tree's manifest", self.wrong(add={name: self.files[name] + b"\nVersion=0.0.1\n"}))

    def test_the_update_zip_leaves_the_settings_out(self):
        inis = [n for n in self.files if im.is_player_ini(n)]
        self.assertTrue(inis)
        self.assertEqual(self.wrong(False, drop=inis), "")
        self.assertIn("a settings file in the update zip", self.wrong(False))

    def test_a_test_or_build_file_also_inside_an_archive(self):
        self.assertIn("a test, dump or build file", self.wrong(add={"Mods/Training/Nioh3Training.pdb": b"x\0"}))
        buf = io.BytesIO()
        with tarfile.open(fileobj=buf, mode="w:gz") as t:
            info = tarfile.TarInfo("linux/test_shrine.py")
            info.size = 1
            t.addfile(info, io.BytesIO(b"x"))
        self.assertIn("Nioh3-Mod-Forge-Linux.tar.gz!linux/test_shrine.py", self.wrong(add={"Nioh3-Mod-Forge-Linux.tar.gz": buf.getvalue()}))

    def test_a_personal_path_and_a_key_in_text_and_in_a_dll(self):
        home = "C:\\Users\\" + "somebody" + "\\src\\a.cpp"  # in parts: this file is checked too
        dll = "Mods/Training/Nioh3Training.dll"
        for data in (home.encode(), home.encode("utf-16-le")):
            self.assertIn(dll, self.wrong(add={dll: b"MZ\0\0" + data + b"\0\0"}))
        self.assertIn("USER_GUIDE.md", self.wrong(add={"USER_GUIDE.md": home.encode()}))
        self.assertIn("USER_GUIDE.md", self.wrong(add={"USER_GUIDE.md": ("gh" + "p_" + "a1B2" * 9).encode()}))


if __name__ == "__main__":
    unittest.main()
