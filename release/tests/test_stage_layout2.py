"""stage_layout2 -> install_mod -> updater, end to end on fixture bytes (#197332). py release/tests/test_stage_layout2.py"""
import importlib.util
import json
from pathlib import Path
import re
import sys
import tempfile
import unittest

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
                data = b"SoulCoreForms Nioh3SoulCores_CcGet sc"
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
        self.assertGreaterEqual(len(kmods), 20)
        # hidden tools (Mods/Tools/<Name>/, manifest Tool=1) are loaded by the tool loader, not kMods[]
        mods = [m for m in im.MODULES if not m[1].startswith("Mods/Tools/")]
        self.assertEqual(kmods, mods, "install_mod.MODULES drifted from mod/shared/n3modlist.h kMods[]")
        for mod_name, dll_rel in kmods:
            self.assertIn(dll_rel, st.SOURCES, f"stage_layout2.SOURCES missing {mod_name} ({dll_rel})")
            self.assertIn(dll_rel, im.FILES, f"install_mod.FILES missing {mod_name} ({dll_rel})")
        # Every shipped mod/<dir>/manifest.ini in the repo must be staged and listed in install_mod.FILES.
        repo_manifests = sorted(p.relative_to(repo).as_posix() for p in [*(repo / "mod").glob("*/manifest.ini"),
                                                                          *(repo / "mod").glob("tools/*/manifest.ini")])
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
        training = st.SOURCES["Mods/Training/Nioh3Training_arenas.tsv"]
        self.assertEqual(tool.resolve(), training.resolve())
        self.assertEqual(tool.read_bytes(), training.read_bytes())
        self.assertIn("Mods/Tools/Bosses/Nioh3Bosses.tsv", im.FILES)
        man = (REL.parent / "mod/tools/bosses/manifest.ini").read_text(encoding="utf-8")
        self.assertIn("Tool=1", man)

    def test_trips_tool_has_its_own_data(self):
        """Rule 13: the Trips tool reads its own arena table / BGM list (the same sources as Training's copies), never Training's folder."""
        for name in ("arenas", "bgm"):
            tool = st.SOURCES[f"Mods/Tools/Trips/Nioh3Trips_{name}.tsv"]
            training = st.SOURCES[f"Mods/Training/Nioh3Training_{name}.tsv"]
            self.assertEqual(tool.resolve(), training.resolve())
            self.assertIn(f"Mods/Tools/Trips/Nioh3Trips_{name}.tsv", im.FILES)

    def test_tools_ship_their_own_boss_tables_and_never_read_trainings(self):
        """Audit #26 (coordinator sign-off): a tool never reads a mod's files. The Bosses and Combat tools each ship their own boss
        table from the one generated arena table, in the installer / updater list (install_mod.FILES), and their code opens only it."""
        training = st.SOURCES["Mods/Training/Nioh3Training_arenas.tsv"]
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

    def test_refuses_missing_module_and_stale_boss_rematch(self):
        src = dict(self.src)
        del src["Mods/EnemyAI/Nioh3EnemyAI.dll"]
        with self.assertRaisesRegex(ValueError, "missing: Mods/EnemyAI"):
            st.collect(sources=src)
        self.src["Mods/SoulCores/Nioh3SoulCores.dll"].write_bytes(b"no forms Nioh3SoulCores_CcGet")
        with self.assertRaisesRegex(ValueError, "Nioh3SoulCores.dll has no SoulCoreForms"):
            st.collect(sources=self.src)
        self.src["Mods/BossRematch/Nioh3BossRematch.dll"].write_bytes(b"no forms: S25 moved them to Soul Cores")
        self.src["Mods/SoulCores/Nioh3SoulCores.dll"].write_bytes(b"SoulCoreForms, no crouch cancel")
        with self.assertRaisesRegex(ValueError, "Nioh3SoulCores_CcGet"):
            st.collect(sources=self.src)

    def test_refuses_non_empty_out(self):
        out = self.root / "pkg"
        out.mkdir()
        (out / "old").write_bytes(b"x")
        with self.assertRaisesRegex(ValueError, "not empty"):
            st.stage(out, st.collect(sources=self.src))


if __name__ == "__main__":
    unittest.main()
