"""gen_modules: a new mod folder reaches the installer and Mod Forge lists without an edit, and nothing else does.
py release/tests/test_gen_modules.py"""
import importlib.util
from pathlib import Path
import re
import shutil
import sys
import tempfile
import unittest

REL = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(REL))
import gen_modules as gen  # noqa: E402


def load(name, path):
    spec = importlib.util.spec_from_file_location(name, path)
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


MANIFEST = ("[Mod]\nName=DropMod\nDll=DropMod.dll\nDisplayName=Dropped Mod\nCategory=HUD & Meters\nOrder=145\n"
            "DefaultOn=0\nReportArea=meters\nIniPollMs=500\nProfileGroup=gameplay\n")


class GenModules(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.repo = Path(tmp.name)
        for rel, _, _ in gen.TARGETS:
            (self.repo / rel).parent.mkdir(parents=True, exist_ok=True)
            shutil.copyfile(gen.ROOT / rel, self.repo / rel)
        for p in [*(gen.ROOT / "mod").glob("*/manifest.ini"), *(gen.ROOT / "mod").glob("tools/*/manifest.ini")]:
            for f in p.parent.glob("*.ini"):
                if f.is_file():
                    self.put(f.relative_to(gen.ROOT).as_posix(), f.read_bytes())
        self.put(gen.PACKS, (gen.ROOT / gen.PACKS).read_bytes())
        for p in [*(gen.ROOT / "mod").glob("**/build.bat"), *(gen.ROOT / "mod").glob("*/manifest.hold.ini")]:
            self.put(p.relative_to(gen.ROOT).as_posix(), p.read_bytes())
        for src in gen.sources().values():
            rel = src.relative_to(gen.ROOT).as_posix()
            if src.suffix not in (".dll", ".asi") and not (self.repo / rel).is_file():
                self.put(rel, b"data")

    def put(self, rel, data):
        p = self.repo / rel
        p.parent.mkdir(parents=True, exist_ok=True)
        p.write_bytes(data.encode() if isinstance(data, str) else data)

    def drop(self, manifest=MANIFEST, ship=None):
        self.put("mod/dropmod/manifest.ini", manifest)
        if ship is not None:
            self.put("mod/dropmod/ship.ini", ship)

    def test_the_lists_in_the_repo_are_up_to_date(self):
        self.assertEqual(gen.run(False), [], "run: py -I release/gen_modules.py --write")

    def test_a_dropped_mod_is_listed_everywhere(self):
        before = load("im_before", self.repo / "release/install_mod.py")
        self.assertEqual(gen.run(False, self.repo), [])
        self.drop(ship="[Data]\nDropMod_list.tsv=dropmod/list.tsv\n")
        self.put("mod/dropmod/list.tsv", "x")
        self.assertEqual(gen.run(False, self.repo), [t[0] for t in gen.TARGETS])  # the check sees it is not listed yet
        gen.run(True, self.repo)
        self.assertEqual(gen.run(False, self.repo), [])
        after = load("im_after", self.repo / "release/install_mod.py")
        self.assertEqual(set(after.FILES) - set(before.FILES),
                         {"Mods/DropMod/DropMod.dll", "Mods/DropMod/manifest.ini", "Mods/DropMod/DropMod_list.tsv"})
        self.assertEqual(set(before.FILES) - set(after.FILES), set())
        names = [n for n, _ in after.MODULES]
        self.assertEqual([n for n in names if n != "DropMod"], [n for n, _ in before.MODULES])
        order = {m.name: m.order for m in gen.modules(self.repo)}
        at = names.index("DropMod")  # between the mods its Order= puts it, whatever their names
        self.assertTrue(0 < at < len(names) - 1 and order[names[at - 1]] <= order["DropMod"] <= order[names[at + 1]], names)
        self.assertEqual(gen.sources(self.repo)["Mods/DropMod/DropMod.dll"], self.repo / "mod/dropmod/build/DropMod.dll")
        cat = load("cat_after", self.repo / "launcher/shrine/linux/mod_catalog.py")
        d = cat.shipped_find("DropMod")
        self.assertEqual((d.dir, d.display_name, d.default_on, d.report_area, d.ini_poll_ms), ("Mods/DropMod", "Dropped Mod", False, "meters", 500))
        self.assertIn('{L"DropMod", L"Mods\\\\DropMod\\\\DropMod.dll"},', (self.repo / "mod/shared/n3modlist.h").read_text(encoding="utf-8"))
        self.assertIn("| DropMod | ", (self.repo / "docs/BUILDING.md").read_text(encoding="utf-8"))
        self.assertEqual((d.category, cat.default_pack_of("DropMod")), ("HUD & Meters", ""))  # in no pack, and nobody asks for a line there
        self.assertIn('Name = "DropMod"', (self.repo / "launcher/forge-core/ModCatalog.cs").read_text(encoding="utf-8"))

    def test_the_default_packs(self):
        packs = dict(gen.default_packs(gen.modules(self.repo), self.repo))
        self.assertEqual(list(packs), ["Nioh 3 Engine Fix", "Engine Fix Side Mods"])
        self.assertIn("Menu/*", packs["Engine Fix Side Mods"])  # a tool has no card, its switches have
        cat = load("cat_packs", self.repo / "launcher/shrine/linux/mod_catalog.py")
        self.assertEqual([cat.default_pack_of(n) for n in ("Menu/GameMenuRepeat", "menu/new", "EngineFix", "EngineFix/ParticleAmount", "Menu")],
                         ["Engine Fix Side Mods", "Engine Fix Side Mods", "Nioh 3 Engine Fix", "Engine Fix Side Mods", ""])
        for text, why in (("[A]\nNobody\n", "Nobody is no shipped mod"), ("[A]\nEngineFix/Nothing\n", "EngineFix/Nothing is no shipped"), ("[A]\nWeather/*\n", "Weather/. is no shipped"),
                          ("[A]\nGameState\n", "GameState is no shipped mod"), ("[A]\nMenu\n", "Menu is no shipped mod"), ("[A]\nWeather\n[B]\nweather\n", "weather is there twice"),
                          ("Weather\n", "above the first"), ("[A]\n[a]\n", "given twice"), ("[]\n", "no usable name")):
            self.put(gen.PACKS, text)
            with self.assertRaisesRegex(ValueError, why):
                gen.run(False, self.repo)
        self.put(gen.PACKS, "")  # no mod has to be in a pack
        gen.run(True, self.repo)
        cat = load("cat_nopacks", self.repo / "launcher/shrine/linux/mod_catalog.py")
        self.assertEqual((cat.DEFAULT_PACKS, cat.default_pack_of("Weather")), ({}, ""))

    def test_a_module_that_does_not_ship_is_in_no_list(self):
        """ship.ini Ship=0, for any module: no list names it, the gate refuses its files; its manifest is still checked."""
        st = load("st_ship0", REL / "stage_layout2.py")
        for where, manifest, dll in (("mod/dropmod", MANIFEST, "Mods/DropMod/DropMod.dll"),
                                     ("mod/tools/dropmod", MANIFEST + "Tool=1\n", "Mods/Tools/DropMod/DropMod.dll")):
            self.put(where + "/manifest.ini", manifest)
            self.assertIn(dll, gen.sources(self.repo))  # without the rule it would ship
            self.put(where + "/ship.ini", "[Ship]\nShip=0\n")
            self.assertNotIn(dll, gen.sources(self.repo))
            self.assertEqual(gen.run(False, self.repo), [])  # the three lists stay as they are
            self.assertIn("DropMod", [m.name for m in gen.every_module(self.repo)])
            with self.assertRaisesRegex(ValueError, "not in install_mod.FILES"):
                st.gate({dll: b"x"})
            self.put(where + "/manifest.ini", manifest.replace("Name=DropMod", "Name=StyleMeter"))
            with self.assertRaisesRegex(ValueError, "Name=StyleMeter is used by"):
                gen.modules(self.repo)
            self.put(where + "/ship.ini", "[Ship]\nShip=no\n")
            with self.assertRaisesRegex(ValueError, "Ship= is not 0 or 1"):
                gen.modules(self.repo)
            shutil.rmtree(self.repo / where)

    def test_a_shipped_mod_cannot_need_one_that_does_not_ship(self):
        self.put("mod/tools/devtool/manifest.ini", "[Mod]\nName=DevTool\nDll=DevTool.dll\nTool=1\n")
        for key in ("Uses", "Requires"):
            self.put("mod/tools/devtool/ship.ini", "[Ship]\nShip=0\n")
            self.drop(MANIFEST + key + "=GameState, DevTool\n")
            with self.assertRaisesRegex(ValueError, key + "=DevTool, but DevTool is not shipped"):
                gen.modules(self.repo)
            self.put("mod/tools/devtool/ship.ini", "[Ship]\nShip=1\n")
            gen.modules(self.repo)

    def test_the_developer_tools_of_this_repo_do_not_ship(self):
        im = load("im_dev", REL / "install_mod.py")
        ours = (gen.ROOT / "mod/shared/our_modules_gen.h").read_text(encoding="utf-8")
        dev = [m for m in gen.every_module() if not m.shipped]
        self.assertIn("TestKit", [m.name for m in dev])
        for m in dev:
            self.assertEqual([f for f in im.FILES if m.dll.lower() in f.lower() or f.startswith(m.folder + "/")], [])
            self.assertNotIn(m.dll[:-4], ours)
            for rel, _, _ in gen.TARGETS:
                self.assertNotIn(m.dll, (gen.ROOT / rel).read_text(encoding="utf-8"), rel)

    def test_only_listed_files_ship(self):
        """The strict check stays: a file nobody declared is refused, also one lying in a mod's own folder."""
        st = load("st_gate", REL / "stage_layout2.py")
        im = load("im_gate", REL / "install_mod.py")
        self.assertEqual(set(st.SOURCES) - set(im.FILES), set())
        for rel in ("Mods/DropMod/DropMod.dll", "Mods/StyleMeter/notes.txt", "Mods/StyleMeter/ship.ini"):
            self.assertNotIn(rel, im.FILES)
            with self.assertRaisesRegex(ValueError, "not in install_mod.FILES"):
                st.gate({rel: b"x"})

    def test_a_settings_file_nobody_packages_is_refused(self):
        self.drop()
        self.put("mod/dropmod/DropMod.ini", "[A]\n")
        with self.assertRaisesRegex(ValueError, "DropMod.ini is in this folder but not packaged"):
            gen.modules(self.repo)
        self.drop(ship="[Data]\nDropMod.ini=dropmod/DropMod.ini\n")
        self.assertIn("Mods/DropMod/DropMod.ini", gen.sources(self.repo))
        self.drop(MANIFEST + "Ini=DropMod.ini\n", ship="[Ship]\nIniInDll=1\n")  # the DLL writes it itself
        self.assertNotIn("Mods/DropMod/DropMod.ini", gen.sources(self.repo))
        (self.repo / "mod/dropmod/DropMod.ini").unlink()
        with self.assertRaisesRegex(ValueError, "IniInDll=1"):
            gen.modules(self.repo)

    def test_a_mod_may_ship_its_settings_file_as_default(self):
        """<ini>.default lies beside the mod for Mod Forge; it is always the same file as the settings the mod starts with"""
        self.put("mod/dropmod/DropMod.ini", "[A]\n")
        self.put("mod/dropmod/Other.txt", "[B]\n")
        packed, note = "DropMod.ini=dropmod/DropMod.ini\n", "DropMod.ini.default=dropmod/DropMod.ini\n"
        self.drop(MANIFEST + "Ini=DropMod.ini\n", ship="[Data]\n" + packed + note)
        got = gen.sources(self.repo)
        self.assertEqual(got["Mods/DropMod/DropMod.ini.default"], got["Mods/DropMod/DropMod.ini"])
        self.drop(MANIFEST + "Ini=DropMod.ini\n", ship="[Ship]\nIniInDll=1\n[Data]\n" + note)  # the DLL writes the ini
        got = gen.sources(self.repo)
        self.assertIn("Mods/DropMod/DropMod.ini.default", got)
        self.assertNotIn("Mods/DropMod/DropMod.ini", got)
        self.drop(MANIFEST + "Ini=DropMod.ini\n",
                  ship="[Data]\n" + packed + "DropMod.ini.default=dropmod/Other.txt\n")
        with self.assertRaises(ValueError):
            gen.modules(self.repo)

    def test_a_file_the_build_makes_ships_from_its_own_folder(self):
        self.drop(ship="[Built]\nhelpers/x.pyz=build/helpers/x.pyz\n")
        self.assertEqual(gen.sources(self.repo)["Mods/DropMod/helpers/x.pyz"], self.repo / "mod/dropmod/build/helpers/x.pyz")  # listed before it is built
        gen.run(True, self.repo)
        im = load("im_built", self.repo / "release/install_mod.py")
        self.assertIn("Mods/DropMod/helpers/x.pyz", im.FILES)
        for line in ("../x.pyz=build/x.pyz", "a/b/x.pyz=build/x.pyz", "x.pyz=build/../../x.pyz", "x.pyz=saves/x.pyz", "x.ini=build/x.ini", "manifest.ini=build/manifest.ini"):
            self.drop(ship="[Built]\n" + line + "\n")
            with self.assertRaises(ValueError, msg=line):
                gen.modules(self.repo)

    def test_bad_manifests_are_refused(self):
        for text in (MANIFEST.replace("Name=DropMod", "Name=../x"), MANIFEST.replace("Dll=DropMod.dll", "Dll=..\\x.dll"),
                     MANIFEST.replace("Name=DropMod", "Name=StyleMeter"), MANIFEST.replace("Order=145", "Order=early"),
                     MANIFEST.replace("ReportArea=meters", "ReportArea=nonsense")):
            self.drop(text)
            with self.assertRaises(ValueError, msg=text):
                gen.modules(self.repo)
        for ship in ("[Ship]\nFolder=..\n", "[Ship]\nWhat=1\n", "[Data]\n../x=dropmod/list.tsv\n", "[Data]\nx.tsv=dropmod/missing.tsv\n"):
            self.drop(ship=ship)
            with self.assertRaises(ValueError, msg=ship):
                gen.modules(self.repo)


if __name__ == "__main__":
    unittest.main()
