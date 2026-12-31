"""Shrine Linux launcher tests. Disposable temp folders only; the live game folder is never opened.

Run: python3 -m unittest -v test_shrine   (from launcher/shrine/linux)
"""
import hashlib
import io
import json
import types
import os
from pathlib import Path
import re
import shlex
import shutil
import socket
import subprocess
import sys
import tempfile
import unittest
from unittest import mock
import urllib.request
import zipfile

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import color_list  # noqa: E402
import mod_catalog  # noqa: E402
import shrine_lib as lib  # noqa: E402
import shrine_settings as smod  # noqa: E402
import shrine_keybinds as kmod  # noqa: E402
import trial_files  # noqa: E402

# No test may reach the internet: a report whose test address is not read would otherwise go to the real report site.
_real_lookup, _real_connect = socket.getaddrinfo, socket.socket.connect


def _local(host):
    return host in (None, "", "localhost", "::1", b"localhost") or str(host).startswith("127.")


def _lookup(host, *a, **k):
    if not _local(host):
        raise OSError("tests may only talk to this PC, not " + str(host))
    return _real_lookup(host, *a, **k)


def _connect(self, address):
    if isinstance(address, tuple) and not _local(address[0]):
        raise OSError("tests may only talk to this PC, not " + str(address[0]))
    return _real_connect(self, address)


socket.getaddrinfo, socket.socket.connect = _lookup, _connect

LIVE = r"C:\Program Files (x86)\Steam\steamapps\common\Nioh3"


def sha(path):
    with open(path, "rb") as f:
        return hashlib.sha256(f.read()).hexdigest()


def write(path, data):
    with open(path, "wb") as f:
        f.write(data)


class Base(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.mkdtemp(prefix="shrine-linux-")
        self.assertFalse(os.path.abspath(self.tmp).lower().startswith(LIVE.lower()))
        self.game = os.path.join(self.tmp, "game")
        os.makedirs(self.game)
        write(os.path.join(self.game, "Nioh3.exe"), b"MZ\x01\x02\x03")
        write(os.path.join(self.game, "Nioh3EngineFix.asi"), b"KEEP-EXISTING-ASI-BYTES")
        write(os.path.join(self.game, "readme.txt"), b"KEEP-NOTES-UNTOUCHED")
        self.keep = sha(os.path.join(self.game, "Nioh3EngineFix.asi"))
        self.notes = sha(os.path.join(self.game, "readme.txt"))
        self.lib = lib.Library(self.game)

    def tearDown(self):
        shutil.rmtree(self.tmp, ignore_errors=True)

    def g(self, name):
        return os.path.join(self.game, name)

    def src(self, name, data):
        p = os.path.join(self.tmp, name)
        write(p, data)
        return p

    def protected_intact(self):
        return sha(self.g("Nioh3EngineFix.asi")) == self.keep and sha(self.g("readme.txt")) == self.notes



REPO = Path(__file__).resolve().parents[3]


class B5ForgeCatalog(unittest.TestCase):
    """Audit batch B5: one catalog, shipped Reset defaults, Training settings, fresh toggles, live signal, true labels."""

    def setUp(self):
        self.tmp = tempfile.mkdtemp(prefix="shrine-b5-")
        self.game = os.path.join(self.tmp, "game")
        self.ef_dir = os.path.join(self.game, "Performance", "EngineFix")
        for d in (self.ef_dir, "Mods/Training", "Mods/StyleMeter", "Mods/ThirdPartyThing"):
            os.makedirs(os.path.join(self.game, d), exist_ok=True)
        write(os.path.join(self.game, "Nioh3.exe"), b"MZ")
        write(os.path.join(self.game, "Nioh3Engine.asi"), b"ENGINE")
        write(os.path.join(self.ef_dir, "Nioh3EngineFix.dll"), b"EF")
        write(os.path.join(self.game, "Mods", "Training", "Nioh3Training.dll"), b"TR")
        write(os.path.join(self.game, "Mods", "StyleMeter", "Nioh3StyleMeter.dll"), b"SM")
        write(os.path.join(self.game, "Mods", "ThirdPartyThing", "ThirdPartyThing.dll"), b"TP")
        self.ef_ini = os.path.join(self.ef_dir, "Nioh3EngineFix.ini")
        write(self.ef_ini, b"[Patches]\nE1 = 0\nESM1 = 1\nPoolConsolidate = 0\n[GpuOpt]\nBarriers = 0\n"
                           b"[ExtraPerf]\nXPRT = 0\nParticleAmount = 50\nRenderDistance = 1.00\n[Menu]\nHideGameHud = 0\n")
        write(os.path.join(self.ef_dir, "manifest.ini"),
              b"[Mod]\nName=EngineFix\nDll=Nioh3EngineFix.dll\nIni=Nioh3EngineFix.ini\nIniIn=mod\n"
              b"[Feature]\nId=ParticleAmount\nDisplayName=Particle Reducer\nSection=ExtraPerf\nKey=XPRT\nDefault=0\nOnValue=2\nOffValue=0\nLive=1\n"
              b"[Feature]\nId=HideGameHud\nDisplayName=Clean HUD\nSection=Menu\nKey=HideGameHud\nDefault=0\nLive=1\n")
        write(os.path.join(self.game, "Mods", "Training", "Nioh3Training.ini"),
              b"[Practice]\nPlayerInfiniteKi=0\nBossHotkeys=1\n[Summon]\nSummonDistance=300\n[StyleMeter]\nStyleMeter=0\n")
        write(os.path.join(self.game, "Mods", "StyleMeter", "manifest.ini"),
              b"[Mod]\nName=StyleMeter\nDll=Nioh3StyleMeter.dll\nIni=Nioh3Training.ini\nIniIn=root\n"
              b"[Row]\nType=toggle\nLabel=Turn on\nSection=StyleMeter\nKey=StyleMeter\nDefault=0\n")
        write(os.path.join(self.game, "Mods", "ThirdPartyThing", "manifest.ini"),
              b"[Mod]\nName=ThirdPartyThing\nDll=ThirdPartyThing.dll\n"
              b"[Row]\nType=toggle\nLabel=Thing on\nSection=Thing\nKey=On\nDefault=0\n")
        smod.set_game_running_override(lambda: False)

    def tearDown(self):
        smod.set_game_running_override(None)
        shutil.rmtree(self.tmp, ignore_errors=True)

    def items(self, store):
        return {it.id: it for c in store.categories for it in c.items}

    # M4 -------------------------------------------------------------------
    def test_no_copy_of_the_game_catalog(self):
        self.assertFalse((REPO / "launcher" / "shrine" / "catalog.json").exists(), "Mod Forge reads mod/settings/catalog.json, a copy can only be out of date")
        self.assertEqual([p for p in lib.CATALOG_PATHS if p.is_file()], [REPO / "mod" / "settings" / "catalog.json"])
        r = subprocess.run([sys.executable, str(REPO / "mod" / "settings" / "generate_catalog.py"), "--check"],
                           capture_output=True, text=True)
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)

    def test_missing_rows_now_show(self):
        it = self.items(smod.SettingsStore(self.game))
        for k in ("General.AiClock120", "Patches.OBJN", "ExtraPerf.ParticleVisibility", "ExtraPerf.ParticleSize",
                  "ExtraPerf.ParticleLive", "Debug.AssetLog"):
            self.assertIn("Nioh3EngineFix:" + k, it)
        self.assertEqual([c for c, _ in it["Nioh3EngineFix:ExtraPerf.ParticleAmount"].choices], ["100", "75", "50", "25", "10"])

    # M2 -------------------------------------------------------------------
    def test_reset_writes_shipped_defaults(self):
        store = smod.SettingsStore(self.game)
        it = self.items(store)
        self.assertEqual(it["Nioh3EngineFix:Patches.E1"].default, "0")
        self.assertEqual(it["Nioh3EngineFix:Patches.ESM1"].default, "0")
        self.assertEqual(it["Nioh3EngineFix:Patches.PoolConsolidate"].default, "0")
        self.assertEqual(it["Nioh3EngineFix:Patches.PoolConsolidate"].kind, "toggle")  # 0|1, no "-1 auto" (GH #269)
        self.assertEqual(it["Nioh3EngineFix:GpuOpt.Barriers"].default, "0")
        cat = next(c for c in store.categories if it["Nioh3EngineFix:Patches.E1"] in c.items)
        store.reset_category(cat)
        self.assertEqual(smod.read_ini(self.ef_ini)["patches"]["e1"], "0")
        self.assertEqual(smod.read_ini(self.ef_ini)["patches"]["esm1"], "0")

    # settings that left Engine Fix's ini for their own module's ---------------
    def test_split_modules_keep_their_own_ini(self):
        store = smod.SettingsStore(self.game)
        rc = self.items(store)["Nioh3EngineFix:Patches.RC"]
        st_ini = store.ini_of("Nioh3EngineFix", "patches", "rc")
        self.assertEqual(st_ini, rc.ini_path)
        self.assertTrue(store.ini_of("Nioh3EngineFix", "General", "AiStepTime").endswith("Nioh3FramePacing.ini"))  # a key without a row
        self.assertEqual(store.ini_of("Nioh3EngineFix", "ExtraPerf", "Preset"), store.resolve_module_ini("Nioh3EngineFix"))
        os.makedirs(os.path.dirname(st_ini), exist_ok=True)
        store.set_value(rc, "0" if rc.default != "0" else "1")
        store.reset_category(next(c for c in store.categories if rc in c.items))
        self.assertEqual(smod.read_ini(st_ini)["patches"]["rc"], rc.default)
        self.assertNotIn("rc", smod.read_ini(self.ef_ini).get("patches", {}))

    def test_menu_with_its_own_ini(self):
        import json
        cat = json.loads(open(REPO / "mod" / "settings" / "catalog.json", encoding="utf-8").read())
        for r in cat["Nioh3EngineFix"]["settings"]:
            if r["section"] == "Overlay" or (r["section"] == "Menu" and r["key"] not in ("FrameGenToggle", "PauseHintFlags")):
                r["owner"] = "Menu"
        os.makedirs(os.path.join(self.game, "Common"), exist_ok=True)
        write(os.path.join(self.game, "Common", "catalog.json"), json.dumps(cat).encode())
        write(self.ef_ini, b"[Menu]\nKey = F7\nFrameGenToggle = 120\n[Overlay]\nFpsCounter = 0\n")
        store = smod.SettingsStore(self.game)
        menu_ini = store.ini_of("Nioh3EngineFix", "Menu", "Key")
        self.assertEqual(os.path.basename(menu_ini), "Nioh3Menu.ini")
        self.assertTrue(store.ini_of("Nioh3EngineFix", "Menu", "PauseHintFlags").replace("\\", "/").endswith("Mods/Tools/GameState/Nioh3GameState.ini"))
        os.makedirs(os.path.dirname(menu_ini), exist_ok=True)
        write(menu_ini[:-4] + ".dll", b"MENU")
        self.assertNotEqual(self.items(store)["Nioh3EngineFix:Overlay.FpsCounter"].value, "0")  # the old place is not read
        keys = kmod.KeybindStore(self.game)
        keys.reload(lib.Library(self.game), store)
        by = {e.id: e for e in keys.entries}
        for k in ("Key", "KeyTripleTap", "HoldButton"):
            self.assertEqual((by["Menu:Menu." + k].ini_path, by["Menu:Menu." + k].mod_key), (menu_ini, "Menu"))
        self.assertEqual(by["Menu:Menu.Key"].raw_value, "F10")
        self.assertNotIn("Menu:Menu.FrameGenToggle", by)  # no value of it is a key
        smod.set_game_running_override(lambda: True)
        live = next(i for i in self.items(store).values() if i.section == "Overlay" and i.live and i.kind == "toggle")
        store.set_value(live, "0" if live.value != "0" else "1")
        self.assertTrue(os.path.isfile(os.path.join(os.path.dirname(menu_ini), ".shrine-reload")))
        self.assertFalse(os.path.isfile(os.path.join(self.ef_dir, ".shrine-reload")))

    # M27 ------------------------------------------------------------------
    def test_pass5_rows_are_live_and_signal(self):
        store = smod.SettingsStore(self.game)
        it = self.items(store)
        for k in ("RenderDistance", "ParticleAmount", "ParticleVisibility", "ParticleSize"):
            row = it["Nioh3EngineFix:ExtraPerf." + k]
            self.assertTrue(row.live and row.needs_engine_signal, k)
        self.assertNotIn("restart", it["Nioh3EngineFix:ExtraPerf.RenderDistance"].help.lower())
        self.assertFalse(it["Nioh3EngineFix:ExtraPerf.ParticleLive"].live)
        smod.set_game_running_override(lambda: True)
        out = store.set_value(it["Nioh3EngineFix:ExtraPerf.RenderDistance"], "0.80")
        self.assertTrue(out.applied_live)
        self.assertTrue(os.path.isfile(os.path.join(self.ef_dir, ".shrine-reload")))

    # M5 + labels ------------------------------------------------------------
    def test_training_settings_show_without_repeating_manifest_keys(self):
        store = smod.SettingsStore(self.game)
        train = [c for c in store.categories if c.group == "Training"]
        ids = {c.id for c in train}
        self.assertIn("Training:Practice", ids)
        self.assertIn("Training:Summon", ids)
        all_items = [it for c in store.categories for it in c.items]
        self.assertEqual(sum(1 for i in all_items if i.section == "StyleMeter" and i.key == "StyleMeter"), 1)
        titems = {i.key: i for c in train for i in c.items}
        self.assertTrue(titems["PlayerInfiniteKi"].live)
        self.assertFalse(titems["BossHotkeys"].live)
        self.assertEqual(titems["SummonDistance"].apply_note, "Applies on next launch")

    def test_live_labels_are_truthful(self):
        it = self.items(smod.SettingsStore(self.game))
        self.assertTrue(it["Manifest:StyleMeter:StyleMeter.StyleMeter"].live)
        tp = it["Manifest:ThirdPartyThing:Thing.On"]
        self.assertFalse(tp.live)
        self.assertEqual(tp.apply_note, "Applies on next launch")
        flt = it["Look:Look.Filter"]
        self.assertFalse(flt.live)
        self.assertFalse(flt.needs_engine_signal)  # Color Filters re-reads its own ini
        self.assertTrue(flt.ini_path.endswith("Nioh3ColorFilters.ini"))
        outfit = it["Outfits:Outfits.AnyArmor"]  # a page from the catalog; the game's Outfits tab has the same switch
        self.assertEqual((outfit.kind, outfit.value, outfit.live, outfit.apply_note), ("toggle", "0", True, "Applies live (~0.5 s)"))
        self.assertTrue(outfit.ini_path.endswith("Nioh3Outfits.ini"))
        rc = it["Nioh3EngineFix:Patches.RC"]  # catalog owner Streaming: its own ini
        self.assertTrue(rc.ini_path.endswith("Nioh3Streaming.ini") and not rc.needs_engine_signal)
        sh = it["Nioh3EngineFix:ShaderHot.Enabled"]  # catalog owner FpsShaders: its own ini
        self.assertTrue(sh.ini_path.endswith("Nioh3FpsShaders.ini") and not sh.needs_engine_signal)
        kg = it["Nioh3BossRush:Rematch.KeepGearInArenas"]  # shown with One boss, kept by the Trips tool in its own ini
        self.assertTrue(kg.ini_path.endswith("Nioh3Trips.ini") and kg.label and kg.default == "1" and not kg.live)
        self.assertEqual(flt.apply_note, smod.LOOK_NOT_ARMED_NOTE)
        os.makedirs(os.path.dirname(flt.ini_path), exist_ok=True)
        write(flt.ini_path, b"[Look]\nLive = 1\n")
        self.assertTrue(self.items(smod.SettingsStore(self.game))["Look:Look.Filter"].live)

    # M13 ------------------------------------------------------------------
    def test_particle_reducer_uses_xprt_and_keeps_particleamount_in_step(self):
        L = lib.Library(self.game)
        pr = next(m for m in L.read() if m.name == "Feature/EngineFix/ParticleAmount")
        self.assertTrue(pr.enabled)  # XPRT 0 but the legacy ParticleAmount 50 still reduces
        self.assertFalse(L.toggle(pr))
        ep = smod.read_ini(self.ef_ini)["extraperf"]
        self.assertEqual((ep["xprt"], ep["particleamount"]), ("0", "100"))
        pr = next(m for m in L.read() if m.name == "Feature/EngineFix/ParticleAmount")
        self.assertTrue(L.toggle(pr))
        ep = smod.read_ini(self.ef_ini)["extraperf"]
        self.assertEqual((ep["xprt"], ep["particleamount"]), ("2", "50"))
        shipped = REPO / "mod" / "Nioh3EngineFix" / "manifest.ini"
        if shipped.is_file():
            block = shipped.read_text(encoding="utf-8").split("Id=ParticleAmount", 1)[1][:400]
            self.assertIn("Key=XPRT", block)
            self.assertIn("OnValue=2", block)
            self.assertIn("OffValue=0", block)

    # M14 ------------------------------------------------------------------
    def test_toggle_acts_on_the_file_not_the_cached_list(self):
        L = lib.Library(self.game)
        hud = next(m for m in L.read() if m.name == "Feature/EngineFix/HideGameHud")
        self.assertFalse(hud.enabled)
        smod.write_ini_atomic(self.game, self.ef_ini, [("Menu", "HideGameHud", "1")])  # the game turns it on
        self.assertTrue(L.toggle(hud))
        self.assertEqual(smod.read_ini(self.ef_ini)["menu"]["hidegamehud"], "1")
        tr = next(m for m in L.read() if m.is_module and m.module_key == "Training")
        self.assertTrue(tr.enabled)
        write(os.path.join(self.game, "Nioh3Engine.ini"), b"[Mods]\nTraining=0\n")  # off in game
        self.assertFalse(L.toggle(tr))
        self.assertFalse(next(m for m in L.read() if m.is_module and m.module_key == "Training").enabled)

    def test_a_replaced_mod_is_no_card(self):  # ship.ini Replaces=; somebody else's mod may have the same name
        olds = list(lib.mod_catalog.REPLACED)
        self.assertTrue({"ExtraWeapons", "Cancel", "BossRematch", "DarkRealm"} <= set(olds))
        for n in olds + ["Theirs"]:
            os.makedirs(os.path.join(self.game, "Mods", n))
        for n in olds:
            write(os.path.join(self.game, "Mods", n, f"Nioh3{n}.dll"), b"OLD")
            write(os.path.join(self.game, "Mods", n, "manifest.ini"), f"[Mod]\nName={n}\nDll=Nioh3{n}.dll\n".encode())
            self.assertIsNotNone(lib.mod_catalog.area_of(n.lower()), n)  # an old report still has its area
        self.assertFalse([m.module_key for m in lib.Library(self.game).read() if m.is_module and m.module_key in olds])
        write(os.path.join(self.game, "Mods", "Theirs", "Theirs.dll"), b"MZ")
        write(os.path.join(self.game, "Mods", "Theirs", "manifest.ini"), b"[Mod]\nName=Cancel\nDll=Theirs.dll\n")
        self.assertIn("Cancel", [m.module_key for m in lib.Library(self.game).read()])

    # M18 ------------------------------------------------------------------
    def test_training_syncs_no_other_mod(self):
        helpers = ()  # 2.0.28 (rule 13): nothing follows Training any more
        own = ("ArtsProficiency", "BossInsert", "EnemyAI")  # 2.0.28: their own cards, never synced with Training
        for h in helpers + own + ("DarkRealm", "PlayerLog"):  # DarkRealm: a retired leftover; PlayerLog: a 2.0.27 folder (now a tool)
            os.makedirs(os.path.join(self.game, "Mods", h), exist_ok=True)
            write(os.path.join(self.game, "Mods", h, f"Nioh3{h}.dll"), b"HELPER")
        tool = os.path.join(self.game, "Mods", "Tools", "TokoyamiWatch")  # 2.0.28: a hidden tool
        os.makedirs(tool, exist_ok=True)
        write(os.path.join(tool, "Nioh3TokoyamiWatch.dll"), b"TOOL")
        write(os.path.join(tool, "manifest.ini"), b"[Mod]\nName=TokoyamiWatch\nTool=1\nInternal=1\nDll=Nioh3TokoyamiWatch.dll\n")
        plt = os.path.join(self.game, "Mods", "Tools", "PlayerLog")  # 2.0.28 (user): always-on logging, a hidden tool
        os.makedirs(plt, exist_ok=True)
        write(os.path.join(plt, "Nioh3PlayerLog.dll"), b"TOOL")
        write(os.path.join(plt, "manifest.ini"), b"[Mod]\nName=PlayerLog\nTool=1\nInternal=1\nDll=Nioh3PlayerLog.dll\n")
        write(os.path.join(self.game, "Nioh3Engine.ini"), b"[Mods]\nTraining=1\nArtsProficiency=1\nBossInsert=1\nEnemyAI=1\n")
        L = lib.Library(self.game)
        mods_read = L.read()
        self.assertFalse(any(m.module_key in ("TokoyamiWatch", "PlayerLog", "Tools", "DarkRealm") for m in mods_read if m.is_module))
        for o in own:
            self.assertEqual(sum(1 for m in mods_read if m.is_module and m.module_key == o), 1, o)
        tr = next(m for m in mods_read if m.is_module and m.module_key == "Training")
        self.assertFalse(L.toggle(tr))  # Training off
        mods = smod.read_ini(os.path.join(self.game, "Nioh3Engine.ini"))["mods"]
        for o in own:
            self.assertEqual(mods[o.lower()], "1", o)  # Training off leaves them running
        self.assertNotIn("tokoyamiwatch", mods)
        self.assertNotIn("playerlog", mods)
        ap = next(m for m in L.read() if m.is_module and m.module_key == "ArtsProficiency")
        self.assertFalse(L.toggle(ap))  # its card toggles only itself
        mods = smod.read_ini(os.path.join(self.game, "Nioh3Engine.ini"))["mods"]
        self.assertEqual((mods["artsproficiency"], mods["training"]), ("0", "0"))
        self.assertNotIn("playerlog", mods)  # the tool never gets a [Mods] key
        self.assertEqual((mods["bossinsert"], mods["enemyai"]), ("1", "1"))  # Training off left them on
        ea = next(m for m in L.read() if m.is_module and m.module_key == "EnemyAI")
        self.assertFalse(L.toggle(ea))  # its card toggles only itself
        mods = smod.read_ini(os.path.join(self.game, "Nioh3Engine.ini"))["mods"]
        self.assertEqual((mods["enemyai"], mods["bossinsert"], mods["training"]), ("0", "1", "0"))
        tr = next(m for m in L.read() if m.is_module and m.module_key == "Training")
        self.assertTrue(L.toggle(tr))  # Training back on: Enemy AI stays as it was
        mods = smod.read_ini(os.path.join(self.game, "Nioh3Engine.ini"))["mods"]
        self.assertEqual((mods["enemyai"], mods["bossinsert"], mods["training"]), ("0", "1", "1"))
        self.assertNotIn("darkrealm", mods)

    # M14 game -> Forge -------------------------------------------------------
    def test_tk_rereads_when_an_ini_changed_while_away(self):
        try:
            import tkinter as tk
            import shrine_tk as ui
            root = tk.Tk()
        except Exception as e:
            self.skipTest("tkinter/display unavailable: " + str(e))
        root.withdraw()
        try:
            app = ui.ShrineApp(root, settings=os.path.join(self.tmp, "s.txt"),
                               initial_root=self.game, discover=False, launcher=lambda: None)
            app._on_focus_out()
            self.assertFalse(app.refresh_if_changed_while_away())
            eng = os.path.join(self.game, "Nioh3Engine.ini")
            write(eng, b"[Mods]\nTraining=0\n")
            st = os.stat(eng)
            os.utime(eng, ns=(st.st_atime_ns, st.st_mtime_ns + 5_000_000_000))
            self.assertTrue(app.refresh_if_changed_while_away())
        finally:
            root.destroy()

    def test_web_ui_rereads_on_focus(self):
        import shrine_web
        src = Path(shrine_web.__file__).read_text(encoding="utf-8")
        self.assertIn("window.addEventListener('focus'", src)


class Rules(Base):
    def test_desktop_drop_uses_the_adjacent_launcher(self):
        folder = Path(self.tmp) / "Shrine with spaces"
        folder.mkdir()
        desktop = folder / "shrine.desktop"
        shutil.copyfile(Path(__file__).with_name(desktop.name), desktop)
        (folder / "shrine.sh").write_text('for a in "$@"; do printf "%s\\n" "$a"; done\n', newline="\n")
        command = next(line[5:] for line in desktop.read_text().splitlines() if line.startswith("Exec="))
        words = shlex.split(command)
        self.assertEqual(words[0], "python3")
        self.assertEqual(words[-2:], ["%k", "%F"])
        drops = [str(folder / "Style Meter.asi"), str(folder / "A & B.zip")]
        for location in (str(desktop), desktop.as_uri()):
            with self.subTest(location=location):
                result = subprocess.run([sys.executable, *words[1:-2], location, *drops],
                                        cwd=self.tmp, check=True, capture_output=True, text=True)
                self.assertEqual(result.stdout.splitlines(), ["--", *drops])

    def test_rules_file_is_shared(self):
        with open(lib.RULES_PATH, encoding="utf-8") as f:
            rules = json.load(f)
        self.assertEqual(rules["parked_suffix"], lib.PARKED)
        self.assertEqual(lib.PARKED, ".shrine-off")
        self.assertEqual(lib.MAX_BYTES, 256 * 1024 * 1024)
        self.assertEqual(rules["engine_asi"], lib.ENGINE_ASI)
        self.assertEqual(rules["engine_ini"], lib.ENGINE_INI)
        self.assertEqual(tuple(rules["module_dirs"]), lib.MODULE_DIRS)
        cs_path = os.path.join(os.path.dirname(lib.RULES_PATH), "..", "forge-core", "Library.cs")
        if os.path.isfile(cs_path):
            with open(cs_path, encoding="utf-8") as f:
                cs = f.read()
            self.assertIn('Parked = "' + lib.PARKED + '"', cs)  # the WPF build uses the same suffix
            self.assertIn("256L * 1024 * 1024", cs)
            self.assertIn('EngineAsi = "' + lib.ENGINE_ASI + '"', cs)
            self.assertIn('EngineIni = "' + lib.ENGINE_INI + '"', cs)

    def test_folder_without_exe_refused(self):
        bare = os.path.join(self.tmp, "bare")
        os.makedirs(bare)
        with self.assertRaises(lib.ShrineError):
            lib.Library(bare)

    def test_existing_asi_listed_enabled_text_ignored(self):
        mods = self.lib.read()
        self.assertEqual([(m.name, m.enabled) for m in mods], [("Nioh3EngineFix.asi", True)])

    def test_plugins_dll_listed_and_toggled(self):
        # TASK #197602: NIOH3-Plugin-Loader mods in plugins/ (hosted by Nioh3Engine.asi)
        pdir = os.path.join(self.game, "plugins")
        os.makedirs(pdir)
        write(os.path.join(pdir, "YokaiMorphRevival.dll"), b"PLUGIN-BYTES")
        write(os.path.join(pdir, "YokaiMorphRevival.ini"), b"[General]")
        mods = {m.name: m for m in self.lib.read()}
        self.assertIn("plugins/YokaiMorphRevival.dll", mods)
        self.assertNotIn("plugins/YokaiMorphRevival.ini", mods)
        plug = mods["plugins/YokaiMorphRevival.dll"]
        self.assertTrue(plug.enabled)
        self.assertFalse(self.lib.toggle(plug))
        self.assertTrue(os.path.isfile(os.path.join(pdir, "YokaiMorphRevival.dll" + lib.PARKED)))
        self.assertFalse(os.path.exists(os.path.join(pdir, "YokaiMorphRevival.dll")))
        plug = {m.name: m for m in self.lib.read()}["plugins/YokaiMorphRevival.dll"]
        self.assertFalse(plug.enabled)
        self.assertTrue(self.lib.toggle(plug))
        with open(os.path.join(pdir, "YokaiMorphRevival.dll"), "rb") as f:
            self.assertEqual(f.read(), b"PLUGIN-BYTES")
        self.lib.set_title("plugins/YokaiMorphRevival.dll", "Yokai Shift")
        self.assertEqual(self.lib.titles().get("plugins/yokaimorphrevival.dll"), "Yokai Shift")
        with self.assertRaises(lib.ShrineError):
            self.lib.toggle(lib.Mod(name="plugins/../Nioh3.exe", enabled=True, size=0, conflict=False, files=[], title=""))


class Drop(Base):
    def test_drop_asi_starts_off_and_keeps_source(self):
        p = self.src("StyleMeter.asi", b"STYLE-METER-PAYLOAD-v1")
        ok, err = self.lib.import_paths([p])
        self.assertEqual((ok, err), (["StyleMeter.asi"], []))
        self.assertTrue(os.path.exists(p))
        self.assertTrue(os.path.exists(self.g("StyleMeter.asi.shrine-off")))
        self.assertFalse(os.path.exists(self.g("StyleMeter.asi")))
        self.assertEqual(sha(self.g("StyleMeter.asi.shrine-off")), sha(p))
        self.assertTrue(self.protected_intact())
        again = lib.Library(self.game).read()
        self.assertFalse(next(m for m in again if m.name == "StyleMeter.asi").enabled)

    def test_drop_folder_mirrors_every_file(self):
        # Every file type is accepted: the .asi lands off, the other files are copied as laid out.
        box = os.path.join(self.tmp, "drop")
        os.makedirs(box)
        write(os.path.join(box, "FromFolder.asi"), b"\x04\x05")
        write(os.path.join(box, "skip.txt"), b"x")
        self.assertEqual([os.path.basename(x) for x in lib.expand(box)], ["FromFolder.asi"])
        ok, err = self.lib.import_paths([box])
        self.assertEqual((ok, err), (["FromFolder.asi"], []))
        self.assertTrue(os.path.exists(self.g("FromFolder.asi.shrine-off")))
        self.assertEqual(open(self.g("skip.txt"), "rb").read(), b"x")
        self.assertTrue(self.protected_intact())

    def test_drop_zip_one_asi(self):
        z = os.path.join(self.tmp, "one.zip")
        with zipfile.ZipFile(z, "w") as zf:
            zf.writestr("Folder/CoolMod.asi", b"COOL-ONE")
        self.lib.import_paths([z])
        self.assertTrue(os.path.exists(self.g("CoolMod.asi.shrine-off")))
        self.assertFalse(os.path.exists(self.g("CoolMod.asi")))
        self.assertEqual(sha(self.g("CoolMod.asi.shrine-off")), hashlib.sha256(b"COOL-ONE").hexdigest())

    def test_drop_zip_many_asi_land_off(self):
        # Was "needs manual setup"; now every .asi of the zip lands off (Windows also groups them as a Mod Pack).
        z = os.path.join(self.tmp, "two.zip")
        with zipfile.ZipFile(z, "w") as zf:
            zf.writestr("A.asi", b"\x01")
            zf.writestr("B.asi", b"\x02")
        ok, err = self.lib.import_paths([z])
        self.assertEqual((sorted(ok), err), (["A.asi", "B.asi"], []))
        self.assertTrue(os.path.exists(self.g("A.asi.shrine-off")) and os.path.exists(self.g("B.asi.shrine-off")))
        self.assertFalse(os.path.exists(self.g("A.asi")))

    def test_reimport_keeps_existing(self):
        p = self.src("StyleMeter.asi", b"ONE")
        self.lib.import_mod(p)
        before = sha(self.g("StyleMeter.asi.shrine-off"))
        write(p, b"TWO-DIFFERENT")
        with self.assertRaises(lib.ShrineError):
            self.lib.import_mod(p)
        self.assertEqual(sha(self.g("StyleMeter.asi.shrine-off")), before)

    def test_case_variant_of_existing_is_refused(self):
        p = self.src("nioh3enginefix.asi", b"IMPOSTER")
        with self.assertRaises(lib.ShrineError):
            self.lib.import_mod(p)
        self.assertTrue(self.protected_intact())

    def test_empty_big_and_text_refused(self):
        with self.assertRaises(lib.ShrineError):
            self.lib.import_mod(self.src("Empty.asi", b""))
        with self.assertRaises(lib.ShrineError):
            self.lib.import_mod(self.src("Big.asi", b"0123456789"), limit=8)
        with self.assertRaises(lib.ShrineError):
            self.lib.import_mod(self.src("notes.txt", b"nope"))
        for n in ("Empty.asi.shrine-off", "Big.asi", "Big.asi.shrine-off", "notes.txt"):
            self.assertFalse(os.path.exists(self.g(n)), n)
        self.assertFalse([n for n in os.listdir(self.game) if n.startswith(lib.TEMP_PREFIX)])

    def test_parse_drop_payload(self):
        try:
            import tkinter as tk
            r = tk.Tcl()
        except Exception as e:  # pragma: no cover
            self.skipTest("tkinter unavailable: " + str(e))
        got = lib.parse_drop("{/home/me/My Mods/A.asi} /tmp/b.zip file:///tmp/C%20D.asi", r.splitlist)
        self.assertEqual(got, ["/home/me/My Mods/A.asi", "/tmp/b.zip", "/tmp/C D.asi"])


class Toggle(Base):
    def test_toggle_round_trip_same_bytes(self):
        p = self.src("StyleMeter.asi", b"STYLE-METER-PAYLOAD-v1")
        self.lib.import_mod(p)
        m = next(m for m in self.lib.read() if m.name == "StyleMeter.asi")
        self.assertTrue(self.lib.toggle(m))
        self.assertTrue(os.path.exists(self.g("StyleMeter.asi")))
        self.assertFalse(os.path.exists(self.g("StyleMeter.asi.shrine-off")))
        self.assertEqual(sha(self.g("StyleMeter.asi")), sha(p))
        m = next(m for m in lib.Library(self.game).read() if m.name == "StyleMeter.asi")
        self.assertTrue(m.enabled)
        self.assertFalse(self.lib.toggle(m))
        self.assertEqual(sha(self.g("StyleMeter.asi.shrine-off")), sha(p))
        self.assertFalse(next(m for m in lib.Library(self.game).read() if m.name == "StyleMeter.asi").enabled)
        self.assertTrue(self.protected_intact())


class CustomName(Base):
    def test_name_shows_over_file_and_survives_toggle(self):
        self.lib.import_mod(self.src("StyleMeter.asi", b"S"))
        self.lib.set_title("StyleMeter.asi", "  Style   Meter  ")
        m = next(m for m in self.lib.read() if m.name == "StyleMeter.asi")
        self.assertEqual(m.title, "Style Meter")
        self.lib.toggle(m)
        m = next(m for m in lib.Library(self.game).read() if m.name == "StyleMeter.asi")
        self.assertTrue(m.enabled)
        self.assertEqual(m.title, "Style Meter")
        self.assertTrue(os.path.exists(self.g("StyleMeter.asi")))  # file not renamed to the title
        self.assertFalse(os.path.exists(self.g("Style Meter.asi")))

    def test_blank_clears_name(self):
        self.lib.set_title("Nioh3EngineFix.asi", "Engine Fix")
        self.lib.set_title("Nioh3EngineFix.asi", "   ")
        m = self.lib.read()[0]
        self.assertEqual(m.title, "")
        self.assertTrue(self.protected_intact())

    def test_broken_names_file_does_not_hide_mods(self):
        write(self.g(lib.NAMES_FILE), b"{not json")
        self.assertEqual([m.name for m in self.lib.read()], ["Nioh3EngineFix.asi"])
        self.lib.set_title("Nioh3EngineFix.asi", "Engine Fix")
        self.assertEqual(self.lib.read()[0].title, "Engine Fix")


class Clash(Base):
    def test_both_files_named_and_not_toggled(self):
        write(self.g("Duplicate.asi"), b"\x09")
        write(self.g("Duplicate.asi.shrine-off"), b"\x08")
        m = next(m for m in self.lib.read() if m.name == "Duplicate.asi")
        self.assertTrue(m.conflict)
        self.assertEqual(m.clash_text, "Duplicate.asi and Duplicate.asi.shrine-off")
        with self.assertRaises(lib.ShrineError):
            self.lib.toggle(m)
        self.assertTrue(os.path.exists(self.g("Duplicate.asi")))
        self.assertTrue(os.path.exists(self.g("Duplicate.asi.shrine-off")))
        self.assertEqual([c.name for c in self.lib.clashes()], ["Duplicate.asi"])

    def test_case_variants_clash_under_proton(self):
        if os.path.normcase("A") == os.path.normcase("a"):
            self.skipTest("case-insensitive filesystem cannot hold both names")
        write(self.g("nioh3enginefix.asi"), b"OTHER")
        m = self.lib.read()[0]
        self.assertTrue(m.conflict)
        self.assertIn("Nioh3EngineFix.asi", m.clash_text)
        self.assertIn("nioh3enginefix.asi", m.clash_text)

    def test_symlink_is_not_toggled_or_imported(self):
        target = self.src("link-target.bin", b"LINK-TARGET")
        link = self.g("Linked.asi")
        try:
            os.symlink(target, link)
        except (OSError, NotImplementedError):
            self.skipTest("this process cannot create a symlink")
        m = next(m for m in self.lib.read() if m.name == "Linked.asi")
        self.assertTrue(m.conflict)
        with self.assertRaises(lib.ShrineError):
            self.lib.toggle(m)
        with self.assertRaises(lib.ShrineError):
            self.lib.import_mod(link)
        self.assertEqual(sha(target), hashlib.sha256(b"LINK-TARGET").hexdigest())


class Window(Base):
    """Drives the real Tk window (hidden) against the disposable folder."""

    def setUp(self):
        super().setUp()
        try:
            import tkinter as tk
            self.root = tk.Tk()
        except Exception as e:
            self.skipTest("tkinter/display unavailable: " + str(e))
        self.root.withdraw()
        import shrine_tk
        self.launched = []
        self.app = shrine_tk.ShrineApp(self.root, settings=os.path.join(self.tmp, "cfg", "game-folder.txt"),
                                       initial_root=self.game, discover=False,
                                       launcher=lambda: self.launched.append(1))

    def tearDown(self):
        try:
            self.root.destroy()
        except Exception:
            pass
        super().tearDown()

    def row(self, name):
        return next(r for r in self.app.rows if r["mod"].name == name)

    def test_launch_offers_end_nioh3_for_detected_pids(self):
        import shrine_launch as lm
        alive = [3141]
        calls = []

        def launcher():
            calls.append(1)
            if alive:
                raise lm.GameRunningError(list(alive))
            return "Launch requested."
        self.app.launcher = launcher
        asked = []
        smod.set_game_pids_override(lambda: list(alive))
        try:
            # Declined: nothing is signalled and the refusal (with the PID) reaches the status line.
            self.app.confirm_end_game = lambda text: asked.append(text) or False
            with mock.patch.object(smod.os, "kill") as k:
                self.app.launch()
            k.assert_not_called()
            self.assertIn("PID 3141", asked[0])
            self.assertIn("already running (PID 3141)", self.app.status.cget("text"))
            # Accepted: End Nioh 3 ends exactly that PID, then the launch goes ahead.
            self.app.confirm_end_game = lambda text: True
            with mock.patch.object(smod, "end_game", side_effect=lambda pids, **kw: alive.clear() or []) as eg:
                self.app.launch()
            eg.assert_called_once_with([3141])
            self.assertEqual(len(calls), 3)
            self.assertIn("Launch requested", self.app.status.cget("text"))
        finally:
            smod.set_game_pids_override(None)

    def test_window_drop_import_and_crest_toggle(self):
        p = self.src("My Mod.asi", b"PAYLOAD")
        self.app.on_drop("{" + p + "}")
        self.assertIn("1 mod imported", self.app.status.cget("text"))
        self.assertTrue(os.path.exists(self.g("My Mod.asi.shrine-off")))
        self.assertFalse(self.row("My Mod.asi")["mod"].enabled)
        self.app.toggle(self.row("My Mod.asi")["mod"])
        self.assertTrue(os.path.exists(self.g("My Mod.asi")))
        self.assertTrue(self.row("My Mod.asi")["mod"].enabled)

    def test_window_combo_trials(self):
        import shrine_tk
        write(self.g("Nioh3Engine.asi"), b"ENGINE-HOST")
        os.makedirs(self.g("Mods/ComboTrials"))
        write(self.g("Mods/ComboTrials/Nioh3ComboTrials.dll"), b"DLL")
        self.assertIn("*.txt", shrine_tk.IMPORT_TYPES)
        self.app.on_drop("{" + self.src("Sword 1.txt", trial_text("Fast loop")) + "}")
        self.assertTrue(self.app.status.cget("text").startswith('Added the combo "Fast loop" to Combo Trials (Sword 1.txt).'), self.app.status.cget("text"))
        self.app.on_drop("{" + self.src("Bad.txt", b"format = 1\n[step]\n") + "}")
        self.assertIn("1 skipped. Bad.txt - This combo trial has a mistake", self.app.status.cget("text"))
        shutil.rmtree(self.g("Mods/ComboTrials/trials"))
        with mock.patch.object(lib, "open_location", side_effect=lambda loc: "Opened " + loc.path) as opened:
            self.app.open_trials(self.row("Mods/ComboTrials")["mod"])
        self.assertTrue(os.path.isdir(opened.call_args[0][0].path) and opened.call_args[0][0].path.replace("\\", "/").endswith("/Mods/ComboTrials/trials"))

    def test_window_custom_name_above_file_name(self):
        self.app.rename(self.row("Nioh3EngineFix.asi")["mod"], "Engine Fix")
        r = self.row("Nioh3EngineFix.asi")
        self.assertEqual(r["title"].cget("text"), "Engine Fix")
        self.assertEqual(r["file"].cget("text"), "Nioh3EngineFix.asi")
        self.root.update_idletasks()
        self.assertLess(r["title"].winfo_y(), r["file"].winfo_y())  # name sits above the filename
        self.assertTrue(self.protected_intact())
        self.app.rename(r["mod"], "")
        self.assertIsNone(self.row("Nioh3EngineFix.asi")["file"])
        self.assertEqual(self.row("Nioh3EngineFix.asi")["title"].cget("text"), "Nioh3EngineFix.asi")

    def test_window_clash_seal_and_launch_anyway(self):
        self.app.launch()
        self.assertEqual(self.app.launch_btn.cget("text"), "Launch Nioh 3")
        self.assertEqual(len(self.launched), 1)
        write(self.g("Duplicate.asi"), b"\x09")
        write(self.g("Duplicate.asi.shrine-off"), b"\x08")
        self.app.refresh()
        seal = self.app.clash_seal.cget("text")
        self.assertIn("Duplicate.asi", seal)
        self.assertIn("Duplicate.asi.shrine-off", seal)
        self.assertEqual(self.app.launch_btn.cget("text"), "Launch anyway")
        self.assertIn("Duplicate.asi and Duplicate.asi.shrine-off", self.row("Duplicate.asi")["clash"].cget("text"))
        self.app.launch_btn.invoke()  # a real control: it launches
        self.assertEqual(len(self.launched), 2)
        self.assertIn("Launching anyway", self.app.status.cget("text"))
        self.app.toggle(self.row("Duplicate.asi")["mod"])  # crest on a clash does nothing
        self.assertTrue(os.path.exists(self.g("Duplicate.asi")) and os.path.exists(self.g("Duplicate.asi.shrine-off")))

    def test_window_folder_choice_saved(self):
        self.app.select(self.game, persist=True)
        with open(os.path.join(self.tmp, "cfg", "game-folder.txt"), encoding="utf-8") as f:
            self.assertEqual(f.read().strip(), lib.Library(self.game).root)

    def test_window_live_search_categories_and_esc_clear(self):
        write(self.g("Nioh3Training.asi"), b"TRAINING")
        write(self.g("Nioh3Engine.asi"), b"ENGINE")
        os.makedirs(self.g(os.path.join("Mods", "StyleMeter")))
        write(self.g(os.path.join("Mods", "StyleMeter", "Nioh3StyleMeter.dll")), b"STYLE")
        write(self.g(os.path.join("Mods", "StyleMeter", "manifest.ini")),
              b"[Mod]\nName=StyleMeter\nDisplayName=Style Meter\nDll=Nioh3StyleMeter.dll\n")
        self.lib.set_title("Nioh3Training.asi", "Night training")
        layout = [
            {"Name": "Training", "Mods": ["Nioh3Training.asi", "Mods/StyleMeter"]},
            {"Name": "EmptyCat", "Mods": []},
            {"Name": "Uncategorized", "Mods": ["Nioh3EngineFix.asi", "Nioh3Engine.asi"]},
        ]
        write(self.g("shrine-layout.json"), json.dumps(layout).encode("utf-8"))
        self.app.refresh()
        self.assertEqual(self.app.categories_shown, ["Training", "EmptyCat", "Uncategorized"])
        style_row = self.row("Mods/StyleMeter")
        self.assertEqual(style_row["title"].cget("text"), "Style Meter")
        self.assertEqual(style_row["file"].cget("text"), "Mods/StyleMeter")

        # Search by nickname -> live filter, N of M mods, hides empty categories (Nioh3Engine.asi hidden as Layout-2 host)
        self.app.search_var.set("NIGHT")
        self.assertEqual([r["mod"].name for r in self.app.rows], ["Nioh3Training.asi"])
        self.assertEqual(self.app.count_label.cget("text"), "1 of 3 mods")
        self.assertEqual(self.app.categories_shown, ["Training"])

        # Search by real filename (any case)
        self.app.search_var.set("enginefix")
        self.assertEqual([r["mod"].name for r in self.app.rows], ["Nioh3EngineFix.asi"])
        self.assertEqual(self.app.count_label.cget("text"), "1 of 3 mods")
        self.assertEqual(self.app.categories_shown, ["Uncategorized"])

        # Search by Layout-2 manifest DisplayName
        self.app.search_var.set("style meter")
        self.assertEqual([r["mod"].name for r in self.app.rows], ["Mods/StyleMeter"])
        self.assertEqual(self.app.count_label.cget("text"), "1 of 3 mods")
        self.assertEqual(self.app.categories_shown, ["Training"])

        # No hits shows message
        self.app.search_var.set("zzz-none")
        self.assertEqual(self.app.rows, [])
        self.assertEqual(self.app.count_label.cget("text"), "0 of 3 mods")
        self.assertIsNotNone(self.app.no_match_label)
        self.assertIn('No mods match "zzz-none"', self.app.no_match_label.cget("text"))

        # Escape clears search and restores all mods & categories
        self.app._on_search_escape()
        self.assertEqual(self.app.search_var.get(), "")
        self.assertEqual(len(self.app.rows), 3)
        self.assertEqual(self.app.categories_shown, ["Training", "EmptyCat", "Uncategorized"])

    def test_window_layout2_toggle_writes_ini_not_rename(self):
        write(self.g("Nioh3Engine.asi"), b"ENGINE")
        mod_dir = self.g(os.path.join("Mods", "StyleMeter"))
        os.makedirs(mod_dir)
        dll = os.path.join(mod_dir, "Nioh3StyleMeter.dll")
        write(dll, b"STYLE-DLL")
        write(os.path.join(mod_dir, "manifest.ini"),
              b"[Mod]\nName=StyleMeter\nDisplayName=Style Meter\nDll=Nioh3StyleMeter.dll\n")
        self.app.refresh()
        self.app.toggle(self.row("Mods/StyleMeter")["mod"])
        self.assertFalse(self.row("Mods/StyleMeter")["mod"].enabled)
        self.assertTrue(os.path.isfile(dll))
        self.assertFalse(os.path.exists(dll + lib.PARKED))
        with open(self.g("Nioh3Engine.ini"), "r", encoding="utf-8") as f:
            self.assertIn("StyleMeter=0", f.read())
        self.assertIn("Nioh3Engine.ini", self.app.status.cget("text"))

    def test_windows_parity_controls(self):
        import shrine_tk
        app = self.app
        write(self.g("combo.asi"), b"C")
        write(self.g("combo.ini"), b"[combo]\nname=abc\nMenuKey=F7\n")
        app.select(self.game, persist=False)
        app.select_category("Installed:combo")

        def item():
            return next(r["item"] for r in app.settings_rows if r["item"].key == "name")

        def entry():
            return next(r["entry"] for r in app.keybind_rows if r["entry"].key.lower() == "menukey")
        app._apply_setting(item(), "new")
        self.assertTrue(item().is_modified)
        app._apply_setting(item(), None)
        self.assertEqual(item().value, "abc")

        app.rebind_keyboard_entry(entry(), 0)
        self.assertEqual(entry().display_key, "Off")
        self.assertTrue(app.reset_keys_btn.enabled)
        app.reset_all_keybinds()
        self.assertEqual(entry().display_key, "F7")
        self.assertFalse(app.reset_keys_btn.enabled)

        app.toggle_auto_fix()
        again = shrine_tk.ShrineApp(shrine_tk.tk.Toplevel(self.root), settings=app.settings, initial_root=self.game, discover=False)
        self.assertFalse(again.auto_fix_loader)
        self.assertIn("Off", again.autofix_btn.cget("text"))

        smod.set_game_running_override(lambda: True)
        try:
            app.delete_mod(self.row("combo.asi")["mod"], confirmed=True)
        finally:
            smod.set_game_running_override(None)
        self.assertIn("Close Nioh 3 before deleting", app.status.cget("text"))
        self.assertTrue(os.path.isfile(self.g("combo.asi")))
        self.assertIn("*.dll", shrine_tk.IMPORT_TYPES)

    def test_mod_packs_create_switch_edit_and_ungroup(self):
        app = self.app
        for n in ("one", "two", "three"):
            write(self.g(n + ".asi"), b"X")
        app.refresh()
        app.save_pack(None, "My Pack", ["one.asi", "two.asi"])
        pack_id = next(iter(app.pack_cards))
        self.assertIn("2/2 on", app.pack_cards[pack_id]["title"].cget("text"))
        shown = [r["mod"].name for r in app.rows]
        self.assertNotIn("one.asi", shown)  # inside the closed card
        self.assertIn("three.asi", shown)
        app.open_pack(pack_id, True)
        self.assertIn("one.asi", [r["mod"].name for r in app.rows])

        app.pack_cards[pack_id]["switch"].invoke()
        self.assertFalse(os.path.exists(self.g("one.asi")) or os.path.exists(self.g("two.asi")))
        self.assertTrue(os.path.exists(self.g("three.asi")))
        self.assertEqual(app.pack_cards[pack_id]["switch"].cget("text"), "Off")
        self.assertIn("My Pack turned Off (2 modules)", app.status.cget("text"))
        app.pack_cards[pack_id]["switch"].invoke()
        self.assertTrue(os.path.exists(self.g("one.asi")) and os.path.exists(self.g("two.asi")))

        app.search_var.set("two")  # a hit inside a pack has its own row
        self.assertEqual([r["mod"].name for r in app.rows], ["two.asi"])
        app.search_var.set("")
        with self.assertRaisesRegex(lib.ShrineError, "at least 2"):
            app.save_pack("My Pack", "My Pack", ["one.asi"])
        app.save_pack("My Pack", "Renamed", ["one.asi", "three.asi"])
        self.assertEqual(self.lib._read_custom_packs_grouped(), {"Renamed": ["one.asi", "three.asi"]})
        app.ungroup_pack("Renamed")
        self.assertEqual(app.pack_cards, {})
        self.assertTrue(os.path.exists(self.g("one.asi")))

    def test_mod_pack_dialog_shows_why_it_cannot_save_and_then_saves(self):
        app = self.app
        for n in ("one", "two"):
            write(self.g(n + ".asi"), b"X")
        app.refresh()
        seen = []

        def drive(top):
            def widgets(w):
                return [w] + [x for c in w.winfo_children() for x in widgets(c)]
            every = widgets(top)
            boxes = [w for w in every if w.winfo_class() == "Checkbutton" and w.cget("text") in ("one.asi", "two.asi")]
            button = next(w for w in every if w.winfo_class() == "Label" and w.cget("text") == "Create pack")
            next(w for w in every if w.winfo_class() == "Entry").insert(0, "Pair")
            button.invoke()
            seen.append([w.cget("text") for w in every if w.winfo_class() == "Label"])
            for b in boxes:
                b.invoke()
            button.invoke()
        with mock.patch.object(self.root, "wait_window", side_effect=drive), \
                mock.patch("tkinter.Toplevel.grab_set"), mock.patch("tkinter.Toplevel.transient"):
            app.open_pack_dialog()
        self.assertTrue(any("at least 2 mods" in t for t in seen[0]))
        self.assertEqual([m.pack_name for m in self.lib.read() if m.name in ("one.asi", "two.asi")], ["Pair", "Pair"])

    def test_enable_at_start_button(self):
        app = self.app
        write(self.g("cancel.asi"), b"C")
        write(self.g("cancel.ini"), b"[cancel]\nenabled_at_start=0\nhotkey_vk=118\n")
        app.refresh()

        def texts():
            def walk(w):
                return [w] + [x for c in w.winfo_children() for x in walk(c)]
            return [w.cget("text") for w in walk(self.row("cancel.asi")["frame"]) if w.winfo_class() == "Label"]
        self.assertTrue(any("until you press F7" in t for t in texts()))
        app.enable_at_start(self.row("cancel.asi")["mod"])
        self.assertNotIn("Enable at start", texts())
        with open(self.g("cancel.ini"), encoding="utf-8") as fh:
            self.assertIn("enabled_at_start=1", fh.read())
        self.assertIn("Set enabled_at_start=1 in cancel.ini", app.status.cget("text"))

    def test_no_empty_window_stays_without_the_drag_and_drop_library(self):
        import shrine_tk
        made = []

        class Broken:
            @staticmethod
            def Tk():
                shrine_tk.tk._default_root = None
                made.append(shrine_tk.tk.Tk())
                raise RuntimeError("Unable to load tkdnd library.")
        with mock.patch.object(shrine_tk, "TkinterDnD", Broken):
            root = shrine_tk.make_root()
        try:
            with self.assertRaises(shrine_tk.tk.TclError):
                made[0].winfo_exists()
            self.assertTrue(root.winfo_exists())
        finally:
            root.destroy()


class Layout2(Base):
    def _setup_layout2(self):
        l2 = os.path.join(self.tmp, "l2")
        for sub in ("Mods/StyleMeter", "Mods/CustomMod", "Mods/CamKi", "Mods/EmptyData",
                    "Performance/EngineFix", "UI/MiniHud"):
            os.makedirs(os.path.join(l2, sub))
        write(os.path.join(l2, "Nioh3.exe"), b"MZ")
        write(os.path.join(l2, "Nioh3Engine.asi"), b"ENGINE-ASI")
        write(os.path.join(l2, "Mods/StyleMeter/Nioh3StyleMeter.dll"), b"STYLE-DLL-BYTES")
        write(os.path.join(l2, "Mods/StyleMeter/manifest.ini"),
              b"; Style Meter manifest\n[Mod]\nName=StyleMeter\nDisplayName=Style Meter\nDll=Nioh3StyleMeter.dll\n\n[Row]\nLabel=Turn on\n")
        write(os.path.join(l2, "Mods/CustomMod/CustomMod.dll"), b"CUSTOM-DLL-BYTES")
        write(os.path.join(l2, "Mods/CamKi/Nioh3CamKiProbe.dll"), b"CAMKI-DLL-BYTES")
        write(os.path.join(l2, "Mods/EmptyData/readme.txt"), b"data only")
        write(os.path.join(l2, "Performance/EngineFix/Nioh3EngineFix.dll"), b"EF-DLL-BYTES")
        write(os.path.join(l2, "UI/MiniHud/MiniHud.dll"), b"HUD-DLL-BYTES")
        write(os.path.join(l2, "UI/MiniHud/manifest.ini"),
              b"[Mod]\nName=MiniHud\nDisplayName=Mini HUD\nDll=MiniHud.dll\n")
        return l2

    def test_no_layout2_scan_without_engine_asi(self):
        l1 = os.path.join(self.tmp, "l1-only")
        os.makedirs(os.path.join(l1, "Mods/StyleMeter"))
        write(os.path.join(l1, "Nioh3.exe"), b"MZ")
        write(os.path.join(l1, "Mods/StyleMeter/Nioh3StyleMeter.dll"), b"STYLE")
        self.assertEqual(lib.Library(l1).read(), [])

    def test_discover_mods_performance_ui_and_manifests(self):
        l2 = self._setup_layout2()
        for ih in ("DarkRealm", "BossInsert", "EnemyAI", "TokoyamiWatch", "PlayerLog"):
            os.makedirs(os.path.join(l2, "Mods", ih), exist_ok=True)
            write(os.path.join(l2, "Mods", ih, f"Nioh3{ih}.dll"), b"HELPER")
        mods = {m.name: m for m in lib.Library(l2).read()}
        self.assertNotIn("Nioh3Engine.asi", mods)
        for ih in ("DarkRealm", "TokoyamiWatch", "PlayerLog"):
            self.assertNotIn(f"Mods/{ih}", mods)
        for own, part in (("BossInsert", "combat"), ("EnemyAI", "combat")):  # 2.0.28: their own cards; menu redesign: both under Combat & Gameplay
            self.assertIn(f"Mods/{own}", mods)
            self.assertEqual(mods[f"Mods/{own}"].sub_pack_id, "subpack:" + part)
        self.assertIn("Mods/StyleMeter", mods)
        self.assertEqual(mods["Mods/StyleMeter"].pack_id, "pack:side-mods")
        self.assertEqual(mods["Performance/EngineFix"].pack_id, "pack:engine-fix")
        self.assertEqual(mods["Mods/StyleMeter"].display_name, "Style Meter")
        self.assertEqual(mods["Mods/StyleMeter"].module_key, "StyleMeter")
        self.assertTrue(mods["Mods/StyleMeter"].enabled)
        self.assertIn("Mods/CustomMod", mods)
        self.assertEqual(mods["Mods/CustomMod"].display_name, "")
        self.assertIn("Mods/CamKi", mods)
        self.assertIn("Performance/EngineFix", mods)
        self.assertIn("UI/MiniHud", mods)
        self.assertEqual(mods["UI/MiniHud"].display_name, "Mini HUD")
        self.assertFalse(any("EmptyData" in k for k in mods))

    def test_atomic_ini_toggle_preserves_comments_sections_and_dlls(self):
        l2 = self._setup_layout2()
        L = lib.Library(l2)
        style_dll = os.path.join(l2, "Mods/StyleMeter/Nioh3StyleMeter.dll")
        ef_dll = os.path.join(l2, "Performance/EngineFix/Nioh3EngineFix.dll")
        style_sha = sha(style_dll)
        ef_sha = sha(ef_dll)

        # Toggle when Nioh3Engine.ini doesn't exist yet -> creates atomically
        style = next(m for m in L.read() if m.name == "Mods/StyleMeter")
        self.assertFalse(L.toggle(style))
        ini_path = os.path.join(l2, "Nioh3Engine.ini")
        self.assertTrue(os.path.isfile(ini_path))
        with open(ini_path, "r", encoding="utf-8") as f:
            txt = f.read()
        self.assertIn("[Mods]", txt)
        self.assertIn("StyleMeter=0", txt)
        self.assertTrue(os.path.isfile(style_dll))
        self.assertFalse(os.path.exists(style_dll + lib.PARKED))
        self.assertEqual(sha(style_dll), style_sha)
        self.assertFalse([n for n in os.listdir(l2) if n.startswith(lib.TEMP_PREFIX)])
        self.assertFalse(next(m for m in lib.Library(l2).read() if m.name == "Mods/StyleMeter").enabled)

        # Rich existing Nioh3Engine.ini with comments, other sections, inline comments
        rich = (
            "; Top engine comment\n"
            "[General]\n"
            "LogLevel=2\n"
            "StyleMeter=0\n"
            "\n"
            "[Mods]\n"
            "; Keep this comment\n"
            "EngineFix = 1 ; keep inline\n"
            "StyleMeter=0\n"
            "\n"
            "; Plugins comment\n"
            "[Plugins]\n"
            "StyleMeter=1\n"
        )
        write(ini_path, rich.encode("utf-8"))
        mods = {m.name: m for m in lib.Library(l2).read()}
        self.assertFalse(mods["Mods/StyleMeter"].enabled)
        self.assertTrue(mods["Performance/EngineFix"].enabled)

        # In-place update preserves spacing & inline comment
        self.assertFalse(L.toggle(mods["Performance/EngineFix"]))
        with open(ini_path, "r", encoding="utf-8") as f:
            after_ef = f.read()
        self.assertIn("EngineFix = 0 ; keep inline", after_ef)
        self.assertIn("; Top engine comment", after_ef)
        self.assertIn("LogLevel=2", after_ef)
        self.assertIn("; Keep this comment", after_ef)
        self.assertIn("; Plugins comment", after_ef)
        self.assertIn("[Plugins]\nStyleMeter=1", after_ef)
        self.assertEqual(sha(ef_dll), ef_sha)

        # Inserting a new key places it inside [Mods], before [Plugins]
        hud = next(m for m in lib.Library(l2).read() if m.name == "UI/MiniHud")
        self.assertFalse(L.toggle(hud))
        with open(ini_path, "r", encoding="utf-8") as f:
            after_hud = f.read()
        self.assertTrue(after_hud.index("[Mods]") < after_hud.index("MiniHud=0") < after_hud.index("[Plugins]"))

        # Re-enabling StyleMeter updates [Mods] only, leaving [General] StyleMeter=0 untouched
        style_off = next(m for m in lib.Library(l2).read() if m.name == "Mods/StyleMeter")
        self.assertTrue(L.toggle(style_off))
        self.assertTrue(next(m for m in lib.Library(l2).read() if m.name == "Mods/StyleMeter").enabled)
        with open(ini_path, "r", encoding="utf-8") as f:
            after_on = f.read()
        gen_block = after_on[after_on.index("[General]"):after_on.index("[Mods]")]
        self.assertIn("StyleMeter=0", gen_block)

        # UTF-16 LE BOM preservation
        u16_text = "[General]\r\n; 技能\r\nLogLevel=1\r\n"
        write(ini_path, b"\xff\xfe" + u16_text.encode("utf-16-le"))
        self.assertFalse(L.toggle(next(m for m in lib.Library(l2).read() if m.name == "Mods/StyleMeter")))
        with open(ini_path, "rb") as f:
            raw = f.read()
        self.assertTrue(raw.startswith(b"\xff\xfe"))
        decoded = raw[2:].decode("utf-16-le")
        self.assertIn("技能", decoded)
        self.assertIn("[Mods]", decoded)
        self.assertIn("StyleMeter=0", decoded)

    def test_layout2_security_conflicts_and_nicknames(self):
        l2 = self._setup_layout2()
        L = lib.Library(l2)
        with self.assertRaises(lib.ShrineError):
            L.toggle(lib.Mod(name="Mods/../Nioh3.exe", enabled=True, size=0))
        with self.assertRaises(lib.ShrineError):
            L.set_title("Mods/../Nioh3.exe", "Bad")

        L.set_title("Mods/StyleMeter", "Rank Tracker")
        m = next(m for m in lib.Library(l2).read() if m.name == "Mods/StyleMeter")
        self.assertEqual(m.title, "Rank Tracker")
        self.assertEqual(m.shown_name, "Rank Tracker")
        L.set_title("Mods/StyleMeter", "")
        m = next(m for m in lib.Library(l2).read() if m.name == "Mods/StyleMeter")
        self.assertEqual(m.shown_name, "Style Meter")

        # Duplicate module key across groups -> conflict, refused to toggle
        os.makedirs(os.path.join(l2, "Performance/StyleMeter"))
        write(os.path.join(l2, "Performance/StyleMeter/StyleMeter.dll"), b"DUP")
        dup = next(m for m in lib.Library(l2).read() if m.name == "Mods/StyleMeter")
        self.assertTrue(dup.conflict)
        self.assertIn("Performance/StyleMeter/StyleMeter.dll", dup.clash_text)
        with self.assertRaises(lib.ShrineError):
            L.toggle(dup)


class Search(Base):
    def test_matches_filename_nickname_displayname_and_words(self):
        m = lib.Mod(name="Mods/StyleMeter", enabled=True, size=10,
                    title="Night training", display_name="Style Meter", module_key="StyleMeter")
        self.assertTrue(lib.matches_query(m, ""))
        self.assertTrue(lib.matches_query(m, "   "))
        self.assertTrue(lib.matches_query(m, "NIGHT"))
        self.assertTrue(lib.matches_query(m, "stylemeter"))
        self.assertTrue(lib.matches_query(m, "style meter"))
        self.assertTrue(lib.matches_query(m, "night style"))
        self.assertFalse(lib.matches_query(m, "enginefix"))

    def test_filter_categories_hides_empty_while_searching(self):
        m1 = lib.Mod(name="A.asi", enabled=True, size=10, title="Alpha")
        m2 = lib.Mod(name="B.asi", enabled=True, size=10)
        by_name = {"a.asi": m1, "b.asi": m2}
        cats = [
            lib.Category("One", ["A.asi"]),
            lib.Category("Empty", []),
            lib.Category("Two", ["B.asi"]),
        ]
        all_cats = lib.filter_categories(cats, by_name, "")
        self.assertEqual([c.name for c in all_cats], ["One", "Empty", "Two"])
        filtered = lib.filter_categories(cats, by_name, "alpha")
        self.assertEqual([(c.name, c.mods) for c in filtered], [("One", ["A.asi"])])



# Nioh 3 Skill Mod v2.2 (P3.00.02) layout: file names and folders of the real release, synthetic bytes.
SKILL_V22_FILES = (
    "dinput8.dll", "Nioh3SkillMod.asi", "README.txt",
    "Nioh3SkillMod/SkillConfig_v2.2.yaml", "Nioh3SkillMod/SkillMod.default.yaml",
    "Nioh3SkillMod/v2.2_NG_Ninja_A.png", "Nioh3SkillMod/v2.2_Samurai_DIR.png",
    "Nioh3SkillMod/scripts/manifest.json", "Nioh3SkillMod/scripts/manifest.lua", "Nioh3SkillMod/scripts/monitor.lua",
    "Nioh3SkillMod/scripts/movelabels.lua", "Nioh3SkillMod/scripts/prelude.lua", "Nioh3SkillMod/scripts/runtime.lua",
    "Nioh3SkillMod/scripts/SkillConfig.DIR.default.yaml", "Nioh3SkillMod/scripts/SkillConfig.L2.default.yaml",
    "Nioh3SkillMod/scripts/defaults/SkillMod.default_v1.8.yaml", "Nioh3SkillMod/scripts/defaults/SkillMod.default_v2.1.yaml",
    "Nioh3SkillMod/scripts/items/1.enable.lua", "Nioh3SkillMod/scripts/items/318.enable.lua",
    "Nioh3SkillMod/scripts/items/318.disable.lua", "Nioh3SkillMod/scripts/items/357.enable.lua",
    "Nioh3SkillMod/scripts/ng3/clip_manifest_ng3.json", "Nioh3SkillMod/scripts/ng3/n3_ryu_template.json",
    "Nioh3SkillMod/scripts/ngs2/clip_manifest.json", "Nioh3SkillMod/scripts/ngs2/g2a_jointlimits.json",
    "Nioh3SkillMod/scripts/ngs2/n3_sword_template.json",
)


def skill_v22_bytes(name):
    return b"MZ Ultimate-ASI-Loader v22" if name == "dinput8.dll" else ("v2.2 " + name).encode()


class SkillModV22Drop(Base):
    def zip22(self):
        z = os.path.join(self.tmp, "Nioh3SkillMod V2.2 P3.00.02.zip")
        with zipfile.ZipFile(z, "w") as zf:
            for f in SKILL_V22_FILES:
                zf.writestr(f, skill_v22_bytes(f))
        return z

    def folder22(self):
        d = os.path.join(self.tmp, "extracted")
        for f in SKILL_V22_FILES:
            p = os.path.join(d, *f.split("/"))
            os.makedirs(os.path.dirname(p), exist_ok=True)
            write(p, skill_v22_bytes(f))
        return d

    def install_v19(self, on=True):
        write(self.g("Nioh3SkillMod.asi" if on else "Nioh3SkillMod.asi" + lib.PARKED), b"v1.9 asi")
        write(self.g("dinput8.dll"), b"MZ Ultimate-ASI-Loader v19")
        os.makedirs(os.path.join(self.game, "Nioh3SkillMod", "scripts", "items"))
        write(os.path.join(self.game, "Nioh3SkillMod", "SkillMod.yaml"), b"general:\n  menu_key: F6\n")
        write(os.path.join(self.game, "Nioh3SkillMod", "SkillConfig_v1.9.yaml"), b"slots: mine\n")
        write(os.path.join(self.game, "Nioh3SkillMod", "scripts", "runtime.lua"), b"-- v1.9 runtime\n")

    def all_data(self, game=None):
        game = game or self.game
        for f in SKILL_V22_FILES:
            if f.startswith("Nioh3SkillMod/"):
                p = os.path.join(game, *f.split("/"))
                if not os.path.isfile(p) or open(p, "rb").read() != skill_v22_bytes(f):
                    return False
        return True

    def backup_dir(self):
        found = [n for n in os.listdir(self.game) if n.startswith(lib.IMPORT_BACKUP_PREFIX)]
        return os.path.join(self.game, found[0]) if found else None

    def test_fresh_zip_mirrors_whole_layout(self):
        ok, err = self.lib.import_paths([self.zip22()])
        self.assertEqual((ok, err), (["Nioh3SkillMod.asi"], []))
        self.assertTrue(os.path.exists(self.g("Nioh3SkillMod.asi.shrine-off")))
        self.assertFalse(os.path.exists(self.g("Nioh3SkillMod.asi")))
        self.assertEqual(lib.scan_ual_loaders(self.game), ["dinput8.dll"])
        self.assertTrue(self.all_data())
        self.assertTrue(self.protected_intact())  # the pack's README.txt never replaces the existing readme.txt

    def test_update_over_v19_on_keeps_state_yaml_and_loader(self):
        self.install_v19(on=True)
        ok, err = self.lib.import_paths([self.zip22()])
        self.assertEqual(err, [])
        self.assertEqual(open(self.g("Nioh3SkillMod.asi"), "rb").read(), skill_v22_bytes("Nioh3SkillMod.asi"))
        self.assertFalse(os.path.exists(self.g("Nioh3SkillMod.asi" + lib.PARKED)))
        bak = self.backup_dir()
        self.assertIsNotNone(bak)
        self.assertEqual(open(os.path.join(bak, "Nioh3SkillMod.asi"), "rb").read(), b"v1.9 asi")
        self.assertEqual(open(os.path.join(bak, "Nioh3SkillMod", "scripts", "runtime.lua"), "rb").read(), b"-- v1.9 runtime\n")
        self.assertTrue(self.all_data())
        self.assertEqual(open(os.path.join(self.game, "Nioh3SkillMod", "SkillMod.yaml"), "rb").read(), b"general:\n  menu_key: F6\n")
        self.assertEqual(open(os.path.join(self.game, "Nioh3SkillMod", "SkillConfig_v1.9.yaml"), "rb").read(), b"slots: mine\n")
        self.assertEqual(open(self.g("dinput8.dll"), "rb").read(), b"MZ Ultimate-ASI-Loader v19")
        self.assertFalse(os.path.exists(self.g("winmm.dll")))

    def test_update_over_v19_off_stays_off(self):
        self.install_v19(on=False)
        ok, err = self.lib.import_paths([self.zip22()])
        self.assertEqual(err, [])
        self.assertFalse(os.path.exists(self.g("Nioh3SkillMod.asi")))
        self.assertEqual(open(self.g("Nioh3SkillMod.asi" + lib.PARKED), "rb").read(), skill_v22_bytes("Nioh3SkillMod.asi"))

    def test_same_zip_twice_is_a_noop(self):
        z = self.zip22()
        self.lib.import_paths([z])
        ok, err = self.lib.import_paths([z])
        self.assertEqual(err, [])
        self.assertIsNone(self.backup_dir())
        self.assertTrue(self.all_data())

    def test_picked_items_import_as_one_skill_mod(self):
        self.install_v19(on=True)
        d = self.folder22()
        picked = [os.path.join(d, n) for n in ("dinput8.dll", "Nioh3SkillMod.asi", "README.txt", "Nioh3SkillMod")]
        ok, err = self.lib.import_paths(picked)
        self.assertEqual((ok, err), (["Nioh3SkillMod.asi"], []))
        self.assertTrue(self.all_data())
        self.assertEqual(open(self.g("Nioh3SkillMod.asi"), "rb").read(), skill_v22_bytes("Nioh3SkillMod.asi"))
        self.assertTrue(all(os.path.exists(p) for p in picked))

    def test_data_folder_only_lands_as_itself(self):
        d = self.folder22()
        ok, err = self.lib.import_paths([os.path.join(d, "Nioh3SkillMod")])
        self.assertEqual(err, [])
        self.assertTrue(self.all_data())
        self.assertFalse(os.path.exists(self.g("scripts")))

    def test_player_edited_slot_yaml_is_kept_with_soft_note(self):
        z = self.zip22()
        self.lib.import_paths([z])
        p = os.path.join(self.game, "Nioh3SkillMod", "SkillConfig_v2.2.yaml")
        write(p, b"slots: edited\n")
        ok, err = self.lib.import_paths([z])
        self.assertEqual(err, [])
        self.assertEqual(open(p, "rb").read(), b"slots: edited\n")
        self.assertTrue(any("kept your existing" in n for n in self.lib.soft_notes))


class AnyFileDrop(Base):
    def test_unknown_types_mirrored_with_soft_notes(self):
        write(self.g("shared.dat"), b"old shared")
        write(self.g("CoolMod.ini"), b"mine=1\n")
        exe = open(self.g("Nioh3.exe"), "rb").read()
        z = os.path.join(self.tmp, "CoolMod-1.2.zip")
        names = ["CoolMod-1.2/CoolMod.asi", "CoolMod-1.2/CoolMod.ini", "CoolMod-1.2/data/thing.xyz", "CoolMod-1.2/data/blob",
                 "CoolMod-1.2/tools/helper.exe", "CoolMod-1.2/plugins/Extra.dll", "CoolMod-1.2/shared.dat",
                 "CoolMod-1.2/Nioh3.exe", "CoolMod-1.2/__MACOSX/._CoolMod.asi"]
        with zipfile.ZipFile(z, "w") as zf:
            for n in names:
                zf.writestr(n, ("new " + n).encode())
        ok, err = self.lib.import_paths([z])
        self.assertEqual(err, [])
        self.assertIn("CoolMod.asi", ok)
        self.assertIn("plugins/Extra.dll", ok)
        self.assertTrue(os.path.exists(self.g("CoolMod.asi.shrine-off")))
        self.assertTrue(os.path.exists(os.path.join(self.game, "plugins", "Extra.dll.shrine-off")))
        self.assertTrue(os.path.exists(os.path.join(self.game, "data", "thing.xyz")))
        self.assertTrue(os.path.exists(os.path.join(self.game, "data", "blob")))
        self.assertTrue(os.path.exists(os.path.join(self.game, "tools", "helper.exe")))
        self.assertFalse(os.path.exists(os.path.join(self.game, "__MACOSX")))
        soft = " | ".join(self.lib.soft_notes)
        self.assertIn(".xyz", soft)
        self.assertIn("(no extension)", soft)
        self.assertIn("never runs", soft)
        self.assertIn("never replaced", soft)
        self.assertEqual(open(self.g("Nioh3.exe"), "rb").read(), exe)
        self.assertEqual(open(self.g("shared.dat"), "rb").read(), b"new CoolMod-1.2/shared.dat")
        bak = [n for n in os.listdir(self.game) if n.startswith(lib.IMPORT_BACKUP_PREFIX)]
        self.assertEqual(len(bak), 1)
        self.assertEqual(open(os.path.join(self.game, bak[0], "shared.dat"), "rb").read(), b"old shared")
        self.assertEqual(open(self.g("CoolMod.ini"), "rb").read(), b"mine=1\n")
        self.assertTrue(self.protected_intact())

    def test_single_unknown_file_and_plain_folder(self):
        p = self.src("preset.weird", b"x")
        ok, err = self.lib.import_paths([p])
        self.assertEqual(err, [])
        self.assertTrue(os.path.exists(self.g("preset.weird")))
        self.assertTrue(any(".weird" in n for n in self.lib.soft_notes))
        presets = os.path.join(self.tmp, "MyPresets")
        os.makedirs(os.path.join(presets, "sub"))
        write(os.path.join(presets, "a.fx"), b"fx")
        write(os.path.join(presets, "sub", "b.cube"), b"lut")
        ok, err = self.lib.import_paths([presets])
        self.assertEqual(err, [])
        self.assertTrue(os.path.exists(os.path.join(self.game, "MyPresets", "a.fx")))
        self.assertTrue(os.path.exists(os.path.join(self.game, "MyPresets", "sub", "b.cube")))

    def test_existing_non_loader_dinput8_is_kept(self):
        write(self.g("dinput8.dll"), b"OTHER PROXY")
        z = os.path.join(self.tmp, "with-proxy.zip")
        with zipfile.ZipFile(z, "w") as zf:
            zf.writestr("Thing.asi", b"T")
            zf.writestr("dinput8.dll", b"SOME PROXY")
            zf.writestr("Thing.cfgx", b"c")
        ok, err = self.lib.import_paths([z])
        self.assertEqual(err, [])
        self.assertEqual(open(self.g("dinput8.dll"), "rb").read(), b"OTHER PROXY")
        self.assertTrue(os.path.exists(self.g("Thing.asi.shrine-off")))

    def test_path_escape_refused_and_nothing_written(self):
        z = os.path.join(self.tmp, "evil.zip")
        with zipfile.ZipFile(z, "w") as zf:
            zf.writestr("ok.txt", b"1")
            zf.writestr("../escape.txt", b"2")
            zf.writestr("a/../../escape2.txt", b"3")
        before = sorted(os.listdir(self.game))
        ok, err = self.lib.import_paths([z])
        self.assertEqual(len(err), 1)
        self.assertFalse(os.path.exists(os.path.join(self.tmp, "escape.txt")))
        self.assertFalse(os.path.exists(os.path.join(self.tmp, "escape2.txt")))
        self.assertEqual(sorted(os.listdir(self.game)), before)

    def test_drop_from_inside_game_folder_refused(self):
        write(self.g("inside.weird"), b"i")
        ok, err = self.lib.import_paths([self.g("inside.weird")])
        self.assertEqual((ok, len(err)), ([], 1))

    def test_symlinked_file_in_pack_is_skipped(self):
        box = os.path.join(self.tmp, "linky")
        os.makedirs(box)
        write(os.path.join(box, "Real.asi"), b"R")
        target = os.path.join(self.tmp, "secret.bin")
        write(target, b"SECRET")
        try:
            os.symlink(target, os.path.join(box, "leak.bin"))
        except (OSError, NotImplementedError):
            self.skipTest("this platform/user cannot create symlinks")
        ok, err = self.lib.import_paths([box])
        self.assertEqual(err, [])
        self.assertFalse(os.path.exists(self.g("leak.bin")))
        self.assertTrue(any("link" in n for n in self.lib.soft_notes))

    def test_several_asi_picked_import_one_by_one(self):
        a = self.src("PickA.asi", b"A")
        b = self.src("PickB.asi", b"B")
        ok, err = self.lib.import_paths([a, b])
        self.assertEqual((sorted(ok), err), (["PickA.asi", "PickB.asi"], []))


class SkillPack(Base):
    def pack(self, loader=b"Ultimate-ASI-Loader-SKILL"):
        box = os.path.join(self.tmp, "pack")
        os.makedirs(os.path.join(box, "Nioh3SkillMod", "SkillConfig"), exist_ok=True)
        write(os.path.join(box, "Nioh3SkillMod.asi"), b"SKILLASI")
        write(os.path.join(box, "dinput8.dll"), loader)
        write(os.path.join(box, "Nioh3SkillMod", "SkillConfig", "keep.txt"), b"options")
        return box

    def test_keeps_an_existing_asi_loader(self):
        mine = b"Ultimate-ASI-Loader-MINE"
        write(self.g("dinput8.dll"), mine)
        note = self.lib.import_skill_pack(self.pack())
        self.assertIn("already named dinput8.dll", note)
        self.assertEqual(open(self.g("dinput8.dll"), "rb").read(), mine)
        self.assertFalse(os.path.exists(self.g("winmm.dll")))
        self.assertFalse(os.path.exists(self.g("version.dll")))
        self.assertTrue(os.path.exists(self.g("Nioh3SkillMod.asi.shrine-off")))
        self.assertFalse(os.path.exists(self.g("Nioh3SkillMod.asi")))
        self.assertEqual(open(os.path.join(self.g("Nioh3SkillMod"), "SkillConfig", "keep.txt"), "rb").read(), b"options")
        self.assertTrue(self.protected_intact())
        dropped = os.path.join(self.tmp, "drop-game")
        os.makedirs(dropped)
        write(os.path.join(dropped, "Nioh3.exe"), b"MZ")
        write(os.path.join(dropped, "dinput8.dll"), mine)
        ok, err = lib.Library(dropped).import_paths([self.pack()])
        self.assertEqual(err, [])
        self.assertEqual(ok, ["Nioh3SkillMod.asi"])
        self.assertEqual(open(os.path.join(dropped, "dinput8.dll"), "rb").read(), mine)
        self.assertFalse(os.path.exists(os.path.join(dropped, "winmm.dll")))

    def test_other_dinput_moves_loader_to_winmm_or_version(self):
        other = b"reshade.me"
        write(self.g("dinput8.dll"), other)
        note = self.lib.import_skill_pack(self.pack())
        self.assertIn("winmm.dll", note)
        self.assertEqual(open(self.g("dinput8.dll"), "rb").read(), other)
        self.assertEqual(open(self.g("winmm.dll"), "rb").read(), b"Ultimate-ASI-Loader-SKILL")
        self.assertFalse(os.path.exists(self.g("version.dll")))
        taken = os.path.join(self.tmp, "version-game")
        os.makedirs(taken)
        write(os.path.join(taken, "Nioh3.exe"), b"MZ")
        write(os.path.join(taken, "dinput8.dll"), other)
        write(os.path.join(taken, "winmm.dll"), b"taken")
        moved = lib.Library(taken).import_skill_pack(self.pack())
        self.assertIn("version.dll", moved)
        self.assertEqual(open(os.path.join(taken, "winmm.dll"), "rb").read(), b"taken")
        self.assertEqual(open(os.path.join(taken, "dinput8.dll"), "rb").read(), other)
        self.assertEqual(open(os.path.join(taken, "version.dll"), "rb").read(), b"Ultimate-ASI-Loader-SKILL")

    def test_existing_loader_at_winmm_is_reused_never_a_second_copy(self):
        # Linux report: kassent's plugin loader at dinput8.dll + an ASI loader at winmm.dll; a second copy at
        # version.dll would load every .asi twice.
        other = b"nioh3_plugin_initialize kassent"
        mine = b"Ultimate-ASI-Loader-MINE"
        write(self.g("dinput8.dll"), other)
        write(self.g("winmm.dll"), mine)
        note = self.lib.import_skill_pack(self.pack())
        self.assertIn("already named winmm.dll", note)
        self.assertEqual(open(self.g("winmm.dll"), "rb").read(), mine)
        self.assertEqual(open(self.g("dinput8.dll"), "rb").read(), other)
        self.assertFalse(os.path.exists(self.g("version.dll")))
        self.assertEqual(lib.scan_ual_loaders(self.game), ["winmm.dll"])

    def test_loader_of_another_version_at_dinput8_is_reused(self):
        write(self.g("dinput8.dll"), b"MZ IsUltimateASILoader v5")
        note = self.lib.import_skill_pack(self.pack())
        self.assertIn("already named dinput8.dll", note)
        self.assertEqual(open(self.g("dinput8.dll"), "rb").read(), b"MZ IsUltimateASILoader v5")
        self.assertFalse(os.path.exists(self.g("winmm.dll")))

    def test_zip_and_full_names_copy_nothing(self):
        other = b"reshade.me"
        zpath = os.path.join(self.tmp, "skill.zip")
        with zipfile.ZipFile(zpath, "w") as zf:
            zf.writestr("Nioh3SkillMod.asi", b"SKILLASI")
            zf.writestr("dinput8.dll", b"Ultimate-ASI-Loader-SKILL")
            zf.writestr("Nioh3SkillMod/SkillConfig/keep.txt", b"options")
        write(self.g("dinput8.dll"), other)
        self.lib.import_mod(zpath)
        self.assertEqual(open(self.g("winmm.dll"), "rb").read(), b"Ultimate-ASI-Loader-SKILL")
        self.assertEqual(open(self.g("dinput8.dll"), "rb").read(), other)
        self.assertEqual(open(os.path.join(self.g("Nioh3SkillMod"), "SkillConfig", "keep.txt"), "rb").read(), b"options")
        blocked = os.path.join(self.tmp, "blocked")
        os.makedirs(blocked)
        write(os.path.join(blocked, "Nioh3.exe"), b"MZ")
        write(os.path.join(blocked, "dinput8.dll"), other)
        write(os.path.join(blocked, "winmm.dll"), b"taken-win")
        write(os.path.join(blocked, "version.dll"), b"taken-ver")
        before = sorted(os.listdir(blocked))
        with self.assertRaises(lib.ShrineError):
            lib.Library(blocked).import_skill_pack(self.pack())
        self.assertEqual(sorted(os.listdir(blocked)), before)


class SettingsTab(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.mkdtemp(prefix="shrine-settings-")
        self.game = os.path.join(self.tmp, "game")
        os.makedirs(os.path.join(self.game, "Performance", "EngineFix"))
        os.makedirs(os.path.join(self.game, "Mods", "Training"))
        os.makedirs(os.path.join(self.game, "Mods", "StyleMeter"))
        write(os.path.join(self.game, "Nioh3.exe"), b"MZ")
        write(os.path.join(self.game, "Nioh3Engine.asi"), b"ENGINE")
        write(os.path.join(self.game, "Performance", "EngineFix", "Nioh3EngineFix.dll"), b"EF")
        write(os.path.join(self.game, "Mods", "Training", "Nioh3Training.dll"), b"TR")
        write(os.path.join(self.game, "Mods", "StyleMeter", "Nioh3StyleMeter.dll"), b"SM")
        self.ef_ini = os.path.join(self.game, "Performance", "EngineFix", "Nioh3EngineFix.ini")
        write(
            self.ef_ini,
            b"; Header comment\r\n[General]\r\nEnabled = 1 ; keep note\r\nUnknownKey=stay\r\n\r\n[Overlay]\r\nFpsCounter = 0 ; keep fps\r\nBrightness=1.0\r\n",
        )
        self.menu_ini = os.path.join(self.game, "Mods", "Tools", "Menu", "Nioh3Menu.ini")  # [Overlay] is the menu's
        os.makedirs(os.path.dirname(self.menu_ini))
        shutil.copyfile(self.ef_ini, self.menu_ini)
        write(
            os.path.join(self.game, "Mods", "StyleMeter", "manifest.ini"),
            (
                "[Mod]\nName=StyleMeter\nDisplayName=Style Meter\nDll=Nioh3StyleMeter.dll\nIni=Nioh3Training.ini\nIniIn=root\n\n"
                "[Row]\nType=toggle\nLabel=Turn on\nSection=StyleMeter\nKey=StyleMeter\nDefault=0\n\n"
                "[Row]\nType=slider\nLabel=Size (%)\nSection=StyleMeter\nKey=StyleMeterScale\nDefault=100\nMin=25\nMax=400\nStep=25\n"
            ).encode("utf-8"),
        )
        smod.set_game_running_override(lambda: False)

    def tearDown(self):
        smod.set_game_running_override(None)
        shutil.rmtree(self.tmp, ignore_errors=True)

    def test_type_line_for_mod_forge_is_no_help_text(self):
        ini = os.path.join(self.game, "Mods", "Training", "Nioh3Training.ini")
        text = b"[Practice]\r\n; Which weather.\r\n; Type: number\r\nWeather=0\r\n"
        write(ini, text)
        write(ini + ".default", text)
        items = [i for c in smod.SettingsStore(self.game).categories for i in c.items if i.key == "Weather"]
        self.assertEqual([(i.help, i.value) for i in items], [("Which weather.", "0")])  # and once: the .default is no second ini

    def test_a_manifest_names_the_heading_of_its_settings_page(self):
        for name, heading in (("HeadLoose", "installed MODS"), ("HeadZNew", "weather things"), ("HeadCase", "CAMERA & look"), ("HeadNew", "Weather Things"), ("HeadNone", ""), ("HeadLong", "x" * 41)):
            os.makedirs(os.path.join(self.game, "Mods", name))
            write(os.path.join(self.game, "Mods", name, "manifest.ini"),
                  f"[Mod]\nName={name}\nDll={name}.dll\nSettingsHeading={heading}\n[Row]\nType=toggle\nLabel=On\nSection=S\nKey=K\nDefault=0\n".encode())
        store = smod.SettingsStore(self.game)
        ids = [c.id for c in store.categories]
        at = ids.index("Look:ColorFilter")
        self.assertEqual(ids[at:at + 3], ["Look:ColorFilter", "CamKi:Camera", "Manifest:HeadCase"])
        self.assertEqual([c.id for c in store.categories if c.group.lower() == "camera & look"], ids[at:at + 3])
        self.assertEqual({c.group for c in store.categories[at:at + 3]}, {"Camera & Look"})
        under = {c.id[9:]: c.group for c in store.categories if c.id.startswith("Manifest:Head")}
        self.assertEqual((under["HeadNew"], under["HeadNone"], under["HeadLong"]), ("Weather Things", "Installed Mods", "Installed Mods"))
        heads = [c.group for i, c in enumerate(store.categories) if not i or store.categories[i - 1].group != c.group]
        self.assertEqual(len(heads), len({h.lower() for h in heads}), heads)
        page, = [c for c in store.categories if c.ini_path.endswith("Nioh3CamKiProbe.ini")]
        self.assertEqual((page.group, len(page.items)), ("Camera & Look", 9))
        self.assertEqual({i.apply_note for i in page.items}, {"Applies live (~2 s)"})
        pull = next(i for i in page.items if i.key == "LockOnPull")
        self.assertEqual((pull.default, pull.lo, pull.hi, pull.step), ("0", -100, 100, 10))

    def test_color_rows(self):
        total = 0
        for h in range(360):
            for s in range(101):
                for v in range(101):
                    total = (total * 31 + int(color_list.rgb(h, s, v)[1:], 16)) & 0xFFFFFFFFFFFF
        self.assertEqual(total, 149305487918119)  # every hue, saturation and brightness as in the game (color_calc.h)
        folder = os.path.join(self.game, "Mods", "SampleColors")
        os.makedirs(folder, exist_ok=True)
        shutil.copy(REPO / "launcher" / "forge-core-tests" / "sample_colors_manifest.ini", os.path.join(folder, "manifest.ini"))
        ini = os.path.join(folder, "SampleColors.ini")
        with open(ini, "w", encoding="utf-8", newline="") as f:
            f.write("[Glow]\r\nPreset=3\r\n[Perfect]\r\nColor=11\r\nHue=120\r\nSaturation=100\r\nBrightness=50\r\n")

        def rows():
            store = smod.SettingsStore(self.game)
            page = next(c for c in store.categories if c.id == "Manifest:SampleColors")
            return store, page, {(i.section, i.key): i for i in page.items}
        store, page, by = rows()
        picks = [i for i in page.items if i.color_parts and i.key != "OutlineColor"]
        self.assertEqual((len(picks), picks[0].section), (5, "All"))
        for p in picks:  # the three sliders stand right under their colour
            at = page.items.index(p)
            self.assertEqual([id(i) for i in page.items[at + 1:at + 4]], [id(i) for i in p.color_parts])
        ki, perfect = by["Glow", "Preset"], by["Perfect", "Color"]
        self.assertEqual((ki.display_value(), color_list.swatch(ki), [p.shown(True) for p in ki.color_parts]), ("Gold", "#FFC619", [False] * 3))
        self.assertEqual((perfect.display_value(), color_list.swatch(perfect), [p.shown(False) for p in perfect.color_parts]), (color_list.OWN, "#008000", [True] * 3))
        self.assertEqual((perfect.color_parts[0].default, ki.color_parts[0].default, color_list.swatch(by["Slash", "Preset"])), ("45", "200", None))
        store.set_value(ki, "11")
        _, _, by = rows()
        self.assertEqual((color_list.swatch(by["Glow", "Preset"]), by["Glow", "Preset"].value), (None, "11"))
        self.assertEqual(by["Glow", "Preset"].display_value(), "RGB")  # every colour, so no swatch
        def singles():
            _, page, by = rows()
            return by, " ".join(i.value for i in page.items if i.color_parts and i.key != "OutlineColor")
        by, _ = singles()
        store.set_value(by["All", "Preset"], "2")
        by, now = singles()
        self.assertEqual(now, "2 1 2 1 1")
        self.assertEqual([by[s, "OutlineColor"].value for s in ("Glow", "Wave")], ["1"] * 2)
        store.set_value(by["All", "Preset"], "11")
        by, _ = singles()
        store.set_value(by["All", "Hue"], "60")
        by, now = singles()
        self.assertEqual((now, by["Wave", "Hue"].value), ("11 10 11 10 10", "60"))
        store.set_value(by["Wave", "Preset"], "4")  # one of them afterwards
        by, now = singles()
        self.assertEqual(now, "0 10 11 4 10")
        store.set_value(by["All", "Preset"], "1")
        by, now = singles()
        self.assertEqual(now, "1 0 0 0 0")
        for value, want in (("Red", "#FF3B3B"), ("Gold", "#FFC619"), ("#12ab34", "#12AB34"), ("Rainbow", None), ("nonsense", None), (color_list.OWN, "#33BBFF")):
            press = next(i for c in store.categories for i in c.items if i.key == "ControllerDisplayPressColor")
            press.value = value
            self.assertEqual((color_list.swatch(press), press.color_parts[0].tucked), (want, value != color_list.OWN))

    def test_every_real_color_row_is_a_choice_with_sliders(self):
        """However many a mod has: nothing here has to be changed with a mod."""
        seen = 0
        for file in sorted((REPO / "mod").glob("**/manifest.ini")):
            text = file.read_text(encoding="utf-8")
            said = len(re.findall(r"(?mi)^\s*Type\s*=\s*color\s*$", text))
            if not said:
                continue
            name = re.search(r"(?m)^Name=(\w+)", text)[1]
            folder = os.path.join(self.game, "Mods", name)
            os.makedirs(folder, exist_ok=True)
            shutil.copy(file, folder)
            page, = [c for c in smod.SettingsStore(self.game).categories if c.id == "Manifest:" + name]
            shown = [i for n, i in enumerate(page.items) if i.color_parts and [id(p) for p in i.color_parts] == [id(p) for p in page.items[n + 1:n + 4]]]
            self.assertEqual(len(shown), said, name)
            seen += said
        self.assertGreater(seen, 0)

    def test_forge_has_the_colors_of_the_game(self):
        done = subprocess.run([sys.executable, "-I", str(REPO / "tools" / "gen_colors.py"), "--check"], capture_output=True, text=True)
        self.assertEqual(done.returncode, 0, done.stdout + done.stderr)

    def test_catalog_layout2_atomic_ini_and_live_trigger(self):
        store = smod.SettingsStore(self.game)
        self.assertGreaterEqual(len(store.categories), 16)
        overlay = next(c for c in store.categories if c.id == "Nioh3EngineFix:Overlay")
        general = next(c for c in store.categories if c.id == "Nioh3EngineFix:General")
        ep = next(c for c in store.categories if c.id == "Nioh3EngineFix:ExtraPerf")
        sm = next(c for c in store.categories if c.id == "Manifest:StyleMeter")
        self.assertEqual(os.path.normcase(overlay.ini_path), os.path.normcase(self.ef_ini))
        self.assertEqual(
            os.path.normcase(sm.ini_path),
            os.path.normcase(os.path.join(self.game, "Mods", "Training", "Nioh3Training.ini")),
        )

        fps = next(i for i in overlay.items if i.key == "FpsCounter")
        bright = next(i for i in overlay.items if i.key == "Brightness")
        enabled = next(i for i in general.items if i.key == "Enabled")
        preset = next(i for i in ep.items if i.key == "Preset")
        self.assertTrue(fps.live and not enabled.live)
        self.assertFalse(preset.experimental)
        # the mod menu's settings have their own heading, in one piece after Engine Fix's
        heads = [c.group for c in store.categories if c.id.startswith("Nioh3EngineFix:")]
        self.assertEqual([c.id for c in store.categories if c.group == "Mod Menu"], ["Nioh3EngineFix:Overlay", "Nioh3EngineFix:Menu"])
        self.assertEqual(heads, sorted(heads))
        rows = [i.section for c in store.categories if c.id == "Nioh3EngineFix:Menu" for i in c.items]
        self.assertEqual(rows, sorted(rows, reverse=True))  # the menu's own rows, then the 4 from General
        self.assertEqual((rows[0], rows.count("General")), ("Menu", 4))
        where = {i.key: c.group for c in store.categories if c.id.startswith("Nioh3EngineFix:") for i in c.items}
        self.assertEqual({where[k] for k in ("StartupPopup", "StartupPopupSeconds", "StartupPopupDelay", "ControllerFeatures")}, {"Mod Menu"})
        self.assertEqual((where["HoldKeyGap"], where["ReBarNotice"]), ("Engine Fix", "Engine Fix"))
        all_ef = [i for c in store.categories if c.group == "Engine Fix" for i in c.items]
        fw = next(i for i in all_ef if i.section == "Latency" and i.key == "FrameWarp")
        pc = next(i for i in all_ef if i.section == "Patches" and i.key == "PoolConsolidate")
        pf = next(i for i in all_ef if i.section == "Patches" and i.key == "PrioFix")
        self.assertEqual((fw.default, fw.kind, fw.live), ("0", "toggle", True))
        self.assertEqual((pc.default, pc.kind), ("0", "toggle"))
        self.assertEqual((pf.default, pf.kind), ("-1", "choice"))
        self.assertTrue(any(raw == "-1" and "4 cores" in lbl for raw, lbl in pf.choices))

        # Pre-launch edit: atomic INI write preserves comments/unknown keys, no trigger file
        trig = os.path.join(os.path.dirname(self.menu_ini), smod.RELOAD_TRIGGER_FILE)
        pre = store.set_value(fps, "1")
        self.assertFalse(pre.game_running)
        self.assertFalse(os.path.exists(trig))
        with open(self.menu_ini, "r", encoding="utf-8") as f:
            txt = f.read()
        with open(self.ef_ini, "r", encoding="utf-8") as f:
            self.assertIn("FpsCounter = 0 ; keep fps", f.read())  # Engine Fix's ini is left alone
        self.assertIn("FpsCounter = 1 ; keep fps", txt)
        self.assertIn("; Header comment", txt)
        self.assertIn("UnknownKey=stay", txt)

        # Decimal slider rounding
        store.set_value(bright, "1.37")
        self.assertEqual(bright.value, "1.4")

        # Manifest writes
        sm_on = next(i for i in sm.items if i.key == "StyleMeter")
        store.set_value(sm_on, "1")
        with open(sm.ini_path, "r", encoding="utf-8") as f:
            self.assertIn("StyleMeter=1", f.read())

        # Mid-game live edit writes .shrine-reload trigger; NextLaunch edit does not
        smod.set_game_running_override(lambda: True)
        live = store.set_value(fps, "0")
        self.assertTrue(live.game_running and live.applied_live and live.wrote_trigger)
        self.assertTrue(os.path.isfile(trig))
        os.unlink(trig)
        nxt = store.set_value(enabled, "0")
        self.assertTrue(nxt.game_running and not nxt.applied_live and not nxt.wrote_trigger)
        self.assertIn("next launch", nxt.message.lower())
        self.assertFalse(os.path.exists(trig))

        # Reset section restores defaults and triggers live reload
        rst = store.reset_category(overlay)
        self.assertTrue(rst.applied_live and rst.wrote_trigger)
        self.assertEqual(bright.value, bright.default)

        # Path traversal refused
        with self.assertRaises(lib.ShrineError):
            smod.write_ini_atomic(self.game, os.path.join(self.tmp, "escape.ini"), [("A", "B", "1")])

    def test_tk_settings_tab_switching_search_and_badges(self):
        try:
            import tkinter as tk
            import shrine_tk as ui
            root = tk.Tk()
        except Exception as e:
            self.skipTest("tkinter/display unavailable: " + str(e))
        root.withdraw()
        try:
            app = ui.ShrineApp(root, settings=os.path.join(self.tmp, "s.txt"),
                               initial_root=self.game, discover=False, launcher=lambda: None)
            self.assertEqual(app.active_tab, "mods")
            app.switch_tab("settings")
            self.assertEqual(app.active_tab, "settings")
            self.assertIn("Pre-launch", app.live_badge.cget("text"))
            smod.set_game_running_override(lambda: True)
            app.update_live_badge()
            self.assertIn("Nioh 3 running", app.live_badge.cget("text"))
            app.select_category("Nioh3EngineFix:Overlay")
            self.assertTrue(any(r["item"].key == "FpsCounter" for r in app.settings_rows))
            app.settings_search_var.set("ButtonStyle")
            self.assertTrue(any(r["item"].key == "ButtonStyle" for r in app.settings_rows))
            app.settings_search_var.set("")
            app.select_category("Nioh3EngineFix:ExtraPerf")
            n_before = len(app.settings_rows)
            app.toggle_experimental()
            self.assertGreater(len(app.settings_rows), n_before)
            app.switch_tab("mods")
            self.assertEqual(app.active_tab, "mods")
        finally:
            root.destroy()


class KeybindsTab(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.mkdtemp(prefix="shrine-keybinds-")
        self.game = os.path.join(self.tmp, "game")
        for sub in (
            "Performance/EngineFix",
            "Mods/BossRush",
            "Mods/Training",
            "Mods/StyleMeter",
            "plugins",
            "Nioh3SkillMod",
        ):
            os.makedirs(os.path.join(self.game, sub))
        write(os.path.join(self.game, "Nioh3.exe"), b"MZ")
        write(os.path.join(self.game, "Nioh3Engine.asi"), b"ENGINE")
        write(os.path.join(self.game, "Performance/EngineFix/Nioh3EngineFix.dll"), b"EF")
        write(os.path.join(self.game, "Mods/BossRush/Nioh3BossRush.dll"), b"BR")
        write(os.path.join(self.game, "Mods/Training/Nioh3Training.dll"), b"TR")
        write(os.path.join(self.game, "Mods/StyleMeter/Nioh3StyleMeter.dll"), b"SM")
        self.ef_ini = os.path.join(self.game, "Performance/EngineFix/Nioh3EngineFix.ini")
        self.br_ini = os.path.join(self.game, "Mods/BossRush/Nioh3BossRush.ini")
        self.tr_ini = os.path.join(self.game, "Mods/Training/Nioh3Training.ini")
        write(self.ef_ini, b"; EF header\n[ExtraPerf]\nPreset=8\n")
        # the menu as a fresh install has it: its DLL, the manifest we ship and its settings file
        self.menu_ini = os.path.join(self.game, "Mods/Tools/Menu/Nioh3Menu.ini")
        os.makedirs(os.path.dirname(self.menu_ini))
        write(self.menu_ini[:-4] + ".dll", b"MENU")
        write(os.path.join(os.path.dirname(self.menu_ini), "manifest.ini"), (REPO / "mod" / "tools" / "menu" / "manifest.ini").read_bytes())
        write(self.menu_ini, b"; menu header\n[Menu]\nEnabled=1\nKey=F10 ; keep menu\nKeyTripleTap=Escape\nFrameGenToggle=0\nHoldButton=Start\n")
        write(self.br_ini, b"[Menu]\nOverlay=1\nHotkey=F7\nPadGesture=1\n")  # lines of an old version: no shortcut any more
        write(
            self.tr_ini,
            b"[Debug]\nHotkeys=1\nFreezeKey=120\nBugKey=119\n[Practice]\nBossHotkeys=1\nBossHotkeysShift=1\nBossKeyStill=49\n[Return]\nReturnGateOpenButtons=4096\n",
        )
        write(
            os.path.join(self.game, "Mods/StyleMeter/manifest.ini"),
            (
                "[Mod]\nName=StyleMeter\nDisplayName=Style Meter\nDll=Nioh3StyleMeter.dll\nIni=Nioh3Training.ini\nIniIn=root\n\n"
                "[Row]\nType=key\nLabel=Style Meter Toggle Key\nSection=StyleMeter\nKey=ToggleKey\nDefault=121\n"
            ).encode("utf-8"),
        )
        smod.set_game_running_override(lambda: False)

    def tearDown(self):
        smod.set_game_running_override(None)
        shutil.rmtree(self.tmp, ignore_errors=True)

    def _load(self):
        L = lib.Library(self.game)
        S = smod.SettingsStore(self.game)
        K = kmod.KeybindStore(self.game)
        K.reload(L, S)
        return L, S, K

    def test_cross_format_conflicts_and_dynamic_mod_toggle(self):
        # StyleMeter manifest Type=key has Default=121 (VK decimal F10) -> clashes with EngineFix Key=F10 (KeyName)!
        # Also OptiScaler FGShortcutKey=auto (Home) clashes with ReShade KeyOverlay=36,0,0,0 (Home)!
        write(os.path.join(self.game, "dxgi.dll"), b"PROXY")
        write(os.path.join(self.game, "OptiScaler.ini"), b"[Menu]\nOverlayMenu=auto\nShortcutKey=auto\nFGShortcutKey=auto\n")
        write(os.path.join(self.game, "ReShade.ini"), b"[INPUT]\nKeyOverlay=36,0,0,0\nKeyEffects=0,0,0,0\nKeyScreenshot=44,0,0,0\n")

        L, S, K = self._load()
        by_id = {e.id: e for e in K.entries}
        self.assertEqual(by_id["Menu:Menu.Key"].canonical_key, "KB:F10")
        self.assertEqual(by_id["ManifestKey:StyleMeter:StyleMeter.ToggleKey"].canonical_key, "KB:F10")
        self.assertEqual(by_id["OptiScaler:Menu.FGShortcutKey"].canonical_key, "KB:HOME")
        self.assertEqual(by_id["OptiScaler:Menu.FGShortcutKey"].display_key, "Home (auto)")
        self.assertEqual(by_id["ReShade:INPUT.KeyOverlay"].canonical_key, "KB:HOME")
        self.assertGreater(by_id["Menu:Menu.Key"].conflict_group, 0)
        self.assertEqual(
            by_id["Menu:Menu.Key"].conflict_group,
            by_id["ManifestKey:StyleMeter:StyleMeter.ToggleKey"].conflict_group,
        )
        self.assertGreater(by_id["OptiScaler:Menu.FGShortcutKey"].conflict_group, 0)
        self.assertEqual(
            by_id["OptiScaler:Menu.FGShortcutKey"].conflict_group,
            by_id["ReShade:INPUT.KeyOverlay"].conflict_group,
        )
        # Triple-tap Escape must not conflict with single-press Escape
        self.assertEqual(by_id["Menu:Menu.KeyTripleTap"].canonical_key, "KB:TRIPLE+ESCAPE")
        # Practice keys respect BossHotkeysShift=1
        self.assertTrue(by_id["Training:Practice.BossKeyStill"].shift)
        self.assertEqual(by_id["Training:Practice.BossKeyStill"].canonical_key, "KB:SHIFT+1")
        self.assertEqual(by_id["Training:Return.ReturnGateOpenButtons"].display_key, "A / Cross")

        # Dynamically disable StyleMeter in Nioh3Engine.ini -> F10 conflict disappears immediately!
        sm_mod = next(m for m in L.read() if m.name == "Mods/StyleMeter")
        self.assertFalse(L.toggle(sm_mod))
        K.reload(L, S)
        by_id = {e.id: e for e in K.entries}
        self.assertFalse(by_id["ManifestKey:StyleMeter:StyleMeter.ToggleKey"].is_mod_enabled)
        self.assertEqual(by_id["Menu:Menu.Key"].conflict_group, 0)
        self.assertEqual(len(K.conflicts), 1)  # Only Home conflict remains

    def test_reshade_tuple_rebind_and_modifiers(self):
        write(os.path.join(self.game, "dxgi.dll"), b"PROXY")
        rs_ini = os.path.join(self.game, "ReShade.ini")
        write(rs_ini, b"[INPUT]\nKeyOverlay=36,0,0,0\nKeyEffects=0,0,0,0\n")
        L, S, K = self._load()
        entry = next(e for e in K.entries if e.id == "ReShade:INPUT.KeyOverlay")
        res = K.rebind_keyboard(entry, 0x7A, ctrl=True, shift=True, alt=False)  # Ctrl+Shift+F11
        self.assertIn("Ctrl + Shift + F11", res.message)
        self.assertEqual(entry.raw_value, "122,1,1,0")
        self.assertEqual(entry.canonical_key, "KB:CTRL+SHIFT+F11")
        with open(rs_ini, "r", encoding="utf-8") as f:
            self.assertIn("KeyOverlay=122,1,1,0", f.read())

        # Unbind ReShade key -> 0,0,0,0
        K.rebind_keyboard(entry, 0)
        self.assertEqual(entry.raw_value, "0,0,0,0")
        self.assertEqual(entry.display_key, "Off")
        with open(rs_ini, "r", encoding="utf-8") as f:
            self.assertIn("KeyOverlay=0,0,0,0", f.read())

        # Reset restores 36,0,0,0
        K.reset_entry(entry)
        self.assertEqual(entry.raw_value, "36,0,0,0")

    def test_skillmod_yaml_rebind_preserves_comments_and_items(self):
        write(os.path.join(self.game, "Nioh3SkillMod.asi"), b"SKILL")
        def_yaml = os.path.join(self.game, "Nioh3SkillMod/SkillMod.default.yaml")
        live_yaml = os.path.join(self.game, "Nioh3SkillMod/SkillMod.yaml")
        yaml_body = (
            "# Top SkillMod comment\n"
            "general:\n"
            "  enabled: true  # keep enabled\n"
            "  menu_key: F5  # open menu\n"
            "  language: en\n"
            "\n"
            "weapons:\n"
            "  katana:\n"
            "    combo_cancel: true\n"
        )
        # Fallback to SkillMod.default.yaml when SkillMod.yaml doesn't exist yet
        write(def_yaml, yaml_body.encode("utf-8"))
        L, S, K = self._load()
        entry = next(e for e in K.entries if e.id == "Nioh3SkillMod:general.menu_key")
        self.assertTrue(entry.is_mod_enabled)
        self.assertEqual(entry.canonical_key, "KB:F5")

        # Non-F1..F12 key rejected for SkillModYaml
        with self.assertRaises(lib.ShrineError):
            K.rebind_keyboard(entry, ord("K"))

        # Rebind to shift+F9 writes SkillMod.yaml atomically while preserving comments & items
        K.rebind_keyboard(entry, 0x78, ctrl=False, shift=True, alt=False)
        self.assertTrue(os.path.isfile(live_yaml))
        self.assertEqual(entry.raw_value, "shift+F9")
        self.assertEqual(entry.canonical_key, "KB:SHIFT+F9")
        with open(live_yaml, "r", encoding="utf-8") as f:
            written = f.read()
        self.assertIn("# Top SkillMod comment", written)
        self.assertIn("enabled: true  # keep enabled", written)
        self.assertIn("menu_key: shift+F9  # open menu", written)
        self.assertIn("language: en", written)
        self.assertIn("combo_cancel: true", written)

        # Reload reads updated SkillMod.yaml
        K.reload(L, S)
        entry2 = next(e for e in K.entries if e.id == "Nioh3SkillMod:general.menu_key")
        self.assertEqual(entry2.raw_value, "shift+F9")
        self.assertEqual(entry2.canonical_key, "KB:SHIFT+F9")

    def test_skillmod_v22_versioned_settings_file(self):
        # Skill Mod v2.2 runtime.lua: YAML = dir .. "SkillMod_" .. fileVer(packVersion()) .. ".yaml" (manifest entry id 1)
        write(os.path.join(self.game, "Nioh3SkillMod.asi"), b"SKILL")
        sd = os.path.join(self.game, "Nioh3SkillMod")
        os.makedirs(os.path.join(sd, "scripts"), exist_ok=True)
        write(os.path.join(sd, "scripts/manifest.lua"),
              b'return {\n  entries = {\n    {id = 1, description = "Nioh 3 Skill Mod v2.2", parent = nil},\n  }\n}\n')
        write(os.path.join(sd, "SkillMod.default.yaml"),
              b"general:\n  menu_key: F5  # opens options\n  spirit_hold: no\nitems:\n  sample: on    # CT 50 Sample\n")
        write(os.path.join(sd, "SkillMod.yaml"), b"general:\n  menu_key: F7\n  spirit_hold: yes\n")
        write(os.path.join(sd, "SkillMod_v2.10.yaml"), b"general:\n  menu_key: F8\n")
        v22 = os.path.join(sd, "SkillMod_v2.2.yaml")
        self.assertEqual(lib.skill_mod_settings_yaml(sd), v22)

        L, S, K = self._load()
        entry = next(e for e in K.entries if e.id == "Nioh3SkillMod:general.menu_key")
        self.assertEqual(entry.ini_path, v22)
        self.assertEqual(entry.ini_display, "Nioh3SkillMod/SkillMod_v2.2.yaml")
        self.assertEqual(entry.raw_value, "F5")  # defaults, not the stale SkillMod.yaml F7
        K.rebind_keyboard(entry, 0x75, ctrl=False, shift=False, alt=False)
        with open(v22, encoding="utf-8") as f:
            self.assertIn("menu_key: F6  # opens options", f.read())
        with open(os.path.join(sd, "SkillMod.yaml"), encoding="utf-8") as f:
            self.assertIn("menu_key: F7", f.read())

        L, S, K = self._load()
        paths = {os.path.basename(c.ini_path) for c in S.categories if c.ini_path and os.path.dirname(os.path.abspath(c.ini_path)) == os.path.abspath(sd)}
        self.assertIn("SkillMod_v2.2.yaml", paths)
        self.assertNotIn("SkillMod.yaml", paths)
        self.assertNotIn("SkillMod_v2.10.yaml", paths)
        hold = next(i for c in S.categories for i in c.items if i.ini_path == v22 and i.yaml_path_key == "general.spirit_hold")
        S.set_value(hold, "yes")
        with open(v22, encoding="utf-8") as f:
            self.assertIn("spirit_hold: yes", f.read())

    def test_skillmod_settings_file_without_manifest(self):
        sd = os.path.join(self.game, "Nioh3SkillMod")
        os.makedirs(sd, exist_ok=True)
        self.assertEqual(os.path.basename(lib.skill_mod_settings_yaml(sd)), "SkillMod.yaml")
        for fn in ("SkillMod.yaml", "SkillMod_v2.9.yaml", "SkillMod_v2.10.yaml", "SkillMod_vX.yaml"):
            write(os.path.join(sd, fn), b"general:\n")
        os.makedirs(os.path.join(sd, "scripts"), exist_ok=True)
        self.assertEqual(os.path.basename(lib.skill_mod_settings_yaml(sd)), "SkillMod_v2.10.yaml")
        write(os.path.join(sd, "scripts/manifest.lua"), b'{id = 1, description = "Nioh 3 Skill Mod dv1.9.10", parent = nil}')
        self.assertEqual(os.path.basename(lib.skill_mod_settings_yaml(sd)), "SkillMod_dv1.9.yaml")

    def test_yokaimorphrevival_lalt_m4_letter_rebind(self):
        write(os.path.join(self.game, "plugins/YokaiMorphRevival.dll"), b"YOKAI")
        yokai_ini = os.path.join(self.game, "plugins/YokaiMorphRevival.ini")
        write(
            yokai_ini,
            (
                "[General]\n"
                "Enabled=1\n"
                "KbmYokaiModKey=LAlt\n"
                "KbmSlot1Key=Q\n"
                "KbmSlot2Key=E\n"
                "KbmSlot3Key=M4\n"
                "KbmBurstKey=F\n"
                "KbmUltGsKey=M5\n"
                "KbmShrineMenuKey=L\n"
            ).encode("utf-8"),
        )
        L, S, K = self._load()
        yentries = {e.key: e for e in K.entries if e.mod_key == "plugins/YokaiMorphRevival.dll"}
        self.assertEqual(len(yentries), 7)
        self.assertEqual(yentries["KbmYokaiModKey"].canonical_key, "KB:LALT")
        self.assertEqual(yentries["KbmYokaiModKey"].display_key, "Left Alt")
        self.assertEqual(yentries["KbmSlot3Key"].canonical_key, "KB:M4")
        self.assertEqual(yentries["KbmSlot3Key"].display_key, "Mouse 4")
        self.assertEqual(yentries["KbmUltGsKey"].canonical_key, "KB:M5")
        self.assertEqual(yentries["KbmShrineMenuKey"].canonical_key, "KB:L")

        # Rebind LAlt -> RAlt, M4 -> M5, letter L -> K (this mod reads key names)
        K.rebind_keyboard(yentries["KbmYokaiModKey"], 0xA5)  # RAlt
        K.rebind_keyboard(yentries["KbmSlot3Key"], 0x06)     # M5 (clashes with KbmUltGsKey=M5)
        K.rebind_keyboard(yentries["KbmShrineMenuKey"], ord("K"))
        self.assertEqual(yentries["KbmYokaiModKey"].raw_value, "RAlt")
        self.assertEqual(yentries["KbmSlot3Key"].raw_value, "M5")
        self.assertEqual(yentries["KbmShrineMenuKey"].raw_value, "K")
        self.assertGreater(yentries["KbmSlot3Key"].conflict_group, 0)
        self.assertEqual(yentries["KbmSlot3Key"].conflict_group, yentries["KbmUltGsKey"].conflict_group)
        with open(yokai_ini, "r", encoding="utf-8") as f:
            txt = f.read()
        self.assertIn("KbmYokaiModKey=RAlt", txt)
        self.assertIn("KbmSlot3Key=M5", txt)
        self.assertIn("KbmShrineMenuKey=K", txt)

    def test_nioh3fps_conflict_and_auto_resolve_persistence(self):
        # nioh3fps defaults: ToggleKey=F10 (clashes with EngineFix F10 & StyleMeter 121),
        # MarkerKey=F9 (clashes with Training FreezeKey=120 -> F9)!
        write(os.path.join(self.game, "dinput8.dll"), b"LOADER")
        fps_ini = os.path.join(self.game, "nioh3fps.ini")
        write(fps_ini, b"[nioh3fps]\nEnabled=1\nToggleKey=F10\nDumpKey=Ctrl+F10\nMarkerKey=F9\n")
        write(os.path.join(self.game, "dxgi.dll"), b"PROXY")
        write(os.path.join(self.game, "OptiScaler.ini"), b"[Menu]\nOverlayMenu=auto\nFGShortcutKey=auto\n")
        write(os.path.join(self.game, "ReShade.ini"), b"[INPUT]\nKeyOverlay=36,0,0,0\n")

        L, S, K = self._load()
        self.assertGreaterEqual(len(K.conflicts), 3)  # F10, F9, Home

        # EngineFix (priority 1) must KEEP F10; Training (priority 3) must KEEP F9;
        # lower-priority mods (StyleMeter=4, nioh3fps=5, ReShade/OptiScaler=5) get moved!
        outcome = K.auto_resolve_conflicts()
        self.assertGreaterEqual(outcome.resolved_count, 4)
        self.assertEqual(outcome.remaining_conflicts, 0)
        self.assertEqual(len(K.conflicts), 0)

        # Reload fresh from disk to verify atomic persistence!
        L2, S2, K2 = self._load()
        self.assertEqual(len(K2.conflicts), 0)
        by_id = {e.id: e for e in K2.entries}
        self.assertEqual(by_id["Menu:Menu.Key"].canonical_key, "KB:F10")
        self.assertEqual(by_id["Training:Debug.FreezeKey"].canonical_key, "KB:F9")
        self.assertNotEqual(by_id["Nioh3fps:nioh3fps.ToggleKey"].canonical_key, "KB:F10")
        self.assertNotEqual(by_id["Nioh3fps:nioh3fps.MarkerKey"].canonical_key, "KB:F9")
        self.assertNotEqual(by_id["ManifestKey:StyleMeter:StyleMeter.ToggleKey"].canonical_key, "KB:F10")
        # comments preserved
        for path, comment in ((self.ef_ini, "; EF header"), (self.menu_ini, "; menu header"), (self.menu_ini, "; keep menu")):
            with open(path, "r", encoding="utf-8") as f:
                self.assertIn(comment, f.read())

    def test_third_party_discovery_and_fail_soft_guards(self):
        # 1. Valid 3rd-party .asi with companion .ini (preserves case, ignores non-key names)
        write(os.path.join(self.game, "PhotoMode.asi"), b"PHOTO")
        write(
            os.path.join(self.game, "PhotoMode.ini"),
            b"[Hotkeys]\nToggleKey=F6\nPadListGuard=1\nFadeDelayMs=250\nCameraShortcut=0x73\n",
        )
        # 2. Mod with NO INI at all -> harmless
        write(os.path.join(self.game, "NoIniMod.asi"), b"NOINI")
        # 3. Mod with corrupt binary garbage INI -> fail-soft, does not crash
        write(os.path.join(self.game, "CorruptMod.asi"), b"BAD")
        write(os.path.join(self.game, "CorruptMod.ini"), b"\x00\xff\xfe\x80\x81[Bad\nHotkey=\xff\n")
        # 4. Oversized (> 256 KB) companion INI -> skipped safely
        write(os.path.join(self.game, "HugeMod.asi"), b"HUGE")
        write(os.path.join(self.game, "HugeMod.ini"), b"[Keys]\nMenuKey=F1\n" + (b"; pad\n" * 50000))
        # 5. EngineFix KeyName restriction rejects non-engine key (e.g. 'A')
        L, S, K = self._load()
        tp = [e for e in K.entries if e.mod_key == "PhotoMode.asi"]
        self.assertEqual(len(tp), 2)
        self.assertEqual({e.key for e in tp}, {"ToggleKey", "CameraShortcut"})
        self.assertEqual({e.section for e in tp}, {"Hotkeys"})
        self.assertFalse(any(e.mod_key == "HugeMod.asi" for e in K.entries))
        self.assertFalse(any(e.mod_key == "NoIniMod.asi" for e in K.entries))

        ef_key = next(e for e in K.entries if e.id == "Menu:Menu.Key")
        with self.assertRaises(lib.ShrineError):
            K.rebind_keyboard(ef_key, ord("A"))

        # Gamepad rebind on EngineFix HoldButton
        ef_pad = next(e for e in K.entries if e.id == "Menu:Menu.HoldButton")
        K.rebind_gamepad(ef_pad, "L3+R3")
        self.assertEqual(ef_pad.canonical_key, "PAD:L3+R3")
        with open(os.path.join(self.game, "Mods", "Tools", "Menu", "Nioh3Menu.ini"), "r", encoding="utf-8") as f:
            self.assertIn("HoldButton=L3+R3", f.read())

    def test_a_row_takes_only_keys_its_mod_reads(self):
        """The arrow keys never: a controller layout that sends them would press the key. The same rules as KeyRuleTests in forge-core-tests."""
        _, _, K = self._load()
        by = {e.id: e for e in K.entries}
        rows = [e for e in K.entries if e.editable and e.format != kmod.KeybindFormat.GAMEPAD]
        self.assertGreater(len(rows), 10)
        def text(e):  # the menu's ini is made by its first change
            if not os.path.exists(e.ini_path):
                return None
            with open(e.ini_path, encoding="utf-8") as f:
                return f.read()
        def refused(e, vk):
            before = text(e)
            with self.assertRaises(lib.ShrineError, msg=f"{e.id} took {vk:#x}"):
                K.rebind_keyboard(e, vk)
            self.assertEqual(text(e), before)
        for e in rows:
            for vk in (0x25, 0x26, 0x27, 0x28):
                refused(e, vk)
        for vk in (0x70, 0x2D, ord("A")):
            refused(by["Menu:Menu.KeyTripleTap"], vk)
        self.assertFalse([e.id for e in rows if "BossRush" in e.id])  # its old [Menu] Hotkey / PadGesture lines are not listed
        style = next(e for e in rows if e.id.startswith("ManifestKey:"))
        for vk in (ord("A"), 0x13):
            refused(style, vk)
        K.rebind_keyboard(style, ord("5"))
        K.rebind_keyboard(by["Menu:Menu.KeyTripleTap"], 0x1B)

    def test_menu_keys_are_the_menus_own(self):
        """A fresh install: its own ids, written to Nioh3Menu.ini and to no other file (KeybindTests.cs MenuKeyTests)"""
        before = b"[Menu]\nKey=F7\n"  # not the menu's file any more: neither read nor written
        write(self.ef_ini, before)
        _, _, K = self._load()
        self.assertFalse([e.id for e in K.entries if e.id.startswith("EngineFix:") or e.mod_key == "EngineFix"])
        by = {e.id: e for e in K.entries if e.id.startswith("Menu:Menu.")}
        self.assertEqual(set(by), {"Menu:Menu.Key", "Menu:Menu.HoldButton", "Menu:Menu.KeyTripleTap"})
        for e in by.values():
            self.assertEqual((e.mod_key, e.mod_display_name, e.is_mod_enabled), ("Menu", "Mod Menu", True))
            self.assertTrue(os.path.samefile(e.ini_path, self.menu_ini))
        self.assertEqual(by["Menu:Menu.Key"].raw_value, "F10")
        K.rebind_keyboard(by["Menu:Menu.Key"], 0x77)
        K.rebind_gamepad(by["Menu:Menu.HoldButton"], "L3+R3")
        K.rebind_keyboard(by["Menu:Menu.KeyTripleTap"], 0)
        now = smod.read_ini(self.menu_ini)["menu"]
        self.assertEqual((now["key"], now["holdbutton"], now["keytripletap"]), ("F8", "L3+R3", "None"))
        with open(self.ef_ini, "rb") as f:
            self.assertEqual(f.read(), before)
        self.assertFalse(os.path.exists(os.path.join(self.game, "Nioh3Menu.ini")))

    def test_menu_rows_name_the_controller_gesture(self):
        def rows(gesture, button):
            os.makedirs(os.path.join(self.game, "Mods/Tools/Menu"), exist_ok=True)
            write(os.path.join(self.game, "Mods/Tools/Menu/Nioh3Menu.ini"), ("[Menu]\nKey=F10\n" + gesture + button).encode("utf-8"))
            _, _, K = self._load()
            menu = [e for e in K.entries if e.id.startswith("Menu:Menu.")]
            self.assertEqual([e.key for e in menu], ["Key", "HoldButton", "KeyTripleTap"])
            self.assertEqual([e.label for e in menu], ["Open in-game Mod Menu", "Open Mod Menu (controller)", "Open Mod Menu (second keyboard key)"])
            self.assertEqual(menu[2].display_key, "Esc ×3")
            return K, menu[1]

        _, pad = rows("", "")
        self.assertEqual((pad.display_key, pad.raw_value), ("Start ×3", "Start"))
        self.assertEqual(pad.help, "Press Start 3 times quickly on the controller to open or close the mod menu.")
        _, pad = rows("Gesture=hold\n", "")
        self.assertEqual((pad.display_key, pad.raw_value), ("Hold Start", "Start"))
        self.assertEqual(pad.help, "Hold Start on the controller to open or close the mod menu.")
        K, pad = rows("Gesture=TripleTap\n", "HoldButton=Back+Start\n")
        self.assertEqual(pad.display_key, "Back+Start ×3")
        K.rebind_gamepad(pad, "L3")
        self.assertEqual((pad.display_key, pad.canonical_key), ("L3 ×3", "PAD:L3"))
        self.assertIn("Press L3 3 times", pad.help)
        with open(pad.ini_path, encoding="utf-8") as f:
            self.assertIn("HoldButton=L3\n", f.read())
        K.rebind_gamepad(pad, "None")
        self.assertEqual(pad.display_key, "Off")
        self.assertNotIn("3 times", pad.help)

    def test_tk_keybinds_tab_badge_banner_search_disabled_and_autoresolve(self):
        try:
            import tkinter as tk
            import shrine_tk as ui
        except Exception as e:
            self.skipTest("tkinter unavailable: " + str(e))

        write(os.path.join(self.game, "dinput8.dll"), b"LOADER")
        write(os.path.join(self.game, "nioh3fps.ini"), b"[nioh3fps]\nEnabled=1\nToggleKey=F10\nMarkerKey=F9\n")
        # Add a disabled 3rd-party mod with a keybind to test "Disabled mods" toggle
        write(os.path.join(self.game, "RestingTool.asi.shrine-off"), b"REST")
        write(os.path.join(self.game, "RestingTool.ini"), b"[Menu]\nHotkey=F4\n")

        root = tk.Tk()
        root.withdraw()
        try:
            app = ui.ShrineApp(
                root,
                settings=os.path.join(self.tmp, "kb.txt"),
                initial_root=self.game,
                discover=False,
                launcher=lambda: None,
            )
            # Live conflict badge appears immediately on Keybinds tab button before even switching!
            self.assertIn("Keybinds (", app.tab_keybinds_btn.cget("text"))
            self.assertGreater(len(app.keybind_store.conflicts), 0)

            # Switch to Keybinds tab -> amber conflict banner populated
            app.switch_tab("keybinds")
            self.assertEqual(app.active_tab, "keybinds")
            self.assertIn("active shortcut conflict", app.conflict_banner_label.cget("text"))
            self.assertFalse(any(r["entry"].mod_key == "RestingTool.asi" for r in app.keybind_rows))

            # Toggle Disabled mods: On -> RestingTool appears
            app.toggle_disabled_keybinds()
            self.assertEqual(app.disabled_mods_btn.cget("text"), "Disabled mods: On")
            self.assertTrue(any(r["entry"].mod_key == "RestingTool.asi" for r in app.keybind_rows))

            # Search filters rows by "conflict"
            app.keybinds_search_var.set("conflict")
            self.assertTrue(len(app.keybind_rows) >= 2)
            self.assertTrue(all(r["entry"].conflict_group > 0 for r in app.keybind_rows))
            app.keybinds_search_var.set("")

            # 1-click Auto-Resolve clears conflicts, hides banner, and removes badge count!
            app.auto_resolve_keybinds()
            self.assertEqual(len(app.keybind_store.conflicts), 0)
            self.assertEqual(app.tab_keybinds_btn.cget("text"), "Keybinds")
            self.assertIn("Resolved", app.status.cget("text"))
        finally:
            root.destroy()


class ModForgeParityAndCoexistence(Base):
    def test_scenario_a_cancel_mod_drop_auto_converts_and_resolves_f7(self):
        # Engine Fix + UAL dinput8.dll + Training (F7) already installed
        ual = b"Ultimate-ASI-Loader-v4.68"
        write(self.g("dinput8.dll"), ual)
        write(self.g("Nioh3Training.asi"), b"TR-ASI")
        write(self.g("Nioh3Training.ini"), b"[Debug]\nFreezeKey=118\n")

        # Drop Cancel Mod folder (dinput8.dll + cancel.ini)
        cancel_src = os.path.join(self.tmp, "drop-cancel")
        os.makedirs(cancel_src, exist_ok=True)
        proxy_bytes = b"NIOH3-CANCEL-MOD-STANDALONE-PROXY"
        write(os.path.join(cancel_src, "dinput8.dll"), proxy_bytes)
        write(os.path.join(cancel_src, "cancel.ini"), b"[cancel]\ndodge=1\nmist=1\n; block=0 ; extra\n; hotkey_vk=118\n")

        library = lib.Library(self.game)
        # Auto-fix Off skips conversion cleanly
        ok_off, err_off = library.import_paths([cancel_src], auto_fix_loader=False)
        self.assertEqual(ok_off, [])
        self.assertEqual(len(err_off), 1)
        self.assertIn("Auto-fix ASI / dinput8 is Off", err_off[0])

        # Auto-fix On converts dinput8.dll -> cancel.asi.shrine-off + copies cancel.ini, leaving UAL untouched
        ok, err = library.import_paths([cancel_src], auto_fix_loader=True)
        self.assertEqual(ok, ["cancel.asi"])
        self.assertEqual(err, [])
        with open(self.g("dinput8.dll"), "rb") as fh:
            self.assertEqual(fh.read(), ual)
        self.assertTrue(os.path.isfile(self.g("cancel.asi.shrine-off")))
        with open(self.g("cancel.asi.shrine-off"), "rb") as fh:
            self.assertEqual(fh.read(), proxy_bytes)
        self.assertTrue(os.path.isfile(self.g("cancel.ini")))

        # Enable cancel.asi -> Settings discovers cancel.ini (active + commented defaults), Keybinds detects & auto-resolves F7!
        import shrine_settings as settings_mod
        import shrine_keybinds as keybinds_mod
        cancel_mod = next(m for m in library.read() if m.name == "cancel.asi")
        library.toggle(cancel_mod)
        st = settings_mod.SettingsStore(self.game)
        st.reload()
        cancel_cat = next((c for c in st.categories if c.name == "Cancel Mod"), None)
        self.assertIsNotNone(cancel_cat)
        self.assertEqual(cancel_cat.group, "Installed Mods")
        keys = {it.key for it in cancel_cat.items}
        self.assertTrue({"dodge", "mist", "block"} <= keys)

        kb = keybinds_mod.KeybindStore(self.game)
        kb.reload(library, st)
        self.assertTrue(any(c.display_key == "F7" for c in kb.conflicts))
        out = kb.auto_resolve_conflicts()
        self.assertEqual(out.remaining_conflicts, 0)
        self.assertGreaterEqual(out.resolved_count, 1)

    def test_scenario_b_preinstalled_cancel_mod_detected_and_preserved(self):
        proxy = b"NIOH3-CANCEL-MOD-STANDALONE-PROXY"
        write(self.g("dinput8.dll"), proxy)
        write(self.g("cancel.ini"), b"[cancel]\ndodge=1\n")

        clashes = lib.scan_loader_clashes(self.game)
        self.assertEqual(len(clashes), 1)
        self.assertEqual(clashes[0][0], "dinput8.dll")
        self.assertIn("Cancel Mod", clashes[0][2])

        ual = b"Ultimate-ASI-Loader-v4.68"
        note = lib.preserve_standalone_proxy_before_ual(self.game, ual)
        self.assertIsNotNone(note)
        self.assertIn("cancel.asi", note)
        write(self.g("dinput8.dll"), ual)
        with open(self.g("cancel.asi"), "rb") as fh:
            self.assertEqual(fh.read(), proxy)
        self.assertEqual(lib.scan_loader_clashes(self.game), [])

    def test_our_cancel_and_the_other_cancel_mod(self):
        def ours():
            return [c for c in lib.scan_loader_clashes(self.game) if c[0] == "Combat Flow"]
        write(self.g("cancel.asi"), b"MZ")
        self.assertEqual(ours(), [])
        dll = os.path.join(self.game, "Mods", "CombatFlow")
        os.makedirs(dll, exist_ok=True)
        write(os.path.join(dll, "Nioh3CombatFlow.dll"), b"MZ")
        write(self.g("Nioh3Engine.ini"), b"[Mods]\nCombatFlow=0\n")
        self.assertEqual(ours(), [])
        write(self.g("Nioh3Engine.ini"), b"[Mods]\nCombatFlow=1\n")
        self.assertEqual([c[1] for c in ours()], ["cancel.asi"])
        os.rename(self.g("cancel.asi"), self.g("cancel.asi" + lib.PARKED))
        self.assertEqual(ours(), [])

    def test_tk_toggle_all_mods_and_autofix_button(self):
        try:
            import tkinter as tk
            import shrine_tk as ui
            root = tk.Tk()
        except Exception as e:
            self.skipTest("tkinter/display unavailable: " + str(e))
        write(self.g("A.asi"), b"AAA")
        write(self.g("B.asi"), b"BBB")
        root.withdraw()
        try:
            app = ui.ShrineApp(root, settings=os.path.join(self.tmp, "s.txt"), initial_root=self.game, discover=False, launcher=lambda: None)
            self.assertEqual(root.title(), "Nioh 3 Mod Forge")
            self.assertEqual(app.toggle_all_btn.cget("text"), "Disable all mods")
            app.toggle_all_mods()
            self.assertTrue(all(not m.enabled for m in app.library.read()))
            self.assertEqual(app.toggle_all_btn.cget("text"), "Enable all mods")
            app.toggle_all_mods()
            self.assertTrue(all(m.enabled for m in app.library.read()))
            app.toggle_auto_fix()
            self.assertFalse(app.auto_fix_loader)
            self.assertEqual(app.autofix_btn.cget("text"), "Auto-fix ASI / dinput8: Off")
        finally:
            root.destroy()


class WebUiFallbackTests(Base):
    """Zero-dependency HTTP/Web UI fallback (runs on SteamOS / Bazzite / ROG Ally without tkinter!)."""

    def test_web_ui_serves_html_toggles_mods_resolves_f7_and_blocks_csrf(self):
        import threading
        import urllib.error
        import urllib.request
        import shrine_web

        write(self.g("dinput8.dll"), b"Ultimate-ASI-Loader-v4.68")
        write(self.g("Nioh3Training.asi"), b"TR-ASI")
        write(self.g("Nioh3Training.ini"), b"[Debug]\nFreezeKey=118\n")
        write(self.g("cancel.asi"), b"CANCEL-PROXY")
        write(self.g("cancel.ini"), b"[cancel]\ndodge=1\n; hotkey_vk=118\n")

        state = shrine_web.ForgeState(os.path.join(self.tmp, "web.txt"), initial_root=self.game, discover=False)
        srv, tok = shrine_web.create_server(state, port=0)
        port = srv.server_address[1]
        th = threading.Thread(target=srv.serve_forever, daemon=True)
        th.start()
        base = f"http://127.0.0.1:{port}"
        try:
            # 1. Serves dark Nioh 3 Mod Forge HTML page
            html = urllib.request.urlopen(base + "/", timeout=5).read().decode("utf-8")
            self.assertIn("Nioh 3 Mod Forge", html)

            # 2. Rejects POST without CSRF token
            bad_req = urllib.request.Request(base + "/api/toggle_all", data=b"{}", method="POST")
            with self.assertRaises(urllib.error.HTTPError) as ctx:
                urllib.request.urlopen(bad_req, timeout=5)
            self.assertEqual(ctx.exception.code, 403)

            def post(path, payload):
                req = urllib.request.Request(
                    base + path,
                    data=json.dumps(payload).encode("utf-8"),
                    method="POST",
                    headers={"X-Forge-Token": tok, "Content-Type": "application/json"},
                )
                return json.loads(urllib.request.urlopen(req, timeout=5).read().decode("utf-8"))

            # 3. Detects F7 conflict and auto-resolves over API
            st0 = json.loads(urllib.request.urlopen(base + "/api/state", timeout=5).read().decode("utf-8"))["state"]
            self.assertTrue(any(c["display_key"] == "F7" for c in st0["conflicts"]))
            res = post("/api/keybinds/resolve", {})
            self.assertEqual(len(res["state"]["conflicts"]), 0)

            # 4. Toggle all mods off and back on
            r_off = post("/api/toggle_all", {})
            self.assertTrue(all(not m["enabled"] for m in r_off["state"]["mods"]))
            r_on = post("/api/toggle_all", {})
            self.assertTrue(all(m["enabled"] for m in r_on["state"]["mods"]))

            # 5. Safe mod delete over API preserves cancel.ini by default and removes cancel.asi
            r_del = post("/api/delete", {"name": "cancel.asi", "delete_config": False})
            self.assertFalse(any(m["name"] == "cancel.asi" for m in r_del["state"]["mods"]))
            self.assertFalse(os.path.exists(self.g("cancel.asi")))
            self.assertTrue(os.path.isfile(self.g("cancel.ini")))
        finally:
            srv.shutdown()
            srv.server_close()


class DuplicateLoaderAutoFixTests(Base):
    """Report (Linux web UI): "Two ASI loaders (dinput8.dll, winmm.dll)" with Auto-fix On and nothing fixed."""

    def _state(self):
        import shrine_web
        return shrine_web.ForgeState(os.path.join(self.tmp, "web.txt"), initial_root=self.game, discover=False)

    def _stage(self):
        write(self.g("dinput8.dll"), b"Ultimate-ASI-Loader-v5")
        write(self.g("winmm.dll"), b"Ultimate-ASI-Loader-v4")
        write(self.g("dinput8Proxy.asi"), b"nioh3_plugin_initialize kassent")

    def test_auto_fix_parks_extra_loader_keeps_dinput8_and_logs(self):
        import shrine_web
        self._stage()
        state = self._state()
        with mock.patch.object(shrine_web.settings_mod, "is_game_running", return_value=False):
            snap = state.snapshot()
        self.assertEqual(snap["loader_clashes"], [])
        self.assertIn("Kept dinput8.dll, parked winmm.dll", snap["loader_notice"])
        self.assertEqual(open(self.g("dinput8.dll"), "rb").read(), b"Ultimate-ASI-Loader-v5")
        self.assertFalse(os.path.exists(self.g("winmm.dll")))
        self.assertEqual(open(self.g("winmm.dll.shrine-off"), "rb").read(), b"Ultimate-ASI-Loader-v4")
        self.assertTrue(os.path.isfile(self.g("dinput8Proxy.asi")))
        with open(self.g("shrine-activity.log"), encoding="utf-8") as fh:
            self.assertIn("[CLEAN_DUP_LOADER] parked winmm.dll", fh.read())

    def test_auto_fix_off_or_game_running_shows_fix_button_and_route_fixes(self):
        import shrine_web
        self._stage()
        state = self._state()
        state.auto_fix_loader = False
        snap = state.snapshot()
        self.assertTrue(any(c["fixable"] for c in snap["loader_clashes"]))
        self.assertTrue(os.path.exists(self.g("winmm.dll")))
        state.auto_fix_loader = True
        with mock.patch.object(shrine_web.settings_mod, "is_game_running", return_value=True):
            self.assertTrue(state.snapshot()["loader_clashes"])
        self.assertTrue(os.path.exists(self.g("winmm.dll")))
        self.assertIn("Fix it", shrine_web.HTML if hasattr(shrine_web, "HTML") else open(shrine_web.__file__, encoding="utf-8").read())
        with state.lock:
            msg = state.fix_loaders()
        self.assertIn("parked winmm.dll", msg)
        self.assertFalse(os.path.exists(self.g("winmm.dll")))
        self.assertEqual(lib.scan_ual_loaders(self.game), ["dinput8.dll"])


class Dlc2CompatTests(Base):
    """Automatic DLC2+ mod compatibility & duplicate Ultimate ASI Loader detection (Linux parity)."""

    @staticmethod
    def _fake_pe(ts: int) -> bytes:
        import struct
        buf = bytearray(0x120)
        buf[0:2] = b"MZ"
        struct.pack_into("<I", buf, 0x3C, 0x80)
        buf[0x80:0x84] = b"PE\x00\x00"
        struct.pack_into("<I", buf, 0x88, ts)
        return bytes(buf)

    def test_dlc2_compat_tiers_and_duplicate_loader_cleanup(self):
        os.makedirs(os.path.join(self.game, "Nioh3SkillMod", "scripts", "items"), exist_ok=True)
        os.makedirs(os.path.join(self.game, "plugins"), exist_ok=True)
        write(self.g("Nioh3.exe"), self._fake_pe(lib.DLC2_TIMESTAMP))
        write(self.g("Nioh3SkillMod.asi"), self._fake_pe(0x6AA7C106))
        write(os.path.join(self.game, "Nioh3SkillMod", "scripts", "items", "318.enable.lua"), b"writeBytes(p + 0xB440, 0)\n")
        write(os.path.join(self.game, "plugins", "LooseFileLoader.dll"), self._fake_pe(0x6AA7C106))
        write(self.g("cancel.asi"), self._fake_pe(0x6AA7C106))
        write(self.g("Nioh3EngineFix.asi"), self._fake_pe(0x6AA7C106))
        write(self.g("dinput8.dll"), b"Ultimate-ASI-Loader-Primary")
        write(self.g("winmm.dll"), b"Ultimate-ASI-Loader-Dup")

        library = lib.Library(self.game)
        rep = lib.inspect_mod_compat(self.game, library.read())
        self.assertTrue(rep.is_dlc2_or_newer)
        self.assertEqual(len(rep.enabled_outdated), 1)
        self.assertEqual(rep.enabled_outdated[0].mod_name.lower(), "nioh3skillmod.asi")
        self.assertEqual(len(rep.enabled_pre_patch), 1)
        self.assertEqual(rep.enabled_pre_patch[0].mod_name.lower(), "plugins/loosefileloader.dll")
        self.assertIsNone(rep.for_mod("cancel.asi"))
        self.assertIsNone(rep.for_mod("Nioh3EngineFix.asi"))
        self.assertEqual(rep.primary_loader.lower(), "dinput8.dll")
        self.assertEqual([x.lower() for x in rep.duplicate_loaders], ["winmm.dll"])

        # Fix duplicate loader parks winmm.dll safely and keeps dinput8.dll
        parked, kept = lib.fix_duplicate_loaders(self.game)
        self.assertEqual([x.lower() for x in parked], ["winmm.dll"])
        self.assertEqual(kept.lower(), "dinput8.dll")
        self.assertTrue(os.path.isfile(self.g("dinput8.dll")))
        self.assertFalse(os.path.exists(self.g("winmm.dll")))
        self.assertTrue(os.path.isfile(self.g("winmm.dll.shrine-off")))

        # Updated DLC2 SkillMod clears automatically
        write(self.g("Nioh3SkillMod.asi"), self._fake_pe(lib.DLC2_TIMESTAMP + 86400))
        write(os.path.join(self.game, "Nioh3SkillMod", "scripts", "items", "318.enable.lua"), b"writeBytes(p + 0xB450, 0)\n")
        rep2 = lib.inspect_mod_compat(self.game, library.read())
        self.assertIsNone(rep2.for_mod("Nioh3SkillMod.asi"))
        self.assertEqual(len(rep2.enabled_outdated), 0)
        self.assertEqual(len(rep2.duplicate_loaders), 0)


class OutfitSkinTests(Base):
    """Native RDB & loose-file outfit/skin mod engine (Linux parity)."""

    @staticmethod
    def _fake_rdx(entries):
        import struct
        out = bytearray()
        for idx, fh in entries:
            out += struct.pack("<H2BI", idx, 0xFF, 0xFF, fh)
        return bytes(out)

    @staticmethod
    def _fake_rdb(entries):
        import struct
        out = bytearray(b"_DRK0000" + struct.pack("<4I", 32, 14, len(entries), 0xADD53B4B) + b"data/\x00\x00\x00")
        for nh, th, et, idx in entries:
            r_ex = b"\x00" * 16
            loc = struct.pack("<2BIIHB", 1, 4, 16, 96, idx, 0)
            esize = 48 + len(r_ex) + len(loc)
            out += b"IDRK0000" + struct.pack("<3Q4I", esize, len(loc), 128, et, nh, th, 0x20000) + r_ex + loc
            pad = (4 - (esize % 4)) % 4
            out += b"\x00" * pad
        return bytes(out)

    @staticmethod
    def _fake_fdata(nh, th, et, payload):
        import struct
        buf = bytearray(b"PDRK0000" + struct.pack("<II", 16, 0))
        f_ex = b"\x00" * 16
        esize = 48 + len(f_ex) + len(payload)
        buf += b"IDRK0000" + struct.pack("<3Q4I", esize, len(payload), len(payload), et, nh, th, 0) + f_ex + payload
        pad = (4 - (len(buf) % 4)) % 4
        buf += b"\x00" * pad
        struct.pack_into("<I", buf, 12, len(buf))
        return bytes(buf)

    def _overlay_checks(self, pkg, ov, orig_rdb, orig_rdx, rd, game_clean):
        """two outfits on: a game update, the old way put back, a damaged original left alone, loader verdicts"""
        import rdb_skins
        import outfit_overlay as oo
        baked = {n: rd(ov, n) for n in os.listdir(ov)}
        fd = [n for n in baked if n.endswith(".fdata")]
        rows = lambda: oo.read(self.game)[oo.PACKAGE]
        self.assertEqual(oo.stale(self.game, rows()), "")
        os.utime(os.path.join(pkg, "root.rdb"), (1, 1))
        self.assertEqual(oo.stale(self.game, rows()), "")  # the same content with a new time
        newer = orig_rdx + self._fake_rdx([(7, 0x77777777)])
        write(os.path.join(pkg, "root.rdx"), newer)
        self.assertIn("changed", oo.stale(self.game, rows()))
        self.assertEqual(rdb_skins.refresh_if_stale(self.game), "")
        self.assertTrue(rd(ov, "root.rdx").startswith(newer) and oo.stale(self.game, rows()) == "")
        sha = lambda b: hashlib.sha256(b).hexdigest().upper()

        def bake():
            for n, data in baked.items():
                write(os.path.join(pkg, n), data)
            write(os.path.join(pkg, "root.rdb.shrine-orig"), orig_rdb)
            write(os.path.join(pkg, "root.rdx.shrine-orig"), orig_rdx)
            write(os.path.join(pkg, "shrine-rdb-state.json"), json.dumps({
                "origRdbSha256": sha(orig_rdb), "origRdxSha256": sha(orig_rdx), "patchedRdbSha256": sha(baked["root.rdb"]),
                "patchedRdxSha256": sha(baked["root.rdx"]), "managedFdatas": fd}).encode())
        bake()
        self.assertEqual(rdb_skins.refresh_if_stale(self.game), "")
        self.assertTrue(game_clean())
        self.assertEqual({n: rd(ov, n) for n in os.listdir(ov)}, baked)
        bake()  # the state file is lost: recognized by our own outfits' data files, and those go too
        os.unlink(os.path.join(pkg, "shrine-rdb-state.json"))
        self.assertEqual(rdb_skins.refresh_if_stale(self.game), "")
        self.assertTrue(game_clean())

        def refuses():
            had = {n: rd(pkg, n) for n in os.listdir(pkg)}
            self.assertIn("Verify integrity", rdb_skins.refresh_if_stale(self.game))
            self.assertEqual({n: rd(pkg, n) for n in os.listdir(pkg)}, had)
        bake()
        os.unlink(os.path.join(pkg, "shrine-rdb-state.json"))
        os.unlink(os.path.join(pkg, "root.rdb.shrine-orig"))
        refuses()
        bake()
        write(os.path.join(pkg, "root.rdb"), baked["root.rdb"] + b"\0\0\0\0")  # another tool's edit on top of ours
        refuses()
        bake()
        write(os.path.join(pkg, "root.rdb.shrine-orig"), b"damaged")
        before = {n: rd(pkg, n) for n in os.listdir(pkg)}
        self.assertIn("Verify integrity", rdb_skins.refresh_if_stale(self.game))
        self.assertEqual({n: rd(pkg, n) for n in os.listdir(pkg)}, before)
        write(os.path.join(pkg, "root.rdb.shrine-orig"), orig_rdb)
        self.assertEqual(rdb_skins.refresh_if_stale(self.game), "")
        self.assertTrue(game_clean())
        self.assertIn("Outfits mod is not installed", oo.problem(self.game, True))
        shutil.rmtree(oo.directory(self.game))  # as after an uninstall that kept the settings, and a new install
        mods = [types.SimpleNamespace(is_module=False, module_key="", is_skin=True, enabled=on) for on in (True, False)]
        self.assertIn("not built since the last install", lib.outfit_problem(self.game, mods))
        self.assertEqual(lib.outfit_problem(self.game, mods[1:]), "")
        self.assertEqual(rdb_skins.refresh_if_stale(self.game), "")
        self.assertEqual({n: rd(ov, n) for n in os.listdir(ov)}, baked)

    def test_yumia_and_loose_outfit_import_toggle_overlap_and_restore(self):
        import base64
        import rdb_skins

        pkg = os.path.join(self.game, "package")
        os.makedirs(pkg, exist_ok=True)
        orig_rdx = self._fake_rdx([(0, 0x11223344)])
        orig_rdb = self._fake_rdb([(0x8F33D76D, 0x563BDEF1, 20, 0), (0x5072E8D0, 0x563BDEF1, 20, 0)])
        write(os.path.join(pkg, "root.rdx"), orig_rdx)
        write(os.path.join(pkg, "root.rdb"), orig_rdb)

        yumia_zip = os.path.join(self.tmp, "denim hot pants-106-1-01-1772904388.zip")
        y_json = json.dumps({
            "fdata_hash": 0x98989898,
            "files": [{"filename": "0x8F33D76D.g1m", "name_hash": 0x8F33D76D, "tkid_hash": 0x563BDEF1,
                       "entry_type": 20, "string_size": 13, "r_extradata": base64.b64encode(b"\x00" * 16).decode("ascii")}],
        }).encode("utf-8")
        y_fdata = self._fake_fdata(0x8F33D76D, 0x563BDEF1, 20, b"MODDED_DENIM_G1M")
        with zipfile.ZipFile(yumia_zip, "w") as z:
            z.writestr("0x98989898.yumiamod.json", y_json)
            z.writestr("0x98989898.fdata", y_fdata)

        alice_zip = os.path.join(self.tmp, "Alice SB X Nikke 198 1 2026-12-09T16-07Z Ug9If5tD6.zip")
        with zipfile.ZipFile(alice_zip, "w") as z:
            z.writestr("nioh3modmanifest.json", json.dumps({"mod_name": "Alice SB X Nikke", "description": "Shinobi outfit"}))
            z.writestr("common/0x5072E8D0.g1m", b"MODDED_ALICE_G1M")

        library = lib.Library(self.game)
        ok, errs = library.import_paths([yumia_zip, alice_zip])
        self.assertEqual(len(ok), 2)
        self.assertEqual(errs, [])
        mods = [m for m in library.read() if m.is_skin]
        self.assertEqual(len(mods), 2)
        self.assertTrue(all(not m.enabled for m in mods))
        cats, _ = library.read_categories(mods)
        skins_cat = next(c for c in cats if c.name == "Skins")
        self.assertEqual(len(skins_cat.mods), 2)

        for m in mods:
            library.toggle(m)
        ov = os.path.join(lib.outfit_overlay.directory(self.game), "package")

        def rd(*p):
            with open(os.path.join(*p), "rb") as fh:
                return fh.read()
        game_clean = lambda: (sorted(os.listdir(pkg)), rd(pkg, "root.rdb"), rd(pkg, "root.rdx")) == (["root.rdb", "root.rdx"], orig_rdb, orig_rdx)
        self.assertTrue(game_clean())
        self.assertNotEqual(rd(ov, "root.rdb"), orig_rdb)
        self.assertEqual(len(rd(ov, "root.rdx")), len(orig_rdx) + 16)
        self._overlay_checks(pkg, ov, orig_rdb, orig_rdx, rd, game_clean)

        for m in library.read():
            if m.is_skin:
                library.toggle(m)
        self.assertEqual(open(os.path.join(pkg, "root.rdb"), "rb").read(), orig_rdb)
        self.assertEqual(open(os.path.join(pkg, "root.rdx"), "rb").read(), orig_rdx)
        self.assertEqual([f for f in os.listdir(pkg) if f.endswith(".fdata")], [])

        library.delete([m for m in library.read() if m.is_skin][0])
        self.assertEqual(len([m for m in library.read() if m.is_skin]), 1)

    def test_manifest_features_and_dynamic_subpacks(self):
        write(os.path.join(self.game, "Nioh3Engine.asi"), b"ENGINE")
        ef_dir = os.path.join(self.game, "Performance", "EngineFix")
        cam_dir = os.path.join(self.game, "Mods", "CamKi")
        aud_dir = os.path.join(self.game, "Mods", "AudioTweak")
        os.makedirs(ef_dir, exist_ok=True)
        os.makedirs(cam_dir, exist_ok=True)
        os.makedirs(aud_dir, exist_ok=True)
        write(os.path.join(ef_dir, "Nioh3EngineFix.dll"), b"EFDLL")
        write(
            os.path.join(ef_dir, "Nioh3EngineFix.ini"),
            b"[Menu]\n; keep\nGameMenuRepeat=1\nControllerDisplay=0\n",
        )
        write(
            os.path.join(ef_dir, "manifest.ini"),
            b"[Mod]\nName=EngineFix\nDisplayName=Nioh 3 Engine Fix\nDll=Nioh3EngineFix.dll\nIni=Nioh3EngineFix.ini\nIniIn=mod\n"
            b"[Feature]\nId=GameMenuRepeat\nDisplayName=Game Menu Hold & Stick Scroll\nDescription=Hold D-pad\nCategory=QoL & Visuals\nSection=Menu\nKey=GameMenuRepeat\nDefault=1\nLive=1\n"
            b"[Feature]\nId=ControllerDisplay\nDisplayName=Controller Overlay\nCategory=HUD & Meters\nSection=Menu\nKey=ControllerDisplay\nDefault=0\nLive=1\n",
        )
        write(os.path.join(cam_dir, "Nioh3CamKiProbe.dll"), b"CAMDLL")
        write(
            os.path.join(cam_dir, "manifest.ini"),
            b"[Mod]\nName=CamKi\nDisplayName=Camera Customization\nDll=Nioh3CamKiProbe.dll\nCategory=QoL & Visuals\n",
        )
        write(os.path.join(aud_dir, "AudioTweak.dll"), b"AUDDLL")
        write(
            os.path.join(aud_dir, "manifest.ini"),
            b"[Mod]\nName=AudioTweak\nDisplayName=Audio Tweak\nDll=AudioTweak.dll\nPack=Engine Fix Side Mods\nSubPack=Audio & UI\n",
        )
        library = lib.Library(self.game)
        by_name = {m.name: m for m in library.read()}
        self.assertEqual(by_name["Mods/CamKi"].display_name, "Camera Customization")
        self.assertEqual(by_name["Mods/CamKi"].sub_pack_id, "subpack:qol")
        self.assertEqual(by_name["Mods/AudioTweak"].sub_pack_id, "subpack:audio-ui")
        gmr = by_name["Feature/EngineFix/GameMenuRepeat"]
        self.assertTrue(gmr.is_feature and gmr.enabled and gmr.sub_pack_id == "subpack:qol")
        self.assertFalse(library.toggle(gmr))
        ini_txt = open(os.path.join(ef_dir, "Nioh3EngineFix.ini"), "r", encoding="utf-8").read()
        self.assertIn("GameMenuRepeat=0", ini_txt)
        self.assertIn("; keep", ini_txt)
        self.assertTrue(os.path.isfile(os.path.join(ef_dir, ".shrine-reload")))

    def test_a_tool_with_switches_is_shown(self):
        """Mods/Tools: a tool with [Feature] switches is a group with those switches, one without is not shown (forge-core-tests/ToolTests.cs)"""
        import shrine_keybinds, shrine_report, shrine_settings
        menu = os.path.join(self.game, "Mods", "Tools", "Menu")
        for d in (menu, os.path.join(self.game, "Mods", "Tools", "Quiet"), os.path.join(self.game, "Performance", "EngineFix")):
            os.makedirs(d, exist_ok=True)
        write(os.path.join(self.game, "Nioh3Engine.asi"), b"ENGINE")
        write(os.path.join(self.game, "Performance", "EngineFix", "Nioh3EngineFix.dll"), b"EF")
        write(os.path.join(menu, "Nioh3Menu.ini"), b"[Menu]\nGlow=0\n[Overlay]\nFpsCounter=0\n")

        def group_of_menu():
            store = shrine_settings.SettingsStore(self.game)
            return next(c.group for c in store.categories if any(i.key == "FpsCounter" for i in c.items))

        self.assertEqual(group_of_menu(), "Mod Menu")
        write(os.path.join(menu, "Lantern.dll"), b"DLL")
        write(os.path.join(menu, "Lantern.log"), b"one\ntwo\nthree\nfour\n")
        write(os.path.join(menu, "manifest.ini"), b"[Mod]\nName=Lantern\nDll=Lantern.dll\nTool=1\nDisplayName=Lantern & Overlay\nIni=Nioh3Menu.ini\nReportLogLines=3\n"
              b"[Feature]\nId=Glow\nSection=Menu\nKey=Glow\n[Feature]\nId=Fps\nSection=Overlay\nKey=FpsCounter\n")
        quiet = os.path.join(self.game, "Mods", "Tools", "Quiet")
        write(os.path.join(quiet, "Quiet.dll"), b"DLL")
        write(os.path.join(quiet, "Quiet.log"), b"quiet tool\n")
        write(os.path.join(quiet, "manifest.ini"), b"[Mod]\nName=Quiet\nDll=Quiet.dll\nTool=1\n")
        # saved while the switch was in Engine Fix
        write(os.path.join(self.game, "shrine-names.json"), b'{"Feature/EngineFix/Glow": "My glow"}')
        write(os.path.join(self.game, "shrine-layout.json"), b'[{"Name": "Mine", "Mods": ["Feature/EngineFix/Glow"]}]')
        library = lib.Library(self.game)
        mods = library.read()
        tool = [m for m in mods if m.is_feature]
        self.assertEqual([m.name for m in tool], ["Feature/Lantern/Fps", "Feature/Lantern/Glow"])
        self.assertFalse([m.name for m in mods if "Quiet" in m.name or m.module_key == "Lantern"])
        self.assertEqual({(m.pack_name, m.parent_title, m.parent_enabled) for m in tool}, {("Lantern & Overlay", "Lantern & Overlay", True)})
        self.assertEqual(tool[1].title, "My glow")
        self.assertEqual(next(c.mods for c in library.read_categories(mods)[0] if c.name == "Mine"), ["Feature/Lantern/Glow"])
        self.assertTrue(library.toggle(tool[1]))
        with open(os.path.join(menu, "Nioh3Menu.ini"), encoding="utf-8") as fh:
            self.assertIn("Glow=1", fh.read())
        self.assertEqual(group_of_menu(), "Mod Menu")
        keys = shrine_keybinds.KeybindStore(self.game)
        keys.reload(library, shrine_settings.SettingsStore(self.game))
        key = next(e for e in keys.entries if e.id == "Menu:Menu.Key")
        self.assertEqual((key.mod_key, key.mod_display_name, key.is_mod_enabled), ("Lantern", "Mod Menu", True))
        snap = shrine_report.build_snapshot(self.game)
        self.assertIn("two\nthree\nfour", snap)
        self.assertNotIn("one\ntwo", snap)
        self.assertIn("quiet tool", snap)

    def test_menu_switches_write_the_ini_the_game_reads(self):
        """The menu's real manifest: every switch of it lands in Mods/Tools/Menu/Nioh3Menu.ini (mod/shared/menu_ini.h)"""
        manifest = REPO / "mod" / "tools" / "menu" / "manifest.ini"
        if not manifest.is_file():
            self.skipTest("mod/ not in this checkout")
        write(os.path.join(self.game, "Nioh3Engine.asi"), b"ENGINE")
        ef_dir = os.path.join(self.game, "Performance", "EngineFix")
        os.makedirs(ef_dir, exist_ok=True)
        write(os.path.join(ef_dir, "Nioh3EngineFix.dll"), b"EFDLL")
        write(os.path.join(ef_dir, "Nioh3EngineFix.ini"), b"[General]\nAutoContinueLoad=0\n")
        menu_ini = os.path.join(self.game, "Mods", "Tools", "Menu", "Nioh3Menu.ini")
        os.makedirs(os.path.dirname(menu_ini), exist_ok=True)
        write(os.path.join(os.path.dirname(menu_ini), "Nioh3Menu.dll"), b"MENUDLL")
        write(os.path.join(os.path.dirname(menu_ini), "manifest.ini"), manifest.read_bytes())
        library = lib.Library(self.game)
        menus = [m for m in library.read() if m.is_feature and os.path.basename(m.feature_ini_path) == "Nioh3Menu.ini"]
        self.assertGreaterEqual(len(menus), 5)
        for m in menus:
            on = library.toggle(m)
            want = m.feature_on_value if on else m.feature_off_value
            self.assertEqual(smod.read_ini(menu_ini)[m.feature_section.lower()][m.feature_key.lower()], want, m.name)
            self.assertEqual(next(x for x in library.read() if x.name == m.name).enabled, on)
        self.assertFalse(os.path.exists(os.path.join(self.game, "Nioh3Menu.ini")))
        self.assertEqual(list(smod.read_ini(os.path.join(ef_dir, "Nioh3EngineFix.ini"))), ["general"])


class NativeWindowFirst(Base):
    """Linux players get a native window with nothing to install: bundled build, then Tk, then webview, browser last."""

    def make_launcher(self, binary_body=None, python_tk_rc=0):
        folder = Path(self.tmp) / "Nioh3ModForge" / "linux"
        folder.mkdir(parents=True)
        shutil.copyfile(Path(__file__).with_name("shrine.sh"), folder / "shrine.sh")
        if binary_body is not None:
            (folder / "nioh3-mod-forge").write_text("#!/bin/sh\n" + binary_body + "\n", newline="\n")
            os.chmod(folder / "nioh3-mod-forge", 0o755)
        fakebin = Path(self.tmp) / "fakebin"
        fakebin.mkdir()
        (fakebin / "python3").write_text(
            "#!/bin/sh\n"
            f'if [ "$1" = "-c" ]; then exit {python_tk_rc}; fi\n'
            'echo "PY $(basename "$1") reason=${NIOH3_FORGE_FALLBACK_REASON:-} args=$*"\n', newline="\n")
        os.chmod(fakebin / "python3", 0o755)
        env = dict(os.environ, PATH=str(fakebin) + os.pathsep + os.environ.get("PATH", ""))
        env.pop("NIOH3_FORGE_NO_NATIVE", None)
        env.pop("NIOH3_FORGE_FALLBACK_REASON", None)
        return folder / "shrine.sh", env

    def run_sh(self, script, env, *args):
        sh = shutil.which("sh")
        if not sh:
            self.skipTest("no sh")
        return subprocess.run([sh, str(script), *args], env=env, capture_output=True, text=True, timeout=30)

    def test_shrine_sh_runs_the_bundled_native_build_first(self):
        script, env = self.make_launcher('echo "NATIVE $*"')
        r = self.run_sh(script, env, "--root", "/g")
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertEqual(r.stdout.strip(), "NATIVE --root /g")

    def test_shrine_sh_keeps_the_native_exit_code(self):
        script, env = self.make_launcher("exit 2")
        self.assertEqual(self.run_sh(script, env).returncode, 2)

    def test_unusable_native_build_falls_back_to_tk_source(self):
        for rc in (126, 127, 255):
            with self.subTest(rc=rc):
                shutil.rmtree(Path(self.tmp) / "Nioh3ModForge", ignore_errors=True)
                shutil.rmtree(Path(self.tmp) / "fakebin", ignore_errors=True)
                script, env = self.make_launcher(f"exit {rc}")
                r = self.run_sh(script, env, "--root", "/g")
                self.assertEqual(r.returncode, 0, r.stderr)
                self.assertTrue(r.stdout.startswith("PY shrine_tk.py"), r.stdout)
                self.assertIn("native build could not start", r.stderr)

    def test_without_native_build_or_tkinter_web_ui_gets_the_reason(self):
        script, env = self.make_launcher(None, python_tk_rc=1)
        r = self.run_sh(script, env)
        self.assertTrue(r.stdout.startswith("PY shrine_web.py reason=tkinter is not installed"), r.stdout)

    def test_selftest_without_tkinter_never_opens_the_web_ui(self):
        script, env = self.make_launcher(None, python_tk_rc=1)
        r = self.run_sh(script, env, "--root", "/g", "--selftest")
        self.assertTrue(r.stdout.startswith("PY shrine_tk.py"), r.stdout)
        r = self.run_sh(script, env, "--", "--selftest")  # after "--" it is a dropped file's name
        self.assertTrue(r.stdout.startswith("PY shrine_web.py"), r.stdout)

    def test_no_display_check_in_shell_tk_decides_itself(self):
        script, env = self.make_launcher(None, python_tk_rc=0)
        env.pop("DISPLAY", None)
        env.pop("WAYLAND_DISPLAY", None)
        r = self.run_sh(script, env)
        self.assertTrue(r.stdout.startswith("PY shrine_tk.py"), r.stdout)

    def test_web_flag_skips_native_build(self):
        script, env = self.make_launcher('echo NATIVE')
        r = self.run_sh(script, env, "--web")
        self.assertTrue(r.stdout.startswith("PY shrine_web.py"), r.stdout)

    def test_shrine_sh_is_lf_and_posix(self):
        data = Path(__file__).with_name("shrine.sh").read_bytes()
        self.assertNotIn(b"\r\n", data)
        self.assertTrue(data.startswith(b"#!/bin/sh\n"))

    def tk_main(self, argv, *, has_tk=True, make_root=None):
        import shrine_tk
        import shrine_web
        calls = {}

        def fake_web(av):
            calls["web"] = list(av)
            calls["reason"] = os.environ.get(shrine_web.FALLBACK_REASON_ENV)
            return 0

        app = mock.MagicMock()
        with mock.patch.object(shrine_tk, "HAS_TK", has_tk), \
                mock.patch.object(shrine_tk, "make_root", make_root or mock.MagicMock()), \
                mock.patch.object(shrine_tk, "ShrineApp", return_value=app), \
                mock.patch.object(shrine_tk.lib, "ensure_linux_desktop_entry"), \
                mock.patch.object(shrine_web, "main", side_effect=fake_web), \
                mock.patch.dict(os.environ, {}, clear=False):
            os.environ.pop(shrine_web.FALLBACK_REASON_ENV, None)
            rc = shrine_tk.main(argv)
        return rc, calls, app

    def test_tk_missing_falls_back_with_web_safe_args_and_reason(self):
        rc, calls, _ = self.tk_main(["--root", self.game, "--settings", "s.txt", "--tab", "keybinds",
                                     "--search", "x", "a.asi"], has_tk=False)
        self.assertEqual(rc, 0)
        self.assertEqual(calls["web"], ["--settings", "s.txt", "--root", self.game])
        self.assertIn("tkinter is not installed", calls["reason"])

    def test_tk_window_failure_falls_back_with_reason(self):
        boom = mock.MagicMock(side_effect=RuntimeError("couldn't connect to display"))
        rc, calls, _ = self.tk_main(["--settings", "s.txt"], make_root=boom)
        self.assertEqual(calls["web"], ["--settings", "s.txt"])
        self.assertIn("couldn't connect to display", calls["reason"])

    def test_tk_window_opens_without_web_and_imports_desktop_drops(self):
        root = mock.MagicMock()
        rc, calls, app = self.tk_main(["--root", self.game, "--", "-dash.asi", "b.zip"],
                                      make_root=mock.MagicMock(return_value=root))
        self.assertEqual(rc, 0)
        self.assertNotIn("web", calls)
        app.import_paths.assert_called_once_with(["-dash.asi", "b.zip"])
        root.mainloop.assert_called_once()

    def test_web_ui_prefers_native_webview_window(self):
        import shrine_web
        backend = mock.MagicMock(return_value=True)
        with mock.patch.object(shrine_web, "NATIVE_WINDOW_BACKENDS", [backend]), \
                mock.patch.object(shrine_web.webbrowser, "open") as wb, \
                mock.patch.object(shrine_web.subprocess, "Popen") as popen:
            self.assertTrue(shrine_web.show_ui("http://127.0.0.1:1/"))
        backend.assert_called_once_with("http://127.0.0.1:1/")
        wb.assert_not_called()
        popen.assert_not_called()

    def test_web_ui_uses_app_window_browser_before_a_tab(self):
        import shrine_web
        bad = mock.MagicMock(side_effect=ImportError("no webview"))
        with mock.patch.object(shrine_web, "NATIVE_WINDOW_BACKENDS", [bad]), \
                mock.patch.object(shrine_web.shutil, "which", side_effect=lambda n: "/usr/bin/chromium" if n == "chromium" else None), \
                mock.patch.object(shrine_web.webbrowser, "open") as wb, \
                mock.patch.object(shrine_web.subprocess, "Popen") as popen:
            self.assertFalse(shrine_web.show_ui("http://127.0.0.1:1/"))
        self.assertEqual(popen.call_args_list[0].args[0], ["/usr/bin/chromium", "--app=http://127.0.0.1:1/", "--new-window"])
        wb.assert_not_called()

    def test_web_ui_browser_tab_is_last_resort_and_explained(self):
        import shrine_web
        with mock.patch.object(shrine_web, "NATIVE_WINDOW_BACKENDS", [mock.MagicMock(return_value=False)]), \
                mock.patch.object(shrine_web.shutil, "which", return_value=None), \
                mock.patch.object(shrine_web.webbrowser, "open") as wb, \
                mock.patch.object(shrine_web, "tell_user") as tell, \
                mock.patch.dict(os.environ, {shrine_web.FALLBACK_REASON_ENV: "tkinter is not installed for python3"}):
            self.assertFalse(shrine_web.show_ui("http://127.0.0.1:1/"))
        wb.assert_called_once_with("http://127.0.0.1:1/")
        self.assertIn("tkinter is not installed", tell.call_args.args[0])

    def test_web_main_ignores_tk_only_args(self):
        import shrine_web
        srv = mock.MagicMock()
        srv.server_address = ("127.0.0.1", 5)
        with mock.patch.object(shrine_web, "ForgeState"), \
                mock.patch.object(shrine_web, "create_server", return_value=(srv, "tok")):
            rc = shrine_web.main(["--web", "--no-browser", "--tab", "mods", "--search", "x", "a.asi"])
        self.assertEqual(rc, 0)
        srv.shutdown.assert_called_once()

    def test_frozen_build_reads_rules_beside_the_binary(self):
        forge = Path(self.tmp) / "Nioh3ModForge"
        (forge / "linux").mkdir(parents=True)
        exe = forge / "linux" / "nioh3-mod-forge"
        exe.write_bytes(b"\x7fELF")
        meipass = Path(self.tmp) / "_MEI123"
        with mock.patch.object(sys, "frozen", True, create=True), \
                mock.patch.object(sys, "executable", str(exe)), \
                mock.patch.object(sys, "_MEIPASS", str(meipass), create=True):
            self.assertEqual(lib._resource_dir(), meipass)
            (forge / "rules.json").write_text("{}")
            self.assertEqual(lib._resource_dir(), forge.resolve())


class ForgeFolders(Base):
    """Folders & files list (mirror of ForgeFolders.cs): paths come from the same resolution Mod Forge uses."""

    def _layout2(self):
        def write(path, data):
            os.makedirs(os.path.dirname(path), exist_ok=True)
            with open(path, "wb") as fh:
                fh.write(data)
        ef = os.path.join(self.game, "Performance", "EngineFix")
        os.makedirs(self.g("Nioh3CrashReports"))
        write(os.path.join(ef, "Nioh3EngineFix.dll"), b"EF")
        write(os.path.join(ef, "Nioh3EngineFix.ini"), b"[Overlay]\n")
        write(os.path.join(ef, "Nioh3EngineFix.log"), b"ef\n")
        write(self.g("Nioh3Engine.asi"), b"ENGINE")
        write(self.g("Nioh3Engine.ini"), b"[Mods]\n")
        write(self.g("Nioh3Engine.log"), b"loaded\n")
        write(os.path.join(self.game, "Mods", "Training", "Nioh3Training.ini"), b"[T]\n")
        write(os.path.join(self.game, "Mods", "Training", "manifest.ini"), b"[Module]\n")
        write(os.path.join(self.game, "Mods", ".hidden", "Skip.ini"), b"")
        write(os.path.join(self.game, "plugins", "SomePlugin.ini"), b"")
        os.makedirs(self.g("shrine-update-backup-20250101-000000"))
        os.makedirs(self.g("shrine-update-backup-20260301-120000"))
        os.makedirs(lib.outfit_overlay.directory(self.game), exist_ok=True)
        return ef

    def test_paths_resolve_like_mod_forge(self):
        ef = self._layout2()
        settings = os.path.join(self.tmp, "state", "game-folder.txt")
        locs = lib.forge_locations(self.game, settings)
        by = {l.label: l for l in locs}
        self.assertEqual(by["Nioh 3 game folder"].path, os.path.abspath(self.game))
        self.assertTrue(by["Performance/EngineFix"].exists)
        self.assertEqual(by["Performance/EngineFix"].path, ef)
        self.assertFalse(by["Performance/FpsShaders"].exists)
        self.assertTrue(by["Performance/FpsShaders"].path.endswith(os.path.join("Performance", "FpsShaders")))
        self.assertTrue(by["plugins"].exists)
        self.assertFalse(by["scripts"].exists)
        # Loose File Loader reads <game>/mods: matched case-insensitively to Mods, like Wine does
        self.assertTrue(by["Loose File Loader folder (mods)"].exists)
        self.assertEqual(os.path.normcase(by["Loose File Loader folder (mods)"].path),
                         os.path.normcase(os.path.join(self.game, "Mods")))
        inis = {os.path.basename(l.path) for l in locs if l.group == lib.GROUP_INIS}
        self.assertEqual(inis, {"Nioh3Engine.ini", "Nioh3EngineFix.ini", "Nioh3Training.ini", "SomePlugin.ini"})
        self.assertIn("Training", by["Nioh3Training.ini"].description)
        self.assertTrue(by["Nioh3EngineFix.log"].is_file and by["Nioh3EngineFix.log"].exists)
        self.assertEqual(by["Crash reports (Nioh3CrashReports)"].path, self.g("Nioh3CrashReports"))
        self.assertEqual(by["Sent reports (Nioh3Reports)"].path, self.g("Nioh3Reports"))
        self.assertEqual(os.path.basename(by["Latest mod update backup"].path), "shrine-update-backup-20260301-120000")
        self.assertTrue(by["Outfit files for the game (overlay)"].exists)
        self.assertFalse(by["Old .asi backups"].exists)
        self.assertEqual(by["Mod Forge settings folder"].path, os.path.dirname(os.path.abspath(settings)))

    def test_layout1_and_no_game_never_throw(self):
        os.makedirs(self.g("Nioh3CrashReports"))   # Base puts Nioh3EngineFix.asi in the game folder (layout 1)
        self.assertEqual(lib.crash_reports_dir(self.game), self.g("Nioh3CrashReports"))
        by = {l.label: l for l in lib.forge_locations(self.game, None)}
        self.assertIsNone(by["Latest mod update backup"].path)
        none = lib.forge_locations(None, None)
        self.assertTrue(all(not l.exists for l in none))
        self.assertFalse(any(l.group == lib.GROUP_INIS for l in none))
        with self.assertRaises(lib.ShrineError):
            lib.open_location(none[0])
        missing = by["scripts"]
        with self.assertRaises(lib.ShrineError):
            lib.open_location(missing)

    def test_open_commands(self):
        self.assertEqual(lib.open_location_command("/g/Mods", False, windows=False), ["xdg-open", "/g/Mods"])
        self.assertEqual(lib.open_location_command("/g/Mods/a.ini", True, windows=False), ["xdg-open", "/g/Mods"])
        self.assertEqual(lib.open_location_command(r"C:\G\a.ini", True, windows=True), 'explorer.exe /select,"C:\\G\\a.ini"')
        self.assertEqual(lib.open_location_command(r"C:\G", False, windows=True), 'explorer.exe "C:\\G"')

    def test_web_folders_only_opens_listed_places(self):
        import threading
        import urllib.request
        import shrine_web
        self._layout2()
        state = shrine_web.ForgeState(os.path.join(self.tmp, "web.txt"), initial_root=self.game, discover=False)
        srv, tok = shrine_web.create_server(state, port=0)
        th = threading.Thread(target=srv.serve_forever, daemon=True)
        th.start()
        base = f"http://127.0.0.1:{srv.server_address[1]}"

        def post(path, payload):
            req = urllib.request.Request(base + path, data=json.dumps(payload).encode("utf-8"), method="POST",
                                         headers={"X-Forge-Token": tok, "Content-Type": "application/json"})
            try:
                return json.loads(urllib.request.urlopen(req, timeout=5).read().decode("utf-8"))
            except urllib.error.HTTPError as e:
                return json.loads(e.read().decode("utf-8"))
        import urllib.error
        try:
            html = urllib.request.urlopen(base + "/", timeout=5).read().decode("utf-8")
            self.assertIn("tabFolders", html)
            locs = post("/api/folders", {})["locations"]
            self.assertTrue(any(l["label"] == "Nioh3Training.ini" and l["exists"] for l in locs))
            idx = next(i for i, l in enumerate(locs) if l["label"] == "scripts")
            self.assertIn("not found", post("/api/open_location", {"index": idx, "path": locs[idx]["path"]})["error"])
            self.assertIn("changed", post("/api/open_location", {"index": 0, "path": "/etc"})["error"])
            self.assertIn("not installed", post("/api/open_trials", {})["error"])
        finally:
            srv.shutdown()
            srv.server_close()

    def test_tk_folders_window(self):
        try:
            import tkinter as tk
            import shrine_tk as ui
            root = tk.Tk()
        except Exception as e:
            self.skipTest("tkinter/display unavailable: " + str(e))
        root.withdraw()
        try:
            self._layout2()
            app = ui.ShrineApp(root, settings=os.path.join(self.tmp, "s.txt"),
                               initial_root=self.game, discover=False, launcher=lambda: None)
            top = app.show_folders()
            labels = []

            def walk(w):
                for c in w.winfo_children():
                    if isinstance(c, tk.Label):
                        labels.append(c.cget("text"))
                    walk(c)
            walk(top)
            self.assertIn("Nioh3Training.ini", labels)
            self.assertIn("(not found)", labels)
            self.assertIn("Show file", labels)
            top.destroy()
        finally:
            root.destroy()


class TidyFolder(Base):
    """The Nioh3Engine folder layout: names stay the classic ones, files are read and written where they really are."""

    def _tidy(self, moved):
        import engine_layout
        home = self.g("Nioh3Engine")
        mods = os.path.join(self.tmp, "Mods デッキ 100%") if moved else os.path.join(home, "Mods")
        os.unlink(self.g("Nioh3EngineFix.asi"))
        for d in (os.path.join(home, "Common"), os.path.join(home, "Performance", "EngineFix"), os.path.join(mods, "Training"), self.g("Mods")):
            os.makedirs(d)
        write(self.g("Nioh3Engine.asi"), b"ENGINE")
        write(self.g("Other.asi"), b"OTHER")
        write(os.path.join(home, "Common", "Core.dll"), b"CORE")
        write(os.path.join(home, "Nioh3Engine.ini"), ("[Mods]\r\nTraining=1\r\n[Paths]\r\nModsFolder=" + (
            engine_layout.encode_mods_folder(engine_layout.to_windows(mods)) if moved else "") + "\r\n").encode("ascii"))
        write(os.path.join(home, "Nioh3Engine.log"), b"loaded\n")
        write(os.path.join(home, "Performance", "EngineFix", "Nioh3EngineFix.dll"), b"EF")
        write(os.path.join(home, "Performance", "EngineFix", "Nioh3EngineFix.ini"), b"[Report]\r\nShareData=0\r\n")
        write(os.path.join(mods, "Training", "Nioh3Training.dll"), b"TRAINING")
        write(os.path.join(mods, "Training", "Nioh3Training.ini"), b"[Training]\r\n")
        write(os.path.join(mods, "Training", "manifest.ini"), b"[Module]\nName=Training\n")
        return home, mods

    def test_reads_and_writes_the_right_places(self):
        import forge_layout
        import shrine_report as rep
        for moved in (False, True):
            with self.subTest(moved=moved):
                if moved:
                    self.tearDown()
                    self.setUp()
                home, mods = self._tidy(moved)
                game = lib.Library(home)  # choosing Nioh3Engine opens the game above it
                self.assertEqual(os.path.normcase(game.root), os.path.normcase(os.path.abspath(self.game)))
                items = {m.name: m for m in game.read()}
                self.assertTrue(items["Mods/Training"].enabled)
                self.assertIn("Other.asi", items)
                self.assertFalse(game.toggle(items["Mods/Training"]))
                with open(os.path.join(home, "Nioh3Engine.ini"), encoding="ascii") as fh:
                    self.assertIn("Training=0", fh.read().replace(" ", ""))
                game.toggle(items["Other.asi"])
                self.assertTrue(os.path.isfile(self.g("Other.asi" + lib.PARKED)))
                game.set_title("Mods/Training", "My training")
                self.assertTrue(os.path.isfile(os.path.join(home, lib.NAMES_FILE)))
                lib.log_activity(game.root, "TEST", "x")
                self.assertTrue(os.path.isfile(os.path.join(home, lib.ACTIVITY_LOG)))

                self.assertEqual(forge_layout.at(self.game, "package/root.rdb"), os.path.join(self.game, "package", "root.rdb"))
                self.assertEqual(forge_layout.at(self.game, "Other.asi.shrine-off"), self.g("Other.asi.shrine-off"))
                dll = os.path.join(mods, "Training", "Nioh3Training.dll")
                self.assertEqual(forge_layout.at(self.game, "Mods/Training/Nioh3Training.dll"), dll)
                self.assertEqual(forge_layout.rel(self.game, dll), os.path.join("Mods", "Training", "Nioh3Training.dll"))
                self.assertIsNone(forge_layout.rel(self.game, self.tmp))
                self.assertEqual(smod.SettingsStore(self.game).resolve_module_ini("Nioh3Training"), os.path.join(mods, "Training", "Nioh3Training.ini"))

                locs = {x.label: x for x in lib.forge_locations(self.game)}
                self.assertEqual((locs["Mod folder"].path, locs["Mods"].path), (home, mods))
                self.assertIn(os.path.join(mods, "Training", "Nioh3Training.ini"), [x.path for x in lib.forge_locations(self.game)])
                self.assertIn("tidy", rep.folder_layout(self.game))
                snap = rep.build_snapshot(self.game, game)
                self.assertIn("loaded", snap)
                names = zipfile.ZipFile(__import__("io").BytesIO(rep.build_bundle(self.game, None, snap, 1)["zip"])).namelist()
                self.assertTrue(any(n.replace("\\", "/") == "configs/Mods/Training/Nioh3Training.ini" for n in names), names)

                # drops: a module goes to the Mods folder, files for the Loose File Loader to <game>/mods, .asi beside the game
                pack = os.path.join(self.tmp, "pack")
                os.makedirs(os.path.join(pack, "Mods", "Hud"))
                write(os.path.join(pack, "New.asi"), b"NEW")
                write(os.path.join(pack, "Mods", "Hud", "Hud.dll"), b"HUD")
                write(os.path.join(pack, "Mods", "Hud", "manifest.ini"), b"[Module]\nName=Hud\n")
                game.import_loose(pack)
                self.assertTrue(os.path.isfile(os.path.join(mods, "Hud", "Hud.dll")))
                self.assertTrue(os.path.isfile(self.g("New.asi" + lib.PARKED)))
                loose = os.path.join(self.tmp, "loose")
                os.makedirs(os.path.join(loose, "mods", "Outfit"))
                write(os.path.join(loose, "New.asi"), b"NEW")
                write(os.path.join(loose, "mods", "Outfit", "0x1.g1m"), b"MESH")
                game.import_loose(loose)
                self.assertTrue(os.path.isfile(os.path.join(self.game, "Mods", "Outfit", "0x1.g1m")))

                hud = next(m for m in game.read() if m.name == "Mods/Hud")
                game.delete(hud)
                self.assertFalse(os.path.exists(os.path.join(mods, "Hud")))
                self.assertTrue(os.path.isdir(os.path.join(mods, "Training")))
                self.assertEqual([n for n in os.listdir(self.game) if n.lower().startswith(("shrine", ".shrine", "performance", "common", "nioh3engine.i"))], [])

    def test_missing_mods_folder_is_shown(self):
        home, _ = self._tidy(False)
        gone = os.path.join(self.tmp, "gone")
        import engine_layout
        write(os.path.join(home, "Nioh3Engine.ini"), ("[Paths]\nModsFolder=" + engine_layout.to_windows(gone) + "\n").encode())
        mods = next(x for x in lib.forge_locations(self.game) if x.label == "Mods")
        self.assertIn("is not there", mods.description)
        self.assertEqual(mods.path, os.path.join(home, "Mods"))

    def test_finds_the_game_it_lies_in(self):
        import forge_layout
        home, _ = self._tidy(False)
        for d in (os.path.join(home, "Nioh3ModForge", "linux"), self.g("Nioh3ModForge/linux")):
            os.makedirs(d)
            with mock.patch.object(forge_layout, "__file__", os.path.join(d, "forge_layout.py")):
                self.assertTrue(os.path.samefile(forge_layout.own_game_dirs()[0], self.game))
                self.assertTrue(os.path.samefile(lib.default_game_dirs()[0], self.game))

    def test_same_names_as_the_windows_app(self):
        import forge_layout
        import re
        source = Path(__file__).resolve().parents[2] / "forge-core" / "EngineLayout.cs"
        if not source.is_file():
            self.skipTest("Windows source not here")
        self.assertIn('ForgeNames.Texts("ownStems").Concat(new[] { SavesStem })', source.read_text(encoding="utf-8"))  # one list for both: rules.json
        self.assertIn("Nioh3EngineFix", forge_layout.STEMS)


class LaunchWithTests(Base):
    """Launch with: Steam (default) or a custom command run as an argv list, never through a shell."""

    def setUp(self):
        super().setUp()
        import shrine_launch
        self.lm = shrine_launch
        self.settings = os.path.join(self.tmp, "cfg", "game-folder.txt")
        self.prog = os.path.abspath(sys.executable)

    def test_parse_defaults_and_round_trip(self):
        lm = self.lm
        self.assertEqual(lm.load(self.settings).method, "steam")
        for bad in (None, [], {"method": "warp"}, {"method": 3}, {"method": "direct"}):
            self.assertEqual(lm.parse(bad).method, "steam")
        self.assertEqual(lm.parse({"method": " Custom ", "argv": ["a", 1]}).argv, [])
        self.assertEqual(os.path.dirname(lm.config_path(self.settings)), os.path.dirname(os.path.abspath(self.settings)))
        cfg = lm.from_fields("custom", '"' + self.prog + '"', "--x 'two words' a;b", self.tmp)
        self.assertEqual(cfg.argv, [self.prog, "--x", "two words", "a;b"])
        lm.save(self.settings, cfg)
        back = lm.load(self.settings)
        self.assertEqual((back.method, back.argv, back.cwd), ("custom", cfg.argv, self.tmp))
        f = lm.to_fields(back)
        self.assertTrue(f["ok"])
        self.assertEqual(lm.from_fields(f["method"], f["program"], f["args"], f["cwd"]).argv, cfg.argv)
        self.assertIn("doesn't need to be open", f["note"])
        # Arguments without a program stay arguments (launcher/forge-core/LaunchWith.cs reads and writes the same file).
        lm.save(self.settings, lm.from_fields("custom", "", "A=1 'x y'", ""))
        with open(lm.config_path(self.settings), encoding="utf-8") as fh:
            self.assertEqual(json.load(fh), {"method": "custom", "argv": [], "cwd": "", "args": ["A=1", "x y"]})
        f = lm.to_fields(lm.load(self.settings))
        self.assertEqual((f["program"], f["args"], f["ok"]), ("", "A=1 'x y'", False))
        with self.assertRaises(lib.ShrineError):
            lm.from_fields("custom", self.prog, "--x 'open", "")
        write(lm.config_path(self.settings), b"{not json")
        self.assertEqual(lm.load(self.settings).method, "steam")

    def test_validation_messages(self):
        lm = self.lm
        C = lm.LaunchConfig
        self.assertIsNone(lm.validate(C()))
        self.assertIn("Pick the program", lm.validate(C(method="custom")))
        missing = os.path.join(self.tmp, "nope", "lutris")
        self.assertIn("not found", lm.validate(C(method="custom", argv=[missing])))
        self.assertIn("folder", lm.validate(C(method="custom", argv=[self.tmp])))
        self.assertIn("not found on PATH", lm.validate(C(method="custom", argv=["no-such-launcher-xyz"])))
        self.assertIn("full path", lm.validate(C(method="custom", argv=["./" + os.path.basename(self.prog)])))
        self.assertIn("Mod Forge itself", lm.validate(C(method="custom", argv=[os.path.join(self.tmp, "shrine.sh")])))
        self.assertIn("working folder", lm.validate(C(method="custom", argv=[self.prog], cwd=os.path.join(self.tmp, "gone"))))
        self.assertIn("line breaks", lm.validate(C(method="custom", argv=[self.prog, "a\nb"])))
        if os.name != "nt":
            plain = self.src("run.sh", b"#!/bin/sh\n")
            os.chmod(plain, 0o644)
            self.assertIn("not executable", lm.validate(C(method="custom", argv=[plain])))

    def test_launch_uses_argv_list_without_shell(self):
        lm = self.lm
        steam, calls = [], []
        popen = lambda argv, **kw: calls.append((argv, kw))  # noqa: E731
        self.assertIn("Steam", lm.launch(lm.LaunchConfig(), lambda: steam.append(1), popen=popen))
        self.assertEqual((steam, calls), ([1], []))
        cfg = lm.from_fields("custom", self.prog, "-c 'x' ; rm -rf ~ $(id) `id`", "")
        msg = lm.launch(cfg, lambda: steam.append(1), is_running=lambda: False, popen=popen)
        self.assertIn(os.path.basename(self.prog), msg)
        argv, kw = calls[0]
        self.assertEqual(argv, [self.prog, "-c", "x", ";", "rm", "-rf", "~", "$(id)", "`id`"])
        self.assertIs(kw["shell"], False)
        self.assertEqual(kw["cwd"], os.path.dirname(self.prog))
        cfg.cwd = self.tmp
        lm.launch(cfg, lambda: None, popen=popen)
        self.assertEqual(calls[1][1]["cwd"], self.tmp)
        with self.assertRaises(lib.ShrineError) as ctx:
            lm.launch(cfg, lambda: None, is_running=lambda: True, popen=popen)
        self.assertIn("already running", str(ctx.exception))
        with self.assertRaises(lib.ShrineError):
            lm.launch(lm.LaunchConfig(method="custom", argv=[os.path.join(self.tmp, "gone")]), lambda: None, popen=popen)
        self.assertEqual(len(calls), 2)
        self.assertEqual(steam, [1])

    def test_steam_style_words_become_env(self):
        lm = self.lm
        # The reported line: Faugus with a Steam-style env word and %command%.
        cmd = lm.split_env(["faugus-launcher", "--game", "nioh-3", "WINEDLLOVERRIDES=dinput8=n,b", "%command%"])
        self.assertEqual(cmd.argv, ["faugus-launcher", "--game", "nioh-3"])
        self.assertEqual(cmd.env, {"WINEDLLOVERRIDES": "dinput8=n,b"})
        self.assertEqual(cmd.notes, [lm.STEAM_TOKEN_NOTE])
        # Leading words (also typed into the Program box), any case of %command%, words after it stay arguments.
        cmd = lm.split_env(["DXVK_HUD=fps", "MANGOHUD=1", "lutris", "lutris:rungame/nioh-3", "%COMMAND%", "X=1", "-dx"])
        self.assertEqual(cmd.argv, ["lutris", "lutris:rungame/nioh-3", "X=1", "-dx"])
        self.assertEqual(cmd.env, {"DXVK_HUD": "fps", "MANGOHUD": "1"})
        # Options, URLs, paths and bad names never count as env words; an empty value does.
        words = ["heroic", "--opt=x", "heroic://launch?a=b", "/x=y", "1A=2", "A-B=1", "=v", "E="]
        cmd = lm.split_env(words)
        self.assertEqual(cmd.argv, words[:-1])
        self.assertEqual((cmd.env, cmd.notes), ({"E": ""}, []))

    def test_dll_override_merge(self):
        lm = self.lm
        m = lm.merge_dll_override
        self.assertEqual(m(None), "dinput8=n,b")
        self.assertEqual(m(""), "dinput8=n,b")
        self.assertEqual(m("d3d11=n;"), "d3d11=n;dinput8=n,b")
        self.assertEqual(m("winmm,version=n,b"), "winmm,version=n,b;dinput8=n,b")
        for kept in ("dinput8=n,b", "dinput8=b", "d3d9,DInput8.dll=n", "dinput8=", "x=n; dinput8 =n"):
            self.assertEqual(m(kept), kept)
        C = lm.LaunchConfig
        self.assertEqual(lm.env_changes(C()), {})
        cfg = C(method="custom", argv=[self.prog])
        self.assertEqual(lm.env_changes(cfg, {}), {"WINEDLLOVERRIDES": "dinput8=n,b"})
        self.assertEqual(lm.env_changes(cfg, {"WINEDLLOVERRIDES": "d3d11=n"}), {"WINEDLLOVERRIDES": "d3d11=n;dinput8=n,b"})
        self.assertEqual(lm.env_changes(cfg, {"WINEDLLOVERRIDES": "dinput8=b"}), {})
        cfg = C(method="custom", argv=[self.prog, "WINEDLLOVERRIDES=dinput8=b", "FOO=bar"])
        self.assertEqual(lm.env_changes(cfg, {"WINEDLLOVERRIDES": "x=n"}), {"WINEDLLOVERRIDES": "dinput8=b", "FOO": "bar"})
        cfg = C(method="custom", argv=[self.prog, "WINEDLLOVERRIDES=winmm=n,b"])
        self.assertEqual(lm.env_changes(cfg, {}), {"WINEDLLOVERRIDES": "winmm=n,b;dinput8=n,b"})

    def test_reported_faugus_line_launches_with_env(self):
        lm = self.lm
        bindir = os.path.join(self.tmp, "bin")
        os.makedirs(bindir)
        fake = os.path.join(bindir, "faugus-launcher")
        write(fake, b"#!/bin/sh\n")
        os.chmod(fake, 0o755)
        # Saved the way 2.0.15 saved it: the words are kept as typed and the rule applies at launch.
        cfg = lm.from_fields("custom", fake, "--game nioh-3 WINEDLLOVERRIDES=dinput8=n,b %command%", "")
        self.assertEqual(cfg.argv, [fake, "--game", "nioh-3", "WINEDLLOVERRIDES=dinput8=n,b", "%command%"])
        lm.save(self.settings, cfg)
        cfg = lm.load(self.settings)
        calls = []
        with mock.patch.dict(os.environ, {"KEEP_ME": "1"}):
            os.environ.pop("WINEDLLOVERRIDES", None)
            lm.launch(cfg, lambda: None, is_running=lambda: False, popen=lambda argv, **kw: calls.append((argv, kw)))
            f = lm.to_fields(cfg)
        argv, kw = calls[0]
        self.assertEqual(argv, [fake, "--game", "nioh-3"])
        self.assertIs(kw["shell"], False)
        self.assertEqual(kw["env"]["WINEDLLOVERRIDES"], "dinput8=n,b")
        self.assertEqual(kw["env"]["KEEP_ME"], "1")
        self.assertTrue(f["ok"])
        self.assertTrue(f["status"].startswith("env: WINEDLLOVERRIDES=dinput8=n,b / runs: " + shlex.quote(fake) + " --game nioh-3"))
        self.assertIn("%command% is only for Steam launch options; removed.", f["status"])
        self.assertIn("program faugus-launcher, arguments --game <id>", f["hint"])
        # The arguments box shows what the player typed, not the rewritten line.
        self.assertIn("%command%", f["args"])
        # Without any player env, the override is still added; an env word typed in the Program box also works.
        calls.clear()
        with mock.patch.dict(os.environ, {"WINEDLLOVERRIDES": "d3d11=n"}):
            cfg2 = lm.from_fields("custom", "MANGOHUD=1", shlex.quote(fake) + " --game nioh-3", "")
            self.assertIsNone(lm.validate(cfg2))
            lm.launch(cfg2, lambda: None, popen=lambda argv, **kw: calls.append((argv, kw)))
            self.assertIn("env: MANGOHUD=1 WINEDLLOVERRIDES='d3d11=n;dinput8=n,b' / runs: ", lm.describe(cfg2))
        self.assertEqual(calls[0][0], [fake, "--game", "nioh-3"])
        self.assertEqual((calls[0][1]["env"]["WINEDLLOVERRIDES"], calls[0][1]["env"]["MANGOHUD"]),
                         ("d3d11=n;dinput8=n,b", "1"))
        self.assertIn("Pick the program", lm.validate(lm.from_fields("custom", "", "A=1 %command%", "")))

    def test_launcher_hints(self):
        lm = self.lm
        hint = lambda *argv: lm.hint(lm.LaunchConfig(method="custom", argv=list(argv)))  # noqa: E731
        self.assertIn("Faugus", hint("/usr/bin/faugus-launcher", "--game", "x"))
        self.assertIn("Faugus", hint("flatpak", "run", "io.github.Faugus.faugus-launcher"))
        self.assertIn("lutris:rungame/", hint("A=1", "lutris"))
        self.assertIn("heroic://launch/", hint("flatpak", "run", "com.heroicgameslauncher.hgl"))
        self.assertIn("Any launcher", hint("/opt/run.sh"))
        self.assertIn("Any launcher", lm.to_fields(lm.LaunchConfig())["hint"])

    def test_web_launch_with_api(self):
        import threading
        import urllib.error
        import urllib.request
        import shrine_web

        state = shrine_web.ForgeState(self.settings, initial_root=self.game, discover=False)
        srv, tok = shrine_web.create_server(state, port=0)
        threading.Thread(target=srv.serve_forever, daemon=True).start()
        base = f"http://127.0.0.1:{srv.server_address[1]}"

        def post(path, payload):
            req = urllib.request.Request(base + path, data=json.dumps(payload).encode("utf-8"), method="POST",
                                         headers={"X-Forge-Token": tok, "Content-Type": "application/json"})
            try:
                return json.loads(urllib.request.urlopen(req, timeout=5).read().decode("utf-8"))
            except urllib.error.HTTPError as e:
                with e:
                    return json.loads(e.read().decode("utf-8"))
        try:
            html = urllib.request.urlopen(base + "/", timeout=5).read().decode("utf-8")
            self.assertIn("Launch with", html)
            self.assertEqual(post("/api/launch_with", {})["launch_with"]["method"], "steam")
            bad = post("/api/launch_with", {"method": "custom", "program": os.path.join(self.tmp, "gone"), "args": "", "cwd": ""})
            self.assertFalse(bad["launch_with"]["ok"])
            with mock.patch("shrine_launch.subprocess.Popen") as popen, \
                    mock.patch.object(smod, "is_game_running", return_value=False):
                err = post("/api/launch", {})
                self.assertIn("not found", err["error"])
                popen.assert_not_called()
                pv = post("/api/launch_with", {"preview": True, "method": "custom", "program": self.prog,
                                               "args": "A=1 -c pass %command%", "cwd": ""})["launch_with"]
                self.assertIn("env: A=1 ", pv["status"])
                self.assertIn("removed", pv["status"])
                self.assertIn("Any launcher", pv["hint"])
                self.assertEqual(post("/api/launch_with", {})["launch_with"]["program"], os.path.join(self.tmp, "gone"))
                good = post("/api/launch_with", {"method": "custom", "program": self.prog, "args": "-c 'pass'", "cwd": self.tmp})
                self.assertTrue(good["launch_with"]["ok"])
                res = post("/api/launch", {})
                self.assertIn("Launch requested with", res["message"])
                popen.assert_called_once()
                self.assertEqual(popen.call_args[0][0], [self.prog, "-c", "pass"])
                self.assertIs(popen.call_args[1]["shell"], False)
                self.assertEqual(popen.call_args[1]["cwd"], self.tmp)
                self.assertIn("dinput8=n,b", popen.call_args[1]["env"]["WINEDLLOVERRIDES"])
        finally:
            srv.shutdown()
            srv.server_close()

    def test_tk_launch_button_follows_setting(self):
        try:
            import tkinter as tk
            root = tk.Tk()
        except Exception as e:
            self.skipTest("tkinter/display unavailable: " + str(e))
        root.withdraw()
        try:
            import shrine_tk
            app = shrine_tk.ShrineApp(root, settings=self.settings, initial_root=self.game, discover=False)
            res = app.apply_launch_with("custom", self.prog, "-c pass", "")
            self.assertTrue(res["ok"])
            with mock.patch("shrine_launch.subprocess.Popen") as popen, \
                    mock.patch.object(smod, "is_game_running", return_value=False), \
                    mock.patch.object(shrine_tk, "steam_launch") as steam:
                app.launch()
                popen.assert_called_once()
                self.assertEqual(popen.call_args[0][0], [self.prog, "-c", "pass"])
                self.assertIs(popen.call_args[1]["shell"], False)
                steam.assert_not_called()
                self.assertIn("Launch requested with", app.status.cget("text"))
                app.apply_launch_with("custom", os.path.join(self.tmp, "gone"), "", "")
                app.launch()
                popen.assert_called_once()
                self.assertIn("not found", app.status.cget("text"))
            app.apply_launch_with("custom", self.prog, "--game nioh-3 WINEDLLOVERRIDES=dinput8=n,b %command%", "")
            app.open_launch_with()
            self.assertIn("removed", app.launch_with_status.cget("text"))
            self.assertIn("Any launcher", app.launch_with_hint.cget("text"))
            app.launch_with_dialog.destroy()
        finally:
            root.destroy()


class GameDetectionTests(unittest.TestCase):
    """#292: only Nioh3.exe itself counts as the running game; wrappers, zombies and editors do not."""

    def setUp(self):
        self.proc = tempfile.mkdtemp(prefix="shrine-proc-")
        smod.set_game_running_override(None)
        smod.set_game_pids_override(None)

    def tearDown(self):
        shutil.rmtree(self.proc, ignore_errors=True)
        smod.set_game_running_override(None)
        smod.set_game_pids_override(None)

    def fake(self, pid, argv, state="S", comm=None):
        d = os.path.join(self.proc, str(pid))
        os.makedirs(d)
        write(os.path.join(d, "cmdline"), b"".join(a.encode() + b"\0" for a in argv))
        name = comm if comm is not None else (os.path.basename(argv[0].replace("\\", "/")) if argv else "x")[:15]
        write(os.path.join(d, "stat"), f"{pid} ({name}) {state} 1 1 1 0 -1".encode())
        write(os.path.join(d, "comm"), (name + "\n").encode())

    def test_only_the_game_process_counts(self):
        exe_unix = "/home/u/.steam/steam/steamapps/common/Nioh3/Nioh3.exe"
        self.fake(100, ["/home/u/.steam/ubuntu12_32/reaper", "SteamLaunch", "AppId=1", "--", "proton",
                        "waitforexitandrun", exe_unix])
        self.fake(101, ["/usr/bin/python3", "/home/u/.steam/Proton/proton", "waitforexitandrun", exe_unix])
        self.fake(102, ["/home/u/.steam/pressure-vessel/bin/pressure-vessel-wrap", "--", exe_unix])
        self.fake(103, ["/usr/bin/wineserver"], comm="wineserver")
        self.fake(104, ["/usr/bin/code", exe_unix])                       # editor with the path open
        self.fake(105, ["/usr/bin/nautilus", "/home/u/Nioh3.exe.bak"])
        self.fake(106, ["Z:\\home\\u\\Nioh3\\Nioh3.exe"], state="Z")  # zombie keeps a stale cmdline
        self.fake(107, [], state="Z")                                      # zombie, empty cmdline
        self.fake(108, ["C:\\windows\\system32\\steam.exe", exe_unix])
        self.fake(200, ["Z:\\home\\u\\Nioh3\\NIOH3.EXE", "-dx12"])
        self.fake(201, [exe_unix])
        self.fake(202, ["/opt/wine/bin/wine64-preloader", "Z:\\x\\launcher.exe"], comm="Nioh3.exe")
        self.fake(203, ["/opt/wine/bin/wine64-preloader", "Z:\\x\\Nioh3.exe"], comm="wine64-preloader")
        self.fake(999, [exe_unix])                                         # pretend this is Mod Forge itself
        os.makedirs(os.path.join(self.proc, "self"))
        self.assertEqual(smod.scan_game_pids(self.proc, self_pid=999), [200, 201, 202])
        self.assertEqual(smod.scan_game_pids(os.path.join(self.proc, "missing"), self_pid=1), [])

    def test_wrappers_only_means_not_running(self):
        exe = "/g/Nioh3.exe"
        self.fake(10, ["/s/reaper", "SteamLaunch", "--", exe])
        self.fake(11, ["python3", "/p/proton", "waitforexitandrun", exe])
        self.fake(12, [exe], state="Z")
        self.assertEqual(smod.scan_game_pids(self.proc, self_pid=1), [])

    def test_is_game_process_rules(self):
        f = smod.is_game_process
        self.assertTrue(f(5, b"Z:\\a b\\Nioh3.exe\0", "5 (Nioh3.exe) R 1", "Nioh3.exe"))
        self.assertFalse(f(5, b"Z:\\a b\\Nioh3.exe\0", "5 (Nioh3 (x) y) Z 1", "Nioh3.exe"))
        self.assertTrue(f(5, b"/g/nioh3.exe\0", "5 (my) proc) S 1"))
        self.assertFalse(f(5, b"/g/Nioh3.exe\0", "", "", self_pid=5))
        self.assertFalse(f(5, b"/g/Nioh3.exe.old\0"))
        self.assertFalse(f(5, b"/usr/bin/wineserver\0", "", "Nioh3.exe"))
        self.assertEqual(smod.proc_state("9 (a) b) c) D 1 2"), "D")

    def test_running_follows_pids_and_overrides(self):
        smod.set_game_pids_override(lambda: [7, 3])
        self.assertEqual(smod.game_pids(), [3, 7])
        self.assertTrue(smod.is_game_running())
        smod.set_game_pids_override(lambda: [])
        self.assertFalse(smod.is_game_running())
        smod.set_game_pids_override(None)
        smod.set_game_running_override(lambda: True)
        self.assertTrue(smod.is_game_running())
        self.assertEqual(smod.game_pids(), [])
        self.assertEqual(smod.describe_pids([4]), "PID 4")
        self.assertEqual(smod.describe_pids([4, 9]), "PIDs 4, 9")

    def test_end_game_terms_then_kills_only_detected_pids(self):
        import signal
        alive = {40, 41}
        sent = []

        def kill(pid, sig):
            sent.append((pid, sig))
            if pid == 40 or [p for p, _ in sent].count(pid) > 1:  # 40 obeys SIGTERM; 41 only dies to the 2nd signal
                alive.discard(pid)

        left = smod.end_game([40, 41, 77], wait=0.3, kill=kill, sleep=lambda s: None, current=lambda: sorted(alive))
        self.assertEqual(left, [])
        self.assertNotIn(77, [p for p, _ in sent])          # never signal a PID the detector did not return
        self.assertIn((41, getattr(signal, "SIGKILL", signal.SIGTERM)), sent)
        self.assertEqual(sent[0][1], signal.SIGTERM)
        stuck = smod.end_game([5], wait=0.2, kill=lambda p, s: None, sleep=lambda s: None, current=lambda: [5])
        self.assertEqual(stuck, [5])

    def test_web_launch_offers_and_ends_only_detected_pids(self):
        import threading
        import urllib.error
        import urllib.request
        import shrine_launch as lm
        import shrine_web
        tmp = tempfile.mkdtemp(prefix="shrine-web292-")
        self.addCleanup(shutil.rmtree, tmp, True)
        state = shrine_web.ForgeState(os.path.join(tmp, "web.txt"), initial_root=None, discover=False)
        srv, tok = shrine_web.create_server(state, port=0)
        threading.Thread(target=srv.serve_forever, daemon=True).start()
        base = f"http://127.0.0.1:{srv.server_address[1]}"

        def post(path, payload):
            req = urllib.request.Request(base + path, data=json.dumps(payload).encode("utf-8"), method="POST",
                                         headers={"X-Forge-Token": tok, "Content-Type": "application/json"})
            try:
                return json.loads(urllib.request.urlopen(req, timeout=5).read().decode("utf-8"))
            except urllib.error.HTTPError as e:
                return json.loads(e.read().decode("utf-8"))
        alive = [31, 32]
        smod.set_game_pids_override(lambda: list(alive))
        try:
            html = urllib.request.urlopen(base + "/", timeout=5).read().decode("utf-8")
            self.assertIn("/api/end_game", html)
            with mock.patch.object(lm, "launch", side_effect=lm.GameRunningError([31, 32])):
                d = post("/api/launch", {})
            self.assertEqual(d["game_pids"], [31, 32])
            self.assertIn("PIDs 31, 32", d["error"])
            ended = []
            with mock.patch.object(smod, "end_game", side_effect=lambda pids, **kw: ended.append(pids) or alive.clear() or []):
                d = post("/api/end_game", {"pids": [31, 99, "x", True]})
            self.assertEqual(ended, [[31]])                        # 99 / junk never reach the kill
            self.assertTrue(d["ok"])
            self.assertFalse(d["game_running"])
            self.assertIn("Ended Nioh 3 (PID 31)", d["message"])
        finally:
            smod.set_game_pids_override(None)
            srv.shutdown()
            srv.server_close()

    def test_launch_refusal_carries_pids(self):
        import shrine_launch as lm
        cfg = lm.LaunchConfig(method="custom", argv=[sys.executable])
        with self.assertRaises(lm.GameRunningError) as ctx:
            lm.launch(cfg, lambda: None, is_running=lambda: True, game_pids=lambda: [4242], popen=lambda *a, **k: None)
        self.assertEqual(ctx.exception.pids, [4242])
        self.assertIn("already running (PID 4242)", str(ctx.exception))
        self.assertIsInstance(ctx.exception, lib.ShrineError)


class ForgeReportTests(Base):
    """Complete Mod Forge reports on Linux: scrub, activity rate limit, last launch, bundle, upload, Tk + web wiring."""

    def setUp(self):
        super().setUp()
        import shrine_report
        self.rep = shrine_report
        self.settings = os.path.join(self.tmp, "cfg", "game-folder.txt")
        with lib._activity_lock:
            lib._activity_recent.clear()
            lib._activity_dropped[0] = 0

    def tearDown(self):
        self.rep.USER_OVERRIDE = self.rep.PC_OVERRIDE = self.rep.HOME_OVERRIDE = None
        self.rep.HTTP = self.rep._http
        self.rep.SLEEP = __import__("time").sleep
        lib._activity_clock = __import__("time").monotonic
        super().tearDown()

    def act(self):
        p = self.g("shrine-activity.log")
        return Path(p).read_text(encoding="utf-8") if os.path.isfile(p) else ""

    def test_scrub_whole_words_home_and_steam_ids(self):
        r = self.rep
        r.USER_OVERRIDE, r.PC_OVERRIDE, r.HOME_OVERRIDE = "aus", "steamdeck", "/home/aus"
        out = r.scrub("paused at /home/aus/.steam/x.log on steamdeck by aus, Z:\\home\\bob\\m.dll C:\\Users\\kai\\x id 76561198012345678")
        self.assertEqual(out, "paused at /home/<user>/.steam/x.log on <pc> by <user>, Z:\\home\\<user>\\m.dll C:\\Users\\<user>\\x id <steamid>")
        self.assertNotIn("abc123", r.drop_secrets("[Report]\nInstallId=abc123\nShareData=1"))
        self.assertIn("ShareData=1", r.drop_secrets("[Report]\nInstallId=abc123\nShareData=1"))

    def test_report_has_settings_of_all_our_modules_only(self):
        r = self.rep
        iid = b"0123456789abcdef0123456789abcdef"
        for d in ("Performance/EngineFix", "Performance/Streaming", "Mods/Tools/Reports", "Mods/Other"):
            os.makedirs(self.g(d), exist_ok=True)
        write(self.g("Performance/EngineFix/Nioh3EngineFix.ini"), b"[Patches]\n; a comment\nE1 = 1\n[Report]\n  InstallId = " + iid + b"\n")
        write(self.g("Performance/Streaming/Nioh3Streaming.ini"), b"\xef\xbb\xbf[Patches]\r\nRC = 2\r\n")
        write(self.g("Mods/Tools/Reports/Nioh3Reports.ini"), b"[Report]\nShareData = 1\nInstallId=" + iid + b"\nCrashBypass=byp-1\nReportBypass = byp-2\n")
        write(self.g("Mods/Other/Nioh3Other.ini"), b"[Theirs]\nSecret = 1\n")
        write(self.g("Nioh3Fix.ini"), b"[Theirs]\nSecret = 2\n")
        write(self.g("Nioh3EngineFix.log"), b"a log line\n")
        snap = r.build_snapshot(self.game)
        for want in ("Nioh3EngineFix.ini, active keys", "E1 = 1", "Nioh3Streaming.ini, active keys", "RC = 2", "Nioh3Reports.ini, active keys", "ShareData = 1"):
            self.assertIn(want, snap)
        for never in (iid.decode(), "byp-1", "byp-2", "a comment", "Secret", "Nioh3Other.ini", "Nioh3Fix.ini"):
            self.assertNotIn(never, snap)
        self.assertLess(snap.index("Nioh3EngineFix.ini, active"), snap.index("Nioh3Streaming.ini, active"))
        self.assertLess(snap.index("Nioh3Reports.ini, active"), snap.index("Nioh3EngineFix.log (last part)"))  # a cut report loses its end

    def test_scrub_account_named_like_the_placeholder(self):
        r = self.rep
        for name in ("User", "user", "Kaelenor"):
            r.USER_OVERRIDE, r.PC_OVERRIDE, r.HOME_OVERRIDE = name, "steamdeck", "/home/" + name
            once = r.scrub("/home/%s/x.log by %s on steamdeck, C:\\Users\\%s\\y" % (name, name.upper(), name))
            self.assertEqual(once, "/home/<user>/x.log by <user> on <pc>, C:\\Users\\<user>\\y")
            self.assertEqual(r.scrub(once), once)
        r.USER_OVERRIDE = "home"
        self.assertEqual(r.scrub("$HOME/x by home"), "$HOME/x by <user>")

    def test_activity_log_rate_limit_and_throttle_line(self):
        t = [1000.0]
        lib._activity_clock = lambda: t[0]
        for _ in range(5):
            lib.log_activity(self.game, "UI_CLICK", "main: Launch Nioh 3")
        for i in range(130):
            lib.log_activity(self.game, "MOD_TOGGLE", "mod%d -> ON" % i)
        t[0] += 61
        lib.log_activity(self.game, "UI_CLICK", "main: Launch Nioh 3")
        lines = self.act().splitlines()
        self.assertEqual(sum("[UI_CLICK]" in l for l in lines), 4)
        self.assertEqual(sum("[MOD_TOGGLE]" in l for l in lines), 117)
        dropped = sum(int(l.rsplit("] ", 1)[1].split()[0]) for l in lines if "[LOG_THROTTLED]" in l)
        self.assertEqual(dropped, 15)

    def _launch_fixture(self):
        import time as _t
        ef = os.path.join(self.game, "Performance", "EngineFix")
        os.makedirs(ef)
        write(self.g("Nioh3Engine.log"), b"10:00:00.000 [INF] Loader: Nioh3Engine loader, Core API v3\n10:00:00.100 [INF] Loader: done: 5 of 9 modules loaded (0 from manifests)\n")
        t0 = _t.time() - 2
        st = self.rep.begin_launch(self.settings, self.game, "Steam", False, ["Mods/Weather", "Performance/EngineFix"], t0)
        with open(self.g("Nioh3Engine.log"), "a", encoding="utf-8") as fh:
            fh.write("11:00:00.000 [INF] Loader: Nioh3Engine loader, Core API v3\n"
                     "11:00:00.010 [INF] Loader: plugins: 1 of 2 loaded\n"
                     "11:00:00.011 [WRN] Loader: plugins\\Bad.dll: nioh3_plugin_initialize false, unloaded (game 3.0.2.0)\n"
                     "11:00:00.020 [INF] Loader: EngineFix loaded (0)\n"
                     "11:00:00.030 [INF] Loader: ColorFilters loaded + init (7)\n"
                     "11:00:00.040 [ERR] Loader: Weather load failed, error 126\n"
                     "11:00:00.050 [INF] Loader: DpsMeter off ([Mods] DpsMeter=0)\n"
                     "11:00:00.060 [INF] Loader: done: 20 of 21 modules loaded (0 from manifests)\n")
        write(os.path.join(ef, "Nioh3EngineFix.log"), b"[11:00:00.001] Nioh3EngineFix 2.0.16 (built Dec 18 2026) - native port\n"
              b"[11:00:00.002] CBU: SynFlushCbvTables differ - not installed\n[11:00:00.003] PCM: installed\n")
        write(os.path.join(ef, "Nioh3EngineFix.skipped.txt"), b"pid=1234\nskipped, pattern not found: EngineFix P1E7 (unknown game build) ([Patches] P1E7)\n")
        write(self.g("Nioh3EngineFix-crash-20261218-120000.txt"), b"crash")
        write(self.g("Nioh3EngineFix-crash-20200101-000000.txt"), b"old")
        os.utime(self.g("Nioh3EngineFix-crash-20200101-000000.txt"), (t0 - 10800, t0 - 10800))
        return st, t0

    def test_last_launch_reads_loader_mod_logs_skips_and_crashes(self):
        st, t0 = self._launch_fixture()
        self.assertTrue(self.rep.evaluate(self.game, st, t0 + 5))
        self.assertEqual(st["status"], "waiting")
        self.rep.tick(self.settings, self.game, st, t0 + 30)
        self.assertEqual(st["status"], "done")
        self.assertEqual(st["summary"], "Last launch: 20/21 loaded (2 failed: plugins\\Bad.dll, Weather) · 2 features skipped (P1E7, CBU) · 1 crash")
        det = "\n".join(st["details"])
        self.assertIn("FAILED  Weather - load failed, error 126", det)
        self.assertIn("OFF     DpsMeter", det)
        self.assertIn("OK      ColorFilters", det)
        self.assertIn("Nioh3EngineFix 2.0.16 (built Dec 18 2026)", det)
        back = self.rep.load_state(self.settings)
        self.assertEqual(back["summary"], st["summary"])
        self.assertTrue(back["result_logged"])
        act = self.act()
        self.assertIn("[LAUNCH] Steam; enabled 2: Mods/Weather, Performance/EngineFix", act)
        self.assertIn("[LAUNCH_RESULT] Last launch: 20/21 loaded", act)
        self.assertIn("[LAUNCH_CRASH] Nioh3EngineFix-crash-20261218-120000.txt", act)
        self.assertNotIn("20200101", act)
        none = self.rep.begin_launch(self.settings, self.game, "Custom command", False, [], __import__("time").time() - 300)
        self.rep.evaluate(self.game, none)
        self.assertEqual(none["status"], "no-loader-log")
        self.assertIn("the mod loader did not write its log - mods did not load", none["summary"])

    def test_last_launch_shows_a_mod_loaded_without_its_requires(self):
        import time as _t
        write(self.g("Nioh3Engine.log"), b"")
        st = self.rep.begin_launch(self.settings, self.game, "Steam", False, ["Mods/StyleMeter"], _t.time() - 40)
        with open(self.g("Nioh3Engine.log"), "a", encoding="utf-8") as fh:
            fh.write("12:00:00.000 [INF] Loader: Nioh3Engine loader, Core API v3\n"
                     "12:00:00.010 [INF] Loader: Training off ([Mods] Training=0)\n"
                     "12:00:00.020 [INF] Loader: StyleMeter loaded + init (7)\n"
                     "12:00:00.030 [WRN] Loader: StyleMeter needs Training, which is off ([Mods] Training=0): StyleMeter does nothing "
                     "this launch. Turn on Training in Mod Forge and restart\n"
                     "12:00:00.040 [INF] Loader: done: 1 of 2 modules loaded (0 from manifests)\n")
        self.rep.evaluate(self.game, st)
        self.assertEqual(st["unmet"], ["StyleMeter needs Training"])
        self.assertIn("· StyleMeter needs Training (off) ·", st["summary"])
        self.assertIn("NEEDS   StyleMeter - needs Training, which is off ([Mods] Training=0) (it did nothing)", "\n".join(st["details"]))

    def _bundle_fixture(self):
        os.makedirs(self.g("Mods/Weather"))
        write(self.g("Mods/Weather/Weather.dll"), b"MZ-weather")
        write(self.g("Mods/Weather/Weather.yaml"), ("path: " + os.path.expanduser("~") + "/x\nrain: 1\n").encode())
        os.makedirs(self.g("archive"))
        write(self.g("archive/archive_00.bin"), b"\0" * 4096)
        write(self.g("Nioh3CrashDump.dmp"), b"\0" * 2048)
        os.makedirs(self.g("Performance/EngineFix"), exist_ok=True)
        write(self.g("Performance/EngineFix/Nioh3EngineFix.ini"), b"[Report]\nInstallId=0123456789abcdef0123456789abcdef\nShareData=1\n")
        write(self.g("Nioh3EngineFix.log"), b"started\n")
        write(self.g("Nioh3EngineFix-prev.log"), b"[10:30:00.000] STALL: #1 no game frame for 30 s\n")  # #292

    def test_bundle_tree_hashes_configs_logs_dumps(self):
        self._bundle_fixture()
        b = self.rep.build_bundle(self.game, self.settings, "report text", 3)
        z = zipfile.ZipFile(__import__("io").BytesIO(b["zip"]))
        names = set(z.namelist())
        tree = z.read("tree.tsv").decode()
        self.assertIn("Mods/Weather/Weather.dll\t10\t", tree.replace("\\", "/"))
        self.assertIn(hashlib.sha256(b"MZ-weather").hexdigest(), tree)
        self.assertRegex(tree.replace("\\", "/"), r"archive/archive_00\.bin\t4096\t[^\t]+\t\n")
        self.assertIn("Nioh3CrashDump.dmp\t2048", z.read("dumps.tsv").decode())
        self.assertFalse(any(n.endswith(".dmp") for n in names))
        self.assertIn("rain: 1", z.read("configs/Mods/Weather/Weather.yaml").decode())
        self.assertNotIn(os.path.expanduser("~"), z.read("configs/Mods/Weather/Weather.yaml").decode())
        ini = z.read("configs/Performance/EngineFix/Nioh3EngineFix.ini").decode()
        self.assertNotIn("0123456789abcdef0123456789abcdef", ini)
        self.assertIn("ShareData=1", ini)
        self.assertIn("logs/Nioh3EngineFix.log", names)
        self.assertIn("logs/Nioh3EngineFix-prev.log", names)  # #292: the previous session's log rides along
        self.assertIn("STALL: #1", z.read("logs/Nioh3EngineFix-prev.log").decode())
        self.assertIn("manifest.txt", names)
        self.assertTrue(b["preview"].startswith("Included: system + game build, 3 mods (versions), last launch"))
        self.assertLessEqual(len(b["zip"]), self.rep.MAX_ZIP)

    def test_bundle_whole_mod_logs_logs_tsv_and_index(self):
        """Every mod log (root, Mods/<mod>/, Performance/<mod>/, .old.log) ships whole; SUMMARY.md + REPORT_INDEX.json come first."""
        self._bundle_fixture()
        big = "".join("[12:00:%02d.000] [jumpscare][info][rush] tick %d\n" % (i % 60, i) for i in range(20000))
        os.makedirs(self.g("Mods/Jumpscare"), exist_ok=True)
        write(self.g("Mods/Jumpscare/Nioh3Jumpscare.log"), (big + "[12:01:00.000] [jumpscare][warn][rush] spawn failed\n").encode())
        write(self.g("Mods/Jumpscare/Nioh3Jumpscare.old.log"), b"[11:00:00.000] old session\n")
        os.makedirs(self.g("Performance/Streaming"), exist_ok=True)
        write(self.g("Performance/Streaming/Nioh3Streaming.log"), b"[12:00:00.000] FileLinger: open failed for slot 3\n")
        b = self.rep.build_bundle(self.game, self.settings, "report text", 3, "assets pop in")
        z = zipfile.ZipFile(__import__("io").BytesIO(b["zip"]))
        names = z.namelist()
        self.assertEqual(names[:2], ["SUMMARY.md", "REPORT_INDEX.json"])
        js = z.read("logs/Mods/Jumpscare/Nioh3Jumpscare.log").decode()
        self.assertEqual(len(js.encode()), os.path.getsize(self.g("Mods/Jumpscare/Nioh3Jumpscare.log")))  # whole, not a tail
        self.assertIn("logs/Mods/Jumpscare/Nioh3Jumpscare.old.log", names)
        self.assertIn("logs/Performance/Streaming/Nioh3Streaming.log", names)
        rows = {l.split("\t")[0]: l.split("\t") for l in z.read("logs.tsv").decode().splitlines()[1:]}
        r = rows["logs/Mods/Jumpscare/Nioh3Jumpscare.log"]
        self.assertEqual((r[1], r[3], r[4]), (str(len(js.encode())), str(len(js.encode())), "0"))
        self.assertRegex(r[2], r"^\d{4}-\d\d-\d\dT")
        idx = json.loads(z.read("REPORT_INDEX.json"))
        self.assertFalse(idx["trimmed"]["any"])
        self.assertEqual(idx["player_text"], "assets pop in")
        rush = next(x for x in idx["area_table"] if x["area"] == "rush")
        self.assertEqual(rush["warnings"], 1)
        self.assertIn("logs/Mods/Jumpscare/Nioh3Jumpscare.log:20001", idx["areas"]["rush"]["refs"])
        self.assertEqual(idx["areas"]["stream"]["refs"], ["logs/Performance/Streaming/Nioh3Streaming.log:1"])
        self.assertIn("## Counts by area", z.read("SUMMARY.md").decode())
        self.assertIn("(whole)", b["preview"])

    def test_bundle_cuts_only_over_the_limit_and_says_so(self):
        self._bundle_fixture()
        import random
        rnd = random.Random(7)
        noise = "".join("[12:00:00.000] x %016x\n" % rnd.getrandbits(64) for _ in range(150000))  # ~4 MB, barely compresses
        os.makedirs(self.g("Mods/Weather"), exist_ok=True)
        write(self.g("Mods/Weather/Nioh3Weather.log"), noise.encode())
        old = self.rep.MAX_ZIP
        self.rep.MAX_ZIP = 1024 * 1024
        try:
            b = self.rep.build_bundle(self.game, self.settings, "report text", 1)
        finally:
            self.rep.MAX_ZIP = old
        z = zipfile.ZipFile(__import__("io").BytesIO(b["zip"]))
        self.assertTrue(b.get("cut"))
        self.assertIn("cut to fit 10 MB", b["preview"])
        rows = {l.split("\t")[0]: l.split("\t") for l in z.read("logs.tsv").decode().splitlines()[1:]}
        self.assertGreater(int(rows["logs/Mods/Weather/Nioh3Weather.log"][4]), 0)
        idx = json.loads(z.read("REPORT_INDEX.json"))
        self.assertTrue(idx["trimmed"]["any"])
        self.assertIn("logs/Mods/Weather/Nioh3Weather.log", idx["trimmed"]["files"])
        self.assertIn("TRIMMED", z.read("SUMMARY.md").decode())
        self.assertLessEqual(len(b["zip"]), 1024 * 1024)

    def test_posted_text_starts_with_the_summary_and_index_is_private(self):
        r = self.rep
        r.USER_OVERRIDE, r.PC_OVERRIDE = "alice", "alicepc"
        self._bundle_fixture()
        write(self.g("Nioh3EngineFix.log"), b"[10:00:00.000] CRASHREPORT: wrote C:\\Users\\alice\\x.txt from alicepc\n")
        b = r.build_bundle(self.game, self.settings, "report text", 1)
        z = zipfile.ZipFile(__import__("io").BytesIO(b["zip"]))
        blob = z.read("REPORT_INDEX.json").decode() + z.read("SUMMARY.md").decode()
        self.assertNotIn("alice", blob.lower())
        posted = r.with_summary("report text", b["summary"])
        self.assertTrue(posted.startswith(r.SUMMARY_HEAD + "\n# Report summary"))
        self.assertTrue(posted.endswith("report text"))
        self.assertEqual(r.with_summary("x", ""), "x")

    def test_nothing_private_of_any_mod_is_in_a_report(self):
        """Reports are public: made-up private data in the files of another mod, sent to a made-up site."""
        self._bundle_fixture()
        for d in ("Mods/Tools/Reports", "Mods/Online"):
            os.makedirs(self.g(d))
        write(self.g("Mods/Tools/Reports/Nioh3Reports.ini"), b"[Report]\nShareData=1\nReportBypass=byp-77\nReportUrl=http://127.0.0.1:9/api/report\n")
        write(self.g("Mods/Online/Online.ini"), b"[Online]\nEnabled=1\nToken=tok-Zz91\nUserName=Kaelenor77\nPassword=hunter2x\nCharacterName=Onryoki Fan\n")
        write(self.g("Mods/Online/online.json"), b'{"webhook":"https://discord.com/api/webhooks/1234567890/WhK-secret_1","rain":1,"email":"made.up@mail.invalid"}')
        line = (b"[10:00:00.000] [online][err][net] failed: password=hunter2x by Kaelenor on PCOF1, made.up@mail.invalid, "
                b"https://discord.com/api/webhooks/1234567890/WhK-secret_1 76561198012345678 /home/kaelenor/x\n")
        write(self.g("Mods/Online/Online.log"), line)
        write(self.g("Nioh3EngineFix.log"), line)
        got = []

        def fake(req, timeout=60):
            got.append(req.data)
            return 202, json.dumps({"ok": True, "ref": "#1", "attach": {"url": "/api/report-attach", "token": "t", "max_bytes": 10485760, "part_bytes": 4000000}})
        r = self.rep
        r.HTTP = fake
        old = r.USER_OVERRIDE, r.PC_OVERRIDE, r.HOME_OVERRIDE
        r.USER_OVERRIDE, r.PC_OVERRIDE, r.HOME_OVERRIDE = "Kaelenor", "PCOF1", "/home/kaelenor"
        try:
            res = r.send(self.game, self.lib, "Bug", "it broke at /home/kaelenor/x, password=hunter2x", "made.up@mail.invalid", True, "test", "", self.settings)
        finally:
            r.USER_OVERRIDE, r.PC_OVERRIDE, r.HOME_OVERRIDE = old
        self.assertTrue(res["bundle_sent"], res)
        z = zipfile.ZipFile(__import__("io").BytesIO(b"".join(got[1:])))
        texts = {n: z.read(n).decode("utf-8", "replace") for n in z.namelist()}
        texts["report"] = got[0].decode()
        self.assertIn("Enabled=1", texts["configs/Mods/Online/Online.ini"])
        self.assertIn('"rain":1', texts["configs/Mods/Online/online.json"])
        self.assertIn("failed: ", texts["logs/Mods/Online/Online.log"])
        self.assertIn("[net] failed: ", texts["report"])
        for secret in ("tok-Zz91", "hunter2x", "kaelenor", "onryoki", "WhK-secret_1", "made.up@", "PCOF1", "76561198012345678", "byp-77"):
            self.assertEqual([n for n, t in texts.items() if secret.lower() in t.lower()], [], secret)

    def test_send_uploads_bundle_in_parts_and_keeps_local_copy_on_old_site(self):
        self._bundle_fixture()
        os.makedirs(self.g("Mods/Tools/Reports"))
        write(self.g("Mods/Tools/Reports/Nioh3Reports.ini"), b"[Report]\nShareData=1\nReportUrl=http://127.0.0.1:9/api/report\n")
        got = []

        def fake(req, timeout=60):
            got.append((req.full_url, dict(req.header_items()), req.data))
            if req.full_url.endswith("/api/report"):
                return 202, json.dumps({"ok": True, "ref": "#901", "attach": {"url": "/api/report-attach", "token": "#901.1.abc",
                                                                             "max_bytes": 10485760, "part_bytes": 65536}})
            return 200, '{"ok":true}'
        self.rep.HTTP = fake
        lib.log_activity(self.game, "IMPORT_REJECT", "bad.zip - Drop the mod from outside the game folder.")
        res = self.rep.send(self.game, self.lib, "Something else", "game froze", "", True, "Report a problem window (footer Report issue button)",
                            "Included: test preview", self.settings)
        self.assertTrue(res["ok"])
        self.assertTrue(res["bundle_sent"], res)
        self.assertTrue(res["status"].startswith("Sent. Thank you! Reference #901 (+ logs bundle "))
        body = json.loads(got[0][2].decode())
        self.assertEqual(body["via"], "modforge-linux")
        self.assertEqual(set(body), {"kind", "id", "ver", "via", "t", "player_text", "snapshot", "event_count", "events", "input_count", "input"})
        snap = body["snapshot"]
        for want in ("Source: Mod Forge Linux - Report a problem window (footer Report issue button)", "Game build: Nioh3.exe",
                     "-- included (what the player saw before sending) --\nIncluded: test preview", "-- last launch --",
                     "-- clash / loader state --", "-- last import attempts (UTC) --", "[IMPORT_REJECT] bad.zip",
                     "[REPORT_SEND_START] Report a problem window (footer Report issue button)", "-- installed mods --"):
            self.assertIn(want, snap)
        parts = got[1:]
        self.assertGreaterEqual(len(parts), 1)
        joined = b"".join(p[2] for p in parts)
        self.assertEqual(len(joined), res["bundle_bytes"])
        self.assertTrue(joined.startswith(b"PK"))
        for url, hdr, data in parts:
            self.assertTrue(url.endswith("/api/report-attach"))
            h = {k.lower(): v for k, v in hdr.items()}
            self.assertEqual(h["x-attach-token"], "#901.1.abc")
            self.assertEqual(h["x-attach-sha256"], hashlib.sha256(joined).hexdigest())
            self.assertTrue(h["x-attach-part"].endswith("/" + str(len(parts))))
            self.assertLessEqual(len(data), 65536)
        # an old site (no "attach" in the reply): the zip stays beside the local report copy
        got.clear()
        self.rep.HTTP = lambda req, timeout=60: (got.append(req.full_url), (202, '{"ok":true,"ref":"#902"}'))[1]
        old = self.rep.send(self.game, self.lib, "Something else", "again", "", True, "Report a problem window (x)", None, self.settings)
        self.assertIn("logs bundle saved locally", old["status"])
        self.assertTrue(os.path.isfile(os.path.join(self.game, old["bundle_copy"])))
        self.assertEqual(len(got), 1)
        no = self.rep.send(self.game, self.lib, "Something else", "x", "", False)
        self.assertTrue(no["status"].startswith("Not sent: tick"))

    def test_network_failure_reasons(self):
        import socket
        import ssl
        import http.client
        import urllib.error
        d = self.rep.describe_failure
        cases = [
            (urllib.error.URLError(socket.gaierror(-2, "Name or service not known")), "dns", "DNS lookup failed (no internet, or DNS blocked)", False),
            (urllib.error.URLError(ConnectionRefusedError(__import__("errno").ECONNREFUSED, "Connection refused")), "refused", "connection refused (a firewall or proxy blocked it?)", False),
            (urllib.error.URLError(socket.timeout("timed out")), "timeout", "timed out (slow or unstable connection?)", True),
            (TimeoutError("The read operation timed out"), "timeout", "timed out (slow or unstable connection?)", True),
            (urllib.error.URLError(ssl.SSLCertVerificationError(1, "[SSL: CERTIFICATE_VERIFY_FAILED] certificate verify failed")), "cert",
             "the site's certificate was not trusted (proxy HTTPS scanning, missing CA certificates, or a wrong clock?)", False),
            (urllib.error.URLError(ssl.SSLError(1, "[SSL: INVALID_SESSION_ID] invalid session id")), "tls", "secure connection failed (proxy HTTPS scanning?)", False),
            (ConnectionResetError(104, "Connection reset by peer"), "reset", "connection was reset (network, firewall or proxy?)", True),
            (http.client.RemoteDisconnected("Remote end closed connection without response"), "dropped", "connection dropped (network, firewall or proxy?)", True),
            (urllib.error.URLError(OSError("Tunnel connection failed: 403 Forbidden")), "proxy",
             "the proxy server refused the connection (check proxy settings / HTTPS_PROXY)", False),
            (http.client.BadStatusLine("garbage"), "badreply", "the reply was not a valid web reply (a proxy in the way?)", False),
            (urllib.error.URLError(OSError(__import__("errno").ENETUNREACH, "Network is unreachable")), "noroute", "no route to the site (no internet?)", False),
            (AttributeError("'NoneType' object has no attribute 'x'"), "bug", "unexpected error (AttributeError: 'NoneType' object has no attribute 'x')", False),
        ]
        for exc, kind, reason, transient in cases:
            k, r, t, det = d(exc)
            self.assertEqual((k, r, t), (kind, reason, transient), det)
            self.assertTrue(det)
        self.assertRegex(d(cases[1][0])[3], r"ConnectionRefusedError\((WSA)?ECONNREFUSED\): ")

    def test_no_test_can_reach_the_real_report_site(self):
        with mock.patch("urllib.request.urlopen", side_effect=AssertionError("a request left the sender")):
            for url in (self.rep.DEFAULT_BASE + "/api/report", "http://127.0.0.1.example.com/", "http:///x"):
                r = self.rep._http(urllib.request.Request(url, data=b"x"), 5)
                self.assertEqual((r[0], r[2][1]), (-1, "a test run may only reach this PC"), url)
            # no settings at all, so the default address: nothing leaves, and the player text says why
            out = self.rep.send(self.game, self.lib, "Something else", "offline", "", True, "x", None, self.settings)
            self.assertFalse(out["ok"])
            self.assertIn("a test run may only reach this PC", out["status"])

    def test_report_settings_come_from_the_reports_tool_only(self):
        iid = b"0123456789abcdef0123456789abcdef"
        old = b"[Report]\nReportUrl=http://127.0.0.1:1/old\nInstallId=" + iid + b"\n"
        write(self.g("Nioh3EngineFix.ini"), old)   # up to 2.0.27 they were here
        cfg = self.rep.read_config(self.game)
        self.assertEqual((cfg["url"], cfg["install_id"]), (self.rep.DEFAULT_BASE + "/api/report", None))
        os.makedirs(self.g("Mods/Tools/Reports"))
        write(self.g("Mods/Tools/Reports/Nioh3Reports.ini"), old)
        cfg = self.rep.read_config(self.game)
        self.assertEqual((cfg["url"], cfg["install_id"]), ("http://127.0.0.1:1/old", iid.decode()))

    def test_send_says_why_and_retries_once(self):
        # a real refused connection on a closed local port
        os.makedirs(self.g("Mods/Tools/Reports"))
        s = socket.socket()
        s.bind(("127.0.0.1", 0))
        port = s.getsockname()[1]
        s.close()
        write(self.g("Mods/Tools/Reports/Nioh3Reports.ini"), ("[Report]\nShareData=1\nReportUrl=http://127.0.0.1:%d/api/report\n" % port).encode())
        off = self.rep.send(self.game, self.lib, "Something else", "offline", "", True, "Report a problem window (x)", None, self.settings)
        self.assertTrue(off["status"].startswith("Not sent: couldn't reach the report site: connection refused (a firewall or proxy blocked it?). Saved a copy: "), off["status"])
        self.assertIn("ConnectionRefusedError", off["net_detail"])
        self.assertIn(" net=", self.act())
        # dropped once -> waits, retries, sends
        slept, calls = [], []
        self.rep.SLEEP = slept.append
        drop = (-1, "", ("dropped", "connection dropped (network, firewall or proxy?)", True, "RemoteDisconnected: x"))

        def flaky(req, timeout=60, context=None):
            calls.append(req.full_url)
            return drop if len(calls) == 1 else (202, '{"ok":true,"ref":"#904"}')
        self.rep.HTTP = flaky
        ok = self.rep.send(self.game, self.lib, "Something else", "retry", "", True, "Report a problem window (x)", None, self.settings)
        self.assertTrue(ok["ok"], ok)
        self.assertEqual(slept, [2.0])
        self.assertEqual(len(calls), 2)
        # dropped twice -> gives up after one retry
        calls.clear()
        slept.clear()
        self.rep.HTTP = lambda req, timeout=60, context=None: (calls.append(1), drop)[1]
        bad = self.rep.send(self.game, self.lib, "Something else", "retry", "", True, "Report a problem window (x)", None, self.settings)
        self.assertTrue(bad["status"].startswith("Not sent: couldn't reach the report site: connection dropped (network, firewall or proxy?). "), bad["status"])
        self.assertEqual(len(calls), 2)
        self.assertIn("; retried after dropped", bad["net_detail"])
        # TLS failure -> retried at once with TLS 1.2 only; refused -> no retry
        ctxs = []
        tlsfail = (-1, "", ("tls", "secure connection failed (proxy HTTPS scanning?)", False, "SSLError: x"))
        self.rep.HTTP = lambda req, timeout=60, context=None: (ctxs.append(context), tlsfail)[1]
        slept.clear()
        t = self.rep.send(self.game, self.lib, "Something else", "tls", "", True, "Report a problem window (x)", None, self.settings)
        self.assertEqual(len(ctxs), 2)
        self.assertIsNone(ctxs[0])
        self.assertEqual(ctxs[1].maximum_version, __import__("ssl").TLSVersion.TLSv1_2)
        self.assertEqual(slept, [])
        self.assertIn("secure connection failed", t["status"])

    def test_toggle_survives_a_briefly_held_file_and_undoes_a_stuck_one(self):
        mod = next(m for m in self.lib.read() if m.name == "Nioh3EngineFix.asi")
        src = os.path.join(self.game, mod.name)
        parked = src + lib.PARKED
        real, tries = os.unlink, []

        def held(times):
            def unlink(p, *a, **k):
                if os.path.normcase(str(p)) == os.path.normcase(src) and len(tries) < times:
                    tries.append(1)
                    raise PermissionError(13, "in use")
                return real(p, *a, **k)
            return unlink
        with mock.patch.object(lib.time, "sleep"):
            with mock.patch.object(lib.os, "unlink", held(99)):  # never released: nothing changes, no second name left
                with self.assertRaisesRegex(lib.ShrineError, "in use"):
                    self.lib.toggle(mod)
            self.assertTrue(os.path.isfile(src) and not os.path.lexists(parked))
            tries.clear()
            with mock.patch.object(lib.os, "unlink", held(2)):  # released on the third try
                self.assertFalse(self.lib.toggle(mod))
        self.assertTrue(os.path.isfile(parked) and not os.path.lexists(src))

    def test_report_tip_text_is_the_one_of_the_windows_app(self):
        src = (Path(__file__).resolve().parents[2] / "forge-core" / "ViewReport.cs").read_text(encoding="utf-8")
        for line in self.rep.tip_text("X").split("\n\n"):
            self.assertIn('"' + line.replace("X", '" + where + "', 1) + '"' if line.startswith("1. Go to X") else '"' + line + '"', src)
        core = (Path(__file__).resolve().parents[2] / "forge-core" / "ReportSender.cs").read_text(encoding="utf-8")
        self.assertIn(", ".join('"' + c + '"' for c in self.rep.CATEGORIES), core)
        for kind in ("Bug", "Performance / FPS", "Feature idea"):
            self.assertIn(kind, self.rep.CATEGORIES)
            self.assertIn(kind, self.rep.tip_text("X"))

    def test_tk_report_tip_once_and_from_the_report_window(self):
        try:
            import tkinter as tk
            root = tk.Tk()
        except Exception as e:  # noqa: BLE001
            self.skipTest("tkinter/display unavailable: " + str(e))
        root.withdraw()
        import shrine_prefs
        import shrine_tk
        try:
            def app(game):
                a = shrine_tk.ShrineApp(tk.Toplevel(root), settings=self.settings, initial_root=game, discover=False, launcher=lambda: None)
                a.tip_window = None
                a.report_tip_at_start()
                return a
            self.assertIsNone(app(None).tip_window)  # no game folder yet
            first = app(self.game)
            self.assertIn("The sooner, the better", first.tip_window["text"])
            self.assertFalse(shrine_prefs.report_tip_shown(self.settings))
            shrine_prefs.set_auto_fix_loader(self.settings, False)
            first.tip_window["close"]()
            self.assertTrue(shrine_prefs.report_tip_shown(self.settings))
            self.assertFalse(shrine_prefs.auto_fix_loader(self.settings))  # the other choices stay
            again = app(self.game)
            self.assertIsNone(again.tip_window)
            again.open_report()
            again.report_tip(again.report_window["top"])
            again.tip_window["close"]()
            self.assertTrue(again.report_window["top"].winfo_exists())
        finally:
            root.destroy()

    def test_tk_report_window_launch_line_and_logging(self):
        try:
            import tkinter as tk
            root = tk.Tk()
        except Exception as e:  # noqa: BLE001
            self.skipTest("tkinter/display unavailable: " + str(e))
        root.withdraw()
        import shrine_tk
        try:
            app = shrine_tk.ShrineApp(root, settings=self.settings, initial_root=self.game, discover=False, launcher=lambda: "Launch requested.")
            app.report_btn.invoke()
            self.assertIn("[REPORT_OPEN] Report a problem window (footer Report issue button)", self.act())
            self.assertIn("[UI_CLICK] main: Report issue", self.act())
            app.report_window["top"].destroy()
            mod = next(m for m in app.library.read() if m.name == "Nioh3EngineFix.asi")
            app.toggle(mod)
            self.assertIn("[MOD_TOGGLE] Nioh3EngineFix.asi -> OFF", self.act())
            app.launch_btn.invoke()
            self.assertIn("[LAUNCH] Steam; enabled", self.act())
            self.assertIn("waiting for the mod loader", app.launch_text.cget("text"))
            self.assertIn("Launched", app.launch_details_text())
            p = self.src("Thing.asi", b"X")
            app.import_paths([p])
            act = self.act()
            self.assertIn("[DROP] 1 item(s): Thing.asi", act)
            self.assertIn("[IMPORT_RESULT] ok=1 errors=0", act)
        finally:
            root.destroy()

    def test_web_report_preview_last_launch_and_send(self):
        import threading
        import urllib.request
        import shrine_web
        state = shrine_web.ForgeState(self.settings, initial_root=self.game, discover=False)
        srv, tok = shrine_web.create_server(state, port=0)
        th = threading.Thread(target=srv.serve_forever, daemon=True)
        th.start()
        base = "http://127.0.0.1:%d" % srv.server_address[1]

        def post(path, payload):
            req = urllib.request.Request(base + path, data=json.dumps(payload).encode(), method="POST",
                                         headers={"X-Forge-Token": tok, "Content-Type": "application/json"})
            return json.loads(urllib.request.urlopen(req, timeout=30).read().decode())
        try:
            with mock.patch("shrine_web.steam_launch", lambda: None), mock.patch("shrine_web.settings_mod.is_game_running", lambda: False):
                post("/api/launch", {})
            st = post("/api/last_launch", {})
            self.assertIn("Launched", st["details"])
            self.assertIn("waiting for the mod loader", st["state"]["last_launch"])
            self.assertTrue(post("/api/last_launch", {})["state"]["report_tip"])
            self.assertFalse(post("/api/report_tip_seen", {})["state"]["report_tip"])
            o = post("/api/report_open", {"button": "footer Report issue button"})
            self.assertTrue(o["preview"].startswith("Included: system + game build"))
            self.assertIn("Something else", o["categories"])
            self.rep.HTTP = lambda req, timeout=60: (202, '{"ok":true,"ref":"#903"}')
            r = post("/api/report", {"button": "footer Report issue button", "category": "Something else", "text": "web report", "share": True})
            self.assertTrue(r["report_ok"])
            self.assertIn("Reference #903", r["report_status"])
            act = self.act()
            for want in ("[LAUNCH] Steam", "[REPORT_OPEN] Report a problem window (footer Report issue button)", "[REPORT_SEND] http=202 ref=#903"):
                self.assertIn(want, act)
        finally:
            srv.shutdown()
            srv.server_close()



class ModCombosTests(Base):
    """Mod combos: Combo=Partner|text in manifest.ini (or lib.BUILTIN_COMBOS), shown on both mods' rows: lit when the other mod
    is installed and on, dim "(turn on X)" when off, hidden when not installed. Same rule as n3combo_calc.h and ModDeps.cs."""

    def setUp(self):
        super().setUp()
        write(self.g("Nioh3Engine.asi"), b"ENGINE-HOST")

        def mod(grp, key, dll=None, manifest=None):
            os.makedirs(self.g(f"{grp}/{key}"), exist_ok=True)
            write(self.g(f"{grp}/{key}/{dll or 'Nioh3' + key + '.dll'}"), b"DLL-" + key.encode())
            if manifest:
                write(self.g(f"{grp}/{key}/manifest.ini"), manifest.encode())
        self.mod = mod
        mod("Performance", "EngineFix")
        mod("Mods", "Training")
        mod("Mods", "OneDuel", manifest="[Mod]\r\nName=OneDuel\r\nDisplayName=One Duel\r\nDll=Nioh3OneDuel.dll\r\n"
                                           "Combo=Training|made up\r\n")
        mod("Mods", "StyleMeter", manifest="[Mod]\r\nName=StyleMeter\r\nDisplayName=Style Meter\r\nDll=Nioh3StyleMeter.dll\r\n"
                                           "Combo=OneDuel|a made-up line about ranks\r\n"
                                           "Combo=BossRush|final style score and rank on the Boss Rush clear card\r\nCombo=Bad name|dropped\r\n")
        mod("Mods", "BossRush", manifest="[Mod]\r\nName=BossRush\r\nDisplayName=Boss Rush\r\nDll=Nioh3BossRush.dll\r\n")
        mod("Mods", "CamKi", dll="Nioh3CamKiProbe.dll", manifest="[Mod]\r\nName=CamKi\r\nDisplayName=Camera Customization\r\n"
                                                              "Dll=Nioh3CamKiProbe.dll\r\nCombo=SoulCores|a made-up line about the camera\r\n")
        mod("Mods", "SoulCores")
        mod("Mods", "Lonely", dll="Lonely.dll", manifest="[Mod]\r\nName=Lonely\r\nDll=Lonely.dll\r\nCombo=NotInstalled|never shown\r\n")
        write(self.g("Nioh3Engine.ini"), b"[Mods]\r\nTraining=0\r\n")

    def lines(self, key):
        mods = self.lib.read()
        return lib.combo_lines(next(x for x in mods if x.module_key == key), mods)

    def test_rule_and_text(self):
        self.assertEqual(lib.combo_state(False, True), lib.COMBO_HIDDEN)
        self.assertEqual(lib.combo_state(True, False), lib.COMBO_DIM)
        self.assertEqual(lib.combo_state(True, True), lib.COMBO_LIT)
        self.assertEqual(lib.combo_text("Boss Rematch", "x", lib.COMBO_LIT), "With Boss Rematch: x")
        self.assertEqual(lib.combo_text("Boss Rematch", "x", lib.COMBO_DIM), "With Boss Rematch: x (turn on Boss Rematch)")
        self.assertEqual(lib.combo_text("Boss Rematch", "x", lib.COMBO_HIDDEN), "")

    def test_parse(self):
        self.assertEqual(lib.parse_combo("StyleMeter", " BossRush | style rank "), ("StyleMeter", "BossRush", "style rank"))
        for bad in ("B", "|x", "Bad name|x", "B|", "a|self", "B|x|y", "B|caf\u00e9", "B|" + "x" * 65):
            self.assertIsNone(lib.parse_combo("A", bad), bad)
        self.assertIsNotNone(lib.parse_combo("A", "B|" + "x" * 64))
        self.assertEqual(lib.BUILTIN_COMBOS, [])
        self.assertEqual(lib.combos_for("BossRush", False, []), [])
        self.assertEqual(lib.combos_for("BossRush", True, []), [])  # a manifest is the truth
        self.assertEqual(len(lib.combos_for("A", True, [("A", "B", str(i)) for i in range(6)])), 4)

    def test_rows_lit_dim_hidden(self):
        sm = self.lines("StyleMeter")
        self.assertEqual([c["line"] for c in sm], ["With One Duel: a made-up line about ranks",
                                                   "With Boss Rush: final style score and rank on the Boss Rush clear card"])
        self.assertTrue(all(c["lit"] for c in sm))
        br = self.lines("OneDuel")
        self.assertEqual(sorted(c["other"] for c in br), ["StyleMeter", "Training"])
        self.assertEqual([c["line"] for c in self.lines("SoulCores")], ["With Camera Customization: a made-up line about the camera"])
        self.assertEqual([c["line"] for c in self.lines("CamKi")], ["With Soul Cores: a made-up line about the camera"])
        self.assertEqual([c["line"] for c in self.lines("BossRush")],
                         ["With Style Meter: final style score and rank on the Boss Rush clear card"])
        self.assertEqual([c["other"] for c in self.lines("Training")], ["OneDuel"])
        self.lib.toggle(next(x for x in self.lib.read() if x.module_key == "CamKi"))  # off: Soul Cores' camera line dims
        cam = next(c for c in self.lines("SoulCores") if c["other"] == "CamKi")
        self.assertEqual(cam["line"], "With Camera Customization: a made-up line about the camera (turn on Camera Customization)")
        self.assertEqual(self.lines("Lonely"), [])
        # off: dim; not installed: hidden
        self.lib.toggle(next(x for x in self.lib.read() if x.module_key == "OneDuel"))
        self.assertEqual([c["state"] for c in self.lines("StyleMeter")], [lib.COMBO_DIM, lib.COMBO_LIT])  # Boss Rush still on
        shutil.rmtree(self.g("Mods/OneDuel"))
        self.assertEqual([c["other"] for c in self.lines("StyleMeter")], ["BossRush"])
        shutil.rmtree(self.g("Mods/BossRush"))
        self.assertEqual(self.lines("StyleMeter"), [])
        self.assertEqual(len(self.lines("CamKi")), 1)  # its partner is Soul Cores, still installed
        shutil.rmtree(self.g("Mods/SoulCores"))
        self.assertEqual(self.lines("CamKi"), [])

    def test_unknown_manifest_keys_are_ignored_and_logged(self):
        # forward compatible: a key / block from a newer release is skipped and logged once; the mod and its combos stay
        write(self.g("Mods/StyleMeter/manifest.ini"),
              b"[Mod]\r\nName=StyleMeter\r\nDisplayName=Style Meter\r\nDll=Nioh3StyleMeter.dll\r\nFutureKey=1\r\n"
              b"Combo=BossRush|a made-up line about ranks\r\n[Row]\r\nType=toggle\r\nLabel=L\r\nSection=S\r\nKey=K\r\n"
              b"Default=1\r\nGlow=2\r\n[Future]\r\nX=1\r\n[Hotkey]\r\nKind=pad\r\nLabel=H\r\nPad=Back\r\nHold=1\r\n")
        info = lib.Library._read_manifest_info(self.g("Mods/StyleMeter"))
        self.assertEqual(info["ignored"], ["line 5: unknown [Mod] key FutureKey", "line 13: unknown [Row] key Glow", "line 14: unknown block [Future]",
                                           "line 20: unknown [Hotkey] key Hold"])
        sm = next(x for x in self.lib.read() if x.module_key == "StyleMeter")
        self.assertEqual(sm.display_name, "Style Meter")
        self.assertEqual(len(sm.combos), 1)
        self.lib.read()
        with open(self.g(lib.ACTIVITY_LOG), encoding="utf-8") as f:
            log = f.read()
        self.assertEqual(log.count("MANIFEST_KEY_IGNORED"), 4)  # once per line, not on every read
        self.assertIn("Mods/StyleMeter/manifest.ini: line 5: unknown [Mod] key FutureKey (not known to this Mod Forge version)", log)

    def test_shipped_manifests(self):
        # the real manifests: Style Meter names Boss Rush + Soul Cores, Camera Customization names Soul Cores
        here = os.path.dirname(os.path.abspath(__file__))
        root = os.path.abspath(os.path.join(here, "..", "..", ".."))
        found = {}
        for folder in ("stylemeter", "Nioh3CamKiProbe", "dpsmeter", "jumpscare"):
            info = lib.Library._read_manifest_info(os.path.join(root, "mod", folder))
            self.assertTrue(info["exists"], folder)
            found[info["name"]] = [lib.parse_combo(info["name"], v) for v in info["combos"]]
        self.assertEqual([c[1] for c in found["StyleMeter"]], ["BossRush", "SoulCores"])
        self.assertEqual([c[1] for c in found["CamKi"]], ["SoulCores"])
        self.assertEqual(found["DpsMeter"], [])
        self.assertEqual(found["Jumpscare"], [])
        self.assertTrue(all(c is not None for v in found.values() for c in v))


class DroppedInModTests(Base):
    """A made-up mod folder with a manifest is a full mod in Mod Forge, and no source file names it (Selftest.cs has the same checks)."""

    def setUp(self):
        super().setUp()
        self.addCleanup(mod_catalog.set_installed, [])
        write(self.g("Nioh3Engine.asi"), b"ENGINE-HOST")
        write(self.g("Nioh3Engine.ini"), b"[Mods]\r\n")
        self.drop("Mods/DropMod", b"[Mod]\r\nName=DropMod\r\nDll=DropMod.dll\r\nDisplayName=Dropped Mod\r\nDescription=Made up\r\n"
                  b"Pack=Engine Fix Side Mods\r\nSubPack=HUD & Meters\r\nOrder=145\r\nLiveToggle=1\r\nDefaultOn=0\r\nReportArea=meters\r\n"
                  b"IniPollMs=500\r\nProfileGroup=gameplay\r\n[Row]\r\nType=toggle\r\nLabel=Glow\r\nSection=Drop\r\nKey=Glow\r\nDefault=1\r\n")
        self.drop("Performance/DropPerf", b"[Mod]\r\nName=DropPerf\r\nDll=DropPerf.dll\r\nPack=Nioh 3 Engine Fix\r\nReportArea=fps\r\n"
                  b"[Row]\r\nType=toggle\r\nLabel=Fast\r\nSection=Drop\r\nKey=Fast\r\nDefault=1\r\n")

    def drop(self, folder, manifest):
        os.makedirs(self.g(folder), exist_ok=True)
        write(self.g(f"{folder}/{os.path.basename(folder)}.dll"), b"DLL")
        if manifest is not None:
            write(self.g(folder + "/manifest.ini"), manifest)

    def m(self, key):
        return next(x for x in self.lib.read() if x.module_key == key)

    def test_card(self):
        d, p = self.m("DropMod"), self.m("DropPerf")
        self.assertEqual((d.display_name, d.description, d.pack_name, d.sub_pack_id), ("Dropped Mod", "Made up", "Engine Fix Side Mods", "subpack:hud"))
        self.assertEqual((p.pack_name, p.enabled), ("Nioh 3 Engine Fix", True))
        with open(self.g(lib.ACTIVITY_LOG), encoding="utf-8") if os.path.isfile(self.g(lib.ACTIVITY_LOG)) else io.StringIO() as f:
            self.assertNotIn("MANIFEST_KEY_IGNORED", f.read())

    def test_a_heading_nobody_knows(self):
        def deck(more):
            self.drop("Mods/DropDeck", b"[Mod]\r\nName=DropDeck\r\nDll=DropDeck.dll\r\nPack=Engine Fix Side Mods\r\nCategory=Card Games\r\n" + more)
            m = self.m("DropDeck")
            return m.sub_pack_name, m.sub_pack_id
        self.assertEqual(deck(b""), ("Card Games", "subpack:card-games"))
        self.assertEqual(deck(b"OldGroups=Card Games>Decks\r\n"), ("Decks", "subpack:decks"))  # a manifest renames it
        self.assertEqual(self.m("DropMod").sub_pack_name, "Overlays")  # the names Mod Forge brings along stay

    def test_default_on(self):
        self.assertFalse(self.m("DropMod").enabled)  # no [Mods] key yet
        self.lib.toggle_pack([x for x in self.lib.read() if x.sub_pack_id == "subpack:hud"], True)
        self.assertFalse(self.m("DropMod").enabled)  # a pack switch never turns it on
        self.lib.toggle(self.m("DropMod"))
        self.assertTrue(self.m("DropMod").enabled)
        self.lib.toggle_pack([x for x in self.lib.read() if x.sub_pack_id == "subpack:hud"], False)
        self.assertFalse(self.m("DropMod").enabled)

    def test_settings_rows(self):
        rows = {it.id: it for c in smod.SettingsStore(self.game).categories for it in c.items}
        self.assertEqual(rows["Manifest:DropMod:Drop.Glow"].apply_note, "Applies live (~0.5 s)")
        self.assertEqual(rows["Manifest:DropPerf:Drop.Fast"].apply_note, "Applies on next launch")
        self.assertEqual(Path(rows["Manifest:DropPerf:Drop.Fast"].ini_path), Path(self.g("Performance/DropPerf/DropPerf.ini")))

    def test_settings_of_a_combo(self):
        self.drop("Mods/DropDuo", b"[Mod]\r\nName=DropDuo\r\nDll=DropDuo.dll\r\nDisplayName=Dropped Duo\r\nIniPollMs=500\r\nCombo=DropMod|both\r\nCombo=NotHere|x\r\n"
                  b"[Row]\r\nType=toggle\r\nLabel=Both glow\r\nSection=Duo\r\nKey=Glow\r\nDefault=0\r\nForCombo=DropMod\r\n"
                  b"[Row]\r\nType=slider\r\nLabel=Points\r\nSection=Duo\r\nKey=Points\r\nDefault=40\r\nMin=0\r\nMax=200\r\nForCombo=NotHere\r\n")
        ini = self.g("Mods/DropDuo/DropDuo.ini")
        write(ini, b"[Duo]\r\nGlow=1\r\nPoints=55\r\nPlain=1\r\n")

        def pages():
            store = smod.SettingsStore(self.game)
            return store, {c.id: [(i.label, i.value) for i in c.items] for c in store.categories if any(i.ini_path == ini for i in c.items) or c.id == "Manifest:ModCombos"}
        self.assertNotIn("Glow", str(pages()[1]))  # Mod Combos is not here: on no page
        self.drop("Mods/ModCombos", b"[Mod]\r\nName=ModCombos\r\nDll=ModCombos.dll\r\nDisplayName=Mod Combos\r\n[Row]\r\nType=toggle\r\nLabel=All combos\r\nSection=Combos\r\nKey=All\r\nDefault=1\r\n")
        store, by = pages()
        self.assertEqual(by["Manifest:ModCombos"], [("All combos", "1"), ("Dropped Duo + Dropped Mod: Both glow", "1"), ("Dropped Duo + Not Here: Points", "55")])
        self.assertNotIn("Manifest:DropDuo", by)
        row = next(i for c in store.categories for i in c.items if i.key == "Points" and i.source == "DropDuo")
        store.set_value(row, "60")
        self.assertEqual((smod.read_ini(ini)["duo"]["points"], row.apply_note), ("60", "Applies live (~0.5 s)"))  # in the ini of the mod that has the row

    def test_report_area(self):
        import area_rules
        self.assertIsNone(area_rules.mod_area("dropmod"))  # not known before Mod Forge reads the folder
        self.lib.read()
        self.assertEqual((area_rules.mod_area("dropmod"), area_rules.mod_area("dropperf")), ("meters", "fps"))
        self.assertIn("Mods.DropMod", area_rules.settings_for("meters"))
        shutil.rmtree(self.g("Mods/DropMod"))
        self.lib.read()
        self.assertIsNone(area_rules.mod_area("dropmod"))

    def test_our_mod_without_a_readable_manifest(self):
        # missing or from an older release: the card and the off-by-default rule stay as we shipped them
        for manifest in (None, b"[Mod]\r\nName=Jumpscare\r\nDll=Nioh3Jumpscare.dll\r\n"):
            self.drop("Mods/Jumpscare", manifest)
            write(self.g("Mods/Jumpscare/Nioh3Jumpscare.dll"), b"DLL")
            j = self.m("Jumpscare")
            self.assertEqual((j.display_name, j.enabled, j.opt_in, j.sub_pack_id), ("Jumpscare", False, True, "subpack:combat"))


class ShaderFilesModGone(Base):
    """The Shader Optimizer's DLL is deleted, not turned off: Mod Forge puts the game's shader files back (Selftest.cs: the same)."""
    NAME = "0x29ee0902.file"

    def setUp(self):
        super().setUp()
        write(self.g("Nioh3Engine.asi"), b"ENGINE-HOST")
        os.makedirs(self.g("Performance/FpsShaders"))
        write(self.g("Performance/FpsShaders/Nioh3FpsShaders.dll"), b"DLL")
        os.makedirs(self.g("shader_dx12"))
        os.makedirs(self.g("Nioh3Mod_shader_dx12/original"))
        write(self.g("shader_dx12/" + self.NAME), b"ours")
        write(self.g("Nioh3Mod_shader_dx12/original/" + self.NAME), b"game")
        table = " ".join([self.NAME, hashlib.sha256(b"game").hexdigest(), hashlib.sha256(b"ours").hexdigest()])
        write(self.g("Nioh3Mod_shader_dx12/shaders.txt"), b"# table\r\n" + table.encode() + b"\r\n")

    def now(self):
        return Path(self.g("shader_dx12/" + self.NAME)).read_bytes()

    def test_installed_mod_is_left_to_do_it_itself(self):
        self.assertEqual((lib.put_back_shader_files(self.game), self.now()), (0, b"ours"))

    def test_delete_in_mod_forge(self):
        self.lib.delete(next(x for x in self.lib.read() if x.module_key == "FpsShaders"))
        self.assertEqual(self.now(), b"game")
        self.assertFalse(os.path.exists(self.g("Nioh3Mod_shader_dx12")))
        self.assertEqual(os.listdir(self.g("shader_dx12")), [self.NAME])

    def test_deleting_keeps_the_recorded_combos(self):
        """Combo Trials: the trials folder is the player's own (OurModsTests.cs: the same)."""
        for d in ("other", "trials"):
            os.makedirs(self.g("Mods/ComboTrials/" + d))
        write(self.g("Mods/ComboTrials/Nioh3ComboTrials.dll"), b"DLL")
        write(self.g("Mods/ComboTrials/other/x.bin"), b"x")
        write(self.g("Mods/ComboTrials/trials/Sword 1.txt"), b"format = 1")
        self.lib.delete(next(x for x in self.lib.read() if x.module_key == "ComboTrials"))
        self.assertEqual(os.listdir(self.g("Mods/ComboTrials")), ["trials"])
        self.assertEqual(Path(self.g("Mods/ComboTrials/trials/Sword 1.txt")).read_bytes(), b"format = 1")
        self.assertFalse([x for x in self.lib.read() if x.module_key == "ComboTrials"])

    def test_deleted_by_hand(self):
        shutil.rmtree(self.g("Performance/FpsShaders"))
        self.assertEqual((lib.put_back_shader_files(self.game), self.now()), (1, b"game"))
        self.assertEqual(lib.put_back_shader_files(self.game), 0)

    def test_never_while_the_game_runs(self):
        self.addCleanup(smod.set_game_running_override, None)
        smod.set_game_running_override(lambda: True)
        self.lib.delete(next(x for x in self.lib.read() if x.module_key == "FpsShaders"))
        self.assertEqual((lib.put_back_shader_files(self.game), self.now()), (0, b"ours"))
        smod.set_game_running_override(lambda: False)  # the next start of Mod Forge
        self.assertEqual((lib.put_back_shader_files(self.game), self.now()), (1, b"game"))

    def test_unknown_or_damaged_files_stay(self):
        shutil.rmtree(self.g("Performance/FpsShaders"))
        write(self.g("shader_dx12/" + self.NAME), b"a newer game file")
        self.assertEqual((lib.put_back_shader_files(self.game), self.now()), (0, b"a newer game file"))
        write(self.g("shader_dx12/" + self.NAME), b"ours")
        write(self.g("Nioh3Mod_shader_dx12/original/" + self.NAME), b"broken")
        self.assertEqual((lib.put_back_shader_files(self.game), self.now()), (0, b"ours"))
        self.assertTrue(os.path.isfile(self.g("Nioh3Mod_shader_dx12/shaders.txt")))


class ModRequiresTests(Base):
    """Report #304: Requires= in manifest.ini (or lib.BUILTIN_REQUIRES) is enforced on every switch."""

    def setUp(self):
        super().setUp()
        write(self.g("Nioh3Engine.asi"), b"ENGINE-HOST")

        def mod(grp, key, manifest=None):
            os.makedirs(self.g(f"{grp}/{key}"), exist_ok=True)
            write(self.g(f"{grp}/{key}/Nioh3{key}.dll"), b"DLL-" + key.encode())
            if manifest:
                write(self.g(f"{grp}/{key}/manifest.ini"), manifest.encode())
        mod("Performance", "EngineFix")
        mod("Mods", "Training")
        mod("Mods", "BossRush")
        mod("Mods", "StyleMeter", "[Mod]\r\nName=StyleMeter\r\nDll=Nioh3StyleMeter.dll\r\nRequires=Training\r\n"
                                   "Category=HUD & Meters\r\n")
        mod("Mods", "DpsMeter", "[Mod]\r\nName=DpsMeter\r\nDll=Nioh3DpsMeter.dll\r\nRequires=Training\r\n"
                                 "Category=HUD & Meters\r\n")
        mod("Mods", "Ghostly", "[Mod]\r\nName=Ghostly\r\nDll=Nioh3Ghostly.dll\r\nRequires=Ghost\r\n")
        write(self.g("Nioh3Engine.ini"), b"[Mods]\r\nGhostly=0\r\n")

    def m(self, key):
        return next(x for x in self.lib.read() if x.module_key == key)

    def test_requires_read_from_manifest_and_builtin_list(self):
        self.assertEqual(self.m("StyleMeter").requires, ["Training"])
        self.assertEqual(self.m("Training").requires, [])
        self.assertEqual(lib.requires_for("EnemyAI", False, []), [])  # 2.0.28: works with Training off
        self.assertEqual(lib.requires_for("BossInsert", False, []), [])
        self.assertEqual(lib.requires_for("EnemyAI", True, []), [])
        self.assertEqual(lib.parse_requires(" Training ,BossRush, training,bad name"), ["Training", "BossRush"])

    def test_off_cascades_on_pulls_requirements(self):
        self.assertEqual(sorted(d.module_key for d in self.lib.dependents_turned_off_by([self.m("Training")])), ["DpsMeter", "StyleMeter"])
        self.lib.toggle(self.m("Training"))
        self.assertFalse(self.m("StyleMeter").enabled or self.m("DpsMeter").enabled or self.m("Training").enabled)
        self.assertEqual(len(self.lib.last_dep_changes), 2)
        self.assertTrue(self.m("BossRush").enabled)
        self.lib.toggle(self.m("StyleMeter"))
        self.assertTrue(self.m("StyleMeter").enabled and self.m("Training").enabled)
        self.assertFalse(self.m("DpsMeter").enabled)
        self.assertIn("turned on (Style Meter needs it)", self.lib.last_dep_changes[0])

    def test_pack_toggle_follows_the_same_rules(self):
        combat = [x for x in self.lib.read() if x.sub_pack_id == "subpack:modes"]
        self.assertEqual(sorted(x.module_key for x in combat), ["BossRush", "Training"])
        self.lib.toggle_pack(combat, False)
        self.assertFalse(self.m("StyleMeter").enabled)  # outside the pack, needs Training
        self.lib.toggle_pack([x for x in self.lib.read() if x.sub_pack_id == "subpack:hud"], True)
        self.assertTrue(self.m("StyleMeter").enabled and self.m("DpsMeter").enabled and self.m("Training").enabled)

    def test_pack_on_skips_jumpscare(self):
        # B11: Jumpscare is opt-in only: a pack switch turned on skips it, turned off still turns it off
        os.makedirs(self.g("Mods/Jumpscare"), exist_ok=True)
        write(self.g("Mods/Jumpscare/Nioh3Jumpscare.dll"), b"DLL-Jumpscare")
        write(self.g("Mods/Jumpscare/manifest.ini"), b"[Mod]\r\nName=Jumpscare\r\nDll=Nioh3Jumpscare.dll\r\n"
                                                      b"Category=Combat & Gameplay\r\n")
        write(self.g("Nioh3Engine.ini"), b"[Mods]\r\nGhostly=0\r\nJumpscare=0\r\nTraining=0\r\n")
        self.lib.toggle_pack([x for x in self.lib.read() if x.sub_pack_id in ("subpack:combat", "subpack:modes")], True)
        self.assertTrue(self.m("Training").enabled)
        self.assertFalse(self.m("Jumpscare").enabled)
        write(self.g("Nioh3Engine.ini"), b"[Mods]\r\nGhostly=0\r\nJumpscare=1\r\n")
        self.lib.toggle_pack([x for x in self.lib.read() if x.sub_pack_id == "subpack:combat"], False)
        self.assertFalse(self.m("Jumpscare").enabled)

    def test_set_enabled_and_fix_unmet(self):
        snap = self.lib.read()
        self.lib.set_enabled(next(x for x in snap if x.module_key == "Training"), False)
        self.lib.set_enabled(next(x for x in snap if x.module_key == "StyleMeter"), False)
        self.assertFalse(self.m("Training").enabled or self.m("StyleMeter").enabled)
        self.assertTrue(self.m("DpsMeter").enabled)
        unmet = lib.unmet_requires(self.lib.read())
        self.assertEqual([(m.module_key, r) for m, r, _ in unmet], [("DpsMeter", "Training")])
        notes = self.lib.fix_unmet_requires()
        self.assertTrue(self.m("Training").enabled and len(notes) == 1)
        write(self.g("Nioh3Engine.ini"), b"[Mods]\r\nGhostly=1\r\n")
        unmet = lib.unmet_requires(self.lib.read())
        self.assertEqual([(m.module_key, r, n) for m, r, n in unmet], [("Ghostly", "Ghost", None)])


class ForgeParityTests(Base):
    """What Mod Forge for Windows has and the Linux one lacked (docs/engineer/FORGE-LINUX-PARITY.md)."""

    COMBO_INI = b"[combo]\r\ndodge=True ; keep\r\nname=abc\r\nMenuKey=F7\r\n"

    def setUp(self):
        super().setUp()
        self.running = False
        smod.set_game_running_override(lambda: self.running)
        self.addCleanup(smod.set_game_running_override, None)
        write(self.g("combo.asi"), b"C")
        write(self.g("combo.ini"), self.COMBO_INI)
        self.settings_file = os.path.join(self.tmp, "cfg", "game-folder.txt")

    def item(self, key):
        store = smod.SettingsStore(self.game)
        store.reload()
        return store, next(it for c in store.categories if c.id == "Installed:combo" for it in c.items if it.key == key)

    def combo_ini(self):
        with open(self.g("combo.ini"), "rb") as fh:
            return fh.read()

    def test_text_setting_is_editable_and_reset_restores_the_first_seen_value(self):
        store, name = self.item("name")
        self.assertEqual(name.kind, "text")
        store.set_value(name, " x\nyz ")
        self.assertIn(b"name=xyz", self.combo_ini().replace(b" ", b""))
        store, name = self.item("name")  # as after a restart
        self.assertTrue(name.is_modified)
        self.assertEqual(name.default, "abc")
        self.assertIn("reset to default (abc)", store.reset_item(name).message)
        self.assertEqual(self.item("name")[1].value, "abc")

    def test_toggle_keeps_the_words_of_the_ini(self):
        store, dodge = self.item("dodge")
        store.set_value(dodge, "0")
        self.assertIn(b"dodge=False ; keep", self.combo_ini())
        store.reset_item(self.item("dodge")[1])
        self.assertIn(b"dodge=True ; keep", self.combo_ini())

    def test_manual_setting_cannot_be_reset(self):
        store, item = self.item("name")
        item.kind = "manual"
        with self.assertRaises(lib.ShrineError):
            store.reset_item(item)

    def test_keybind_off_and_reset_all(self):
        store = kmod.KeybindStore(self.game)

        def load():
            settings = smod.SettingsStore(self.game)
            settings.reload()
            store.reload(self.lib, settings)
            return next(e for e in store.entries if e.section.lower() == "combo" and e.key.lower() == "menukey")
        store.disable_entry(load())
        entry = load()
        self.assertFalse(entry.canonical_key)
        self.assertTrue(entry.is_modified)
        self.assertIn("(1 changed)", store.reset_all(entry.mod_display_name).message)
        self.assertEqual(load().display_key, "F7")
        self.assertIn("already at defaults", store.reset_all().message)

    def test_auto_fix_choice_is_kept_and_other_keys_stay(self):
        import shrine_prefs
        self.assertTrue(shrine_prefs.auto_fix_loader(self.settings_file))
        path = os.path.join(os.path.dirname(self.settings_file), "forge-prefs.json")
        os.makedirs(os.path.dirname(path))
        write(path, b'{"soundEnabled": false}')
        shrine_prefs.set_auto_fix_loader(self.settings_file, False)
        self.assertFalse(shrine_prefs.auto_fix_loader(self.settings_file))
        with open(path, encoding="utf-8") as fh:
            self.assertEqual(json.load(fh), {"soundEnabled": False, "autoFixLoader": False})
        write(path, b"broken")
        self.assertTrue(shrine_prefs.auto_fix_loader(self.settings_file))

    def test_outfits_are_left_alone_while_the_game_runs(self):
        import rdb_skins
        skin = lib.Mod(name=rdb_skins.SKIN_PREFIX + "robe", enabled=True, size=1, is_skin=True)
        plain = lib.Mod(name="combo.asi", enabled=True, size=1)
        with mock.patch.object(self.lib, "read", return_value=[skin, plain]), \
                mock.patch.object(self.lib, "refresh_state"), \
                mock.patch.object(rdb_skins, "toggle_skin") as toggle, mock.patch.object(rdb_skins, "delete_skin") as delete:
            self.assertEqual(self.lib.bulk_mods(), [skin, plain])
            self.running = True
            self.assertEqual(self.lib.bulk_mods(), [plain])
            with self.assertRaisesRegex(lib.ShrineError, "Close Nioh 3 before"):
                self.lib.toggle_pack([plain, skin], False)
            toggle.assert_not_called()
            self.assertTrue(os.path.exists(self.g("combo.asi")))  # nothing else in the pack was switched either
            for act in (self.lib.toggle, self.lib.delete):
                with self.assertRaisesRegex(lib.ShrineError, "Close Nioh 3 before"):
                    act(skin)
            toggle.assert_not_called()
            delete.assert_not_called()

    def test_outfit_turned_on_last_wins_and_windows_keys_stay(self):
        import rdb_skins
        for slug in ("aaa", "bbb"):
            os.makedirs(self.g(f"shrine-skins/{slug}"))
            write(self.g(f"shrine-skins/{slug}/skin.json"), json.dumps(
                {"slug": slug, "displayName": slug, "kind": "loose", "assetHashes": [7], "features": [{"choice": "B"}]}).encode())
        os.makedirs(self.g("shrine-skins/ccc"))
        write(self.g("shrine-skins/ccc/skin.json"), json.dumps({"slug": "ccc", "displayName": "ccc", "kind": "loose", "assetHashes": [7, 8]}).encode())
        on = lambda: [s.slug for s in rdb_skins.bake_order(rdb_skins.read_all(self.game)) if s.enabled]
        with mock.patch.object(rdb_skins, "sync_package_rdb"):
            for slug in ("ccc", "bbb"):
                self.assertTrue(rdb_skins.toggle_skin(self.game, slug))
            self.assertEqual(on(), ["ccc", "bbb"])  # each still shows something
            stale = {m.name: m for m in self.lib.read()}
            self.lib.toggle(stale["skins/aaa"])
            self.assertEqual((on(), self.lib.last_dep_changes), (["ccc", "aaa"], ["bbb turned off (same armor)"]))
            self.assertFalse(self.lib.toggle(stale["skins/bbb"]))  # a list read before does not turn it on by mistake
        with mock.patch.object(rdb_skins, "sync_package_rdb", side_effect=IOError("no")):
            with self.assertRaises(IOError):
                rdb_skins.toggle_skin(self.game, "bbb")
        self.assertEqual(on(), ["ccc", "aaa"])
        with open(self.g("shrine-skins/aaa/skin.json"), encoding="utf-8") as fh:
            self.assertEqual(json.load(fh)["features"], [{"choice": "B"}])

    def test_notes_say_why_a_mod_or_page_does_nothing(self):
        import shrine_notes
        host = lib.Mod(name="Mods/Training", enabled=False, size=1, display_name="Training", module_key="Training")
        meter = lib.Mod(name="Mods/StyleMeter", enabled=True, size=1, display_name="Style Meter", module_key="StyleMeter",
                        requires=["Training"], description="Style rank HUD")
        page = smod.SettingCategory("Manifest:StyleMeter", "Style Meter", "Installed Mods", self.g("x.ini"), "x.ini")
        self.assertIn("needs Training, which is off", shrine_notes.module_off_note(page, [host, meter]))
        self.assertEqual(shrine_notes.mod_notes(meter, [host, meter]),
                         {"about": "Style rank HUD", "warnings": ["Needs Training, which is off"]})
        host.enabled = True
        self.assertEqual(shrine_notes.module_off_note(page, [host, meter]), "")
        self.assertEqual(shrine_notes.mod_notes(meter, [host, meter])["warnings"], [])
        meter.enabled = False
        self.assertIn("Style Meter is off, so these settings do nothing", shrine_notes.module_off_note(page, [host, meter]))
        skin = lib.Mod(name="Skin:robe", enabled=False, size=1, is_skin=True, why_off="Not yet.")
        self.assertEqual(shrine_notes.mod_notes(skin, [skin])["warnings"], ["Not yet."])

    def test_outfits_are_under_the_game_they_were_made_for(self):
        import outfit_origin
        import rdb_skins
        import shrine_web
        one, two = "hash = EE01E9072281E3C6\nrun = CommandListN2General\n", "hash = 91ea5a0a0fc326fa\nrun = CommandListN2General\n"
        self.assertEqual([outfit_origin.of_ini(t) for t in (one, two, one + two, "run = CommandListN2General", "hash = 1")], ["nioh1", "nioh2", "nioh2", "nioh2", ""])
        with open(os.path.join(os.path.dirname(os.path.abspath(rdb_skins.__file__)), "..", "..", "forge-core", "OutfitOrigin.cs"), encoding="utf-8") as fh:
            windows = fh.read()
        for text in outfit_origin.NIOH1_SHADERS + (outfit_origin.WHY_KEPT, outfit_origin.NIOH2_MARK, outfit_origin.KEPT_KIND):
            self.assertIn(text, windows)
        empty = outfit_origin.under_headings([], True)
        self.assertEqual([(h[0], h[2]) for h in empty], [("Nioh 3", []), ("Nioh 2", []), ("Nioh 1", [])])
        self.assertEqual(empty[2][1], "None yet. Only Mod Forge for Windows can bring in Nioh 1 outfits so far.")

        os.makedirs(self.g("package"))
        write(self.g("package/root.rdb"), OutfitSkinTests._fake_rdb([(7, 1, 20, 0)]))
        for slug, name, files in (("robe", "Robe", [7]), ("coat", "Coat (from Nioh 2, experimental)", [9]), ("odd", "Odd", [8])):
            os.makedirs(self.g(f"shrine-skins/{slug}"))
            write(self.g(f"shrine-skins/{slug}/skin.json"), json.dumps({"slug": slug, "displayName": name, "kind": "loose", "assetHashes": files}).encode())
        maid = os.path.join(self.tmp, "Shrine Maid")
        os.makedirs(maid)
        for name, text in (("a.ini", one), ("body.vb", "v"), ("body.ib", "i")):
            write(os.path.join(maid, name), text.encode())
        ok, errors = self.lib.import_paths([maid])
        self.assertEqual((ok, errors), (["skins/shrine-maid"], []))
        self.assertTrue(os.path.isfile(self.g("shrine-skins/shrine-maid/source/body.vb")))
        mods = [m for m in self.lib.read() if m.is_skin]
        self.assertEqual([(h[0], [m.display_name for m in h[2]]) for h in outfit_origin.under_headings(mods, True)],
                         [("Nioh 3", ["Robe"]), ("Nioh 2", ["Coat (from Nioh 2, experimental)"]), ("Nioh 1", ["Shrine Maid"]), ("Other", ["Odd"])])
        kept = next(m for m in mods if m.name == "skins/shrine-maid")
        self.assertFalse(kept.can_switch or kept in self.lib.bulk_mods())
        with self.assertRaisesRegex(lib.ShrineError, "Kept as it came"):
            self.lib.toggle(kept)
        write(os.path.join(maid, "a.ini"), two.encode())
        ok, errors = self.lib.import_paths([maid])
        self.assertEqual(ok, [])
        self.assertIn("Only Mod Forge for Windows", errors[0])

        state = shrine_web.ForgeState(self.settings_file, initial_root=self.game, discover=False).snapshot()
        self.assertEqual([h["name"] for h in state["outfit_headings"]], ["Nioh 3", "Nioh 2", "Nioh 1", "Other"])
        self.assertEqual({m["name"]: (m["outfit_game"], m["can_switch"]) for m in state["mods"] if m["is_skin"]},
                         {"skins/robe": ("nioh3", True), "skins/coat": ("nioh2", True), "skins/odd": ("", True), "skins/shrine-maid": ("nioh1", False)})

    def test_web_ui_routes(self):
        import threading
        import urllib.error
        import urllib.request
        import shrine_web
        os.makedirs(self.g("Mods/Training"))
        os.makedirs(self.g("Mods/StyleMeter"))
        write(self.g("Nioh3Engine.asi"), b"ENGINE")
        write(self.g("Mods/Training/Nioh3Training.dll"), b"T")
        write(self.g("Mods/StyleMeter/Nioh3StyleMeter.dll"), b"S")
        write(self.g("Mods/StyleMeter/manifest.ini"), b"[Mod]\nName=StyleMeter\nDll=Nioh3StyleMeter.dll\nRequires=Training\n")
        state = shrine_web.ForgeState(self.settings_file, initial_root=self.game, discover=False)
        srv, tok = shrine_web.create_server(state, port=0)
        threading.Thread(target=srv.serve_forever, daemon=True).start()
        self.addCleanup(srv.server_close)
        self.addCleanup(srv.shutdown)

        def post(path, **payload):
            req = urllib.request.Request(f"http://127.0.0.1:{srv.server_address[1]}{path}", data=json.dumps(payload).encode(),
                                         method="POST", headers={"X-Forge-Token": tok})
            try:
                with urllib.request.urlopen(req, timeout=5) as r:
                    return json.loads(r.read())
            except urllib.error.HTTPError as e:
                with e:
                    return json.loads(e.read())

        def mod(d, name):
            return next(m for m in d["state"]["mods"] if m["name"] == name)

        # A mod others need: asked first, then both go off.
        asked = post("/api/toggle", name="Mods/Training")
        self.assertIn("Turn it off too?", asked["question"])
        self.assertNotIn("state", asked)
        d = post("/api/toggle", name="Mods/Training", confirmed=True)
        self.assertFalse(mod(d, "Mods/Training")["enabled"] or mod(d, "Mods/StyleMeter")["enabled"])

        # The same question for a pack that holds a mod others need.
        post("/api/pack/save", name="Duo", mods=["Mods/Training", "combo.asi"])
        post("/api/toggle", name="Mods/StyleMeter")
        pack = mod(post("/api/keybinds/reset_all"), "Mods/Training")["pack_id"]
        self.assertIn("Turning Duo off also turns off", post("/api/toggle_pack", pack_id=pack, enabled=False)["question"])
        d = post("/api/toggle_pack", pack_id=pack, enabled=False, confirmed=True)
        self.assertFalse(any(mod(d, n)["enabled"] for n in ("Mods/Training", "Mods/StyleMeter", "combo.asi")))
        self.assertIn("Mod Pack not found", post("/api/toggle_pack", pack_id="pack:none", enabled=True)["error"])
        post("/api/toggle", name="combo.asi")

        self.assertEqual(mod(post("/api/rename", name="combo.asi", title="My Combo"), "combo.asi")["shown_name"], "My Combo")
        self.assertIn("Mod not found", post("/api/rename", name="nope.asi", title="x")["error"])
        self.assertEqual(mod(d, "combo.asi")["config"], "combo.ini")

        def setting(d, key):
            return next(i for c in d["state"]["categories"] if c["id"] == "Installed:combo" for i in c["items"] if i["label"] == key)
        sid = setting(d, "name")["id"]
        self.assertTrue(setting(post("/api/setting", id=sid, value="new"), "name")["modified"])
        self.assertEqual(setting(post("/api/setting", id=sid, reset=True), "name")["value"], "abc")
        post("/api/setting", id=sid, value="new")
        self.assertEqual(setting(post("/api/settings/reset_section", id="Installed:combo"), "name")["value"], "abc")

        def key(d):
            return next(k for k in d["state"]["keybinds"] if "MenuKey" in k["label"])
        kid = key(d)["id"]
        self.assertEqual(key(post("/api/keybinds/set", id=kid, vk=0x77))["display_key"], "F8")
        self.assertFalse(key(post("/api/keybinds/set", id=kid, vk=0))["bound"])
        self.assertEqual(key(post("/api/keybinds/set", id=kid, reset=True))["display_key"], "F7")
        self.assertIn("can't be used", post("/api/keybinds/set", id=kid, vk="F8")["error"])
        self.assertIn("already at defaults", post("/api/keybinds/reset_all")["message"])

        post("/api/autofix")
        self.assertFalse(shrine_web.ForgeState(self.settings_file, initial_root=self.game, discover=False).auto_fix_loader)

        self.running = True
        self.assertIn("Close Nioh 3 before deleting", post("/api/delete", name="combo.asi")["error"])
        self.assertTrue(os.path.isfile(self.g("combo.asi")))
        self.running = False
        post("/api/delete", name="combo.asi", delete_config=True)
        self.assertFalse(os.path.exists(self.g("combo.asi")) or os.path.exists(self.g("combo.ini")))

    def test_archive_programs(self):
        import rdb_skins
        names = lambda path: [cmd[0] for cmd in rdb_skins._archive_tools(path, self.tmp)]
        one, two = os.path.join(self.tmp, "one.rar"), os.path.join(self.tmp, "a.part1.rar")
        for name in (one, two, os.path.join(self.tmp, "old.rar"), os.path.join(self.tmp, "old.r00")):
            write(name, b"Rar!\x1a\x07\x01\x00\x00\x00\x00\x00\x05\x01\x00\x00\x00\x00")
        self.assertEqual(names(one), ["unrar", "7z", "7zz", "7za", "tar", "bsdtar"])
        for several in (two, os.path.join(self.tmp, "old.rar")):  # tar gives wrong files for these without an error
            self.assertEqual(names(several), ["unrar", "7z", "7zz", "7za"])
        write(one, b"Rar!\x1a\x07\x01\x00\x00\x00\x00\x00\x05\x01\x00\x01\x00\x00")  # it says that it is one of several
        self.assertNotIn("tar", names(one))
        write(one, b"Rar!\x1a\x07\x00\x00\x00\x73\x01\x01\x0d\x00")
        self.assertNotIn("bsdtar", names(one))
        self.assertEqual(names("x.7z")[:2], ["tar", "bsdtar"])
        seen = []

        def run(cmd, **kw):
            seen.append(kw)
            return types.SimpleNamespace(returncode=2, stdout="", stderr="Incorrect password for a.dll")
        with mock.patch.object(rdb_skins.shutil, "which", lambda n: n), mock.patch.object(rdb_skins.subprocess, "run", run), mock.patch.dict(os.environ, {"LC_ALL": "C"}):
            with self.assertRaisesRegex(IOError, "has a password"):
                rdb_skins.extract_archive_safe(one, os.path.join(self.tmp, "out"))
        self.assertEqual((len(seen), seen[0]["stdin"], seen[0]["env"]["LC_ALL"]), (1, subprocess.DEVNULL, "C.UTF-8"))


TRIAL_HEAD, TRIAL_STEP = "format = 1\ntitle = T\nweapon = Sword", "[step]\nname = A\ninput = 1\nwait = 0\ndelay = 0\nmove = 0x61CC"


def trial_text(title):
    return (TRIAL_HEAD.replace("= T", "= " + title) + "\n" + TRIAL_STEP + "\n").encode()


class TrialFormatTests(unittest.TestCase):
    """Combo trials are read as the mod reads them (TrialTests.cs has the same examples)."""

    def test_examples(self):
        def one(m):
            n = int(m.group(2) or 1)
            return "\n".join([TRIAL_HEAD if m.group(1) == "HEAD" else TRIAL_STEP] * n) if m.group(1) in ("HEAD", "STEP") else chr(int(m.group(1), 16)) * n
        cases = re.split("(?m)^=== ", (REPO / "launcher/forge-core-tests/trial_cases.txt").read_text(encoding="ascii"))[1:]
        self.assertGreater(len(cases), 40)
        for case in cases:
            head, text = case.split("\n", 1)
            name, *want = head.split(" | ")
            with self.subTest(name):
                try:
                    trial_files.parse(re.sub(r"<(HEAD|STEP|[0-9A-F]{2})(?:\*(\d+))?>", one, text).encode("latin-1"))
                    got = ["good"]
                except trial_files.TrialError as e:
                    got = [str(e.line), e.why]
                self.assertEqual(got, want)

    def test_same_rules_as_the_mod(self):
        """Limits, words and reasons, from the headers of the mod: a change there has to come here and to TrialFiles.cs."""
        calc = (REPO / "mod/combotrials/ct_trial_calc.h").read_text(encoding="utf-8")
        inputs = (REPO / "mod/combotrials/ct_input_calc.h").read_text(encoding="utf-8")
        files = (REPO / "mod/combotrials/ct_files.h").read_text(encoding="utf-8")
        names = "".join((REPO / "mod/common/move_names" / n).read_text(encoding="utf-8") for n in ("an_name_calc.h", "an_names_gen.h"))
        sharp = (REPO / "launcher/forge-core/TrialFiles.cs").read_text(encoding="utf-8")

        def number(text, name):
            return eval(re.search(r"#define " + name + r"\s+([0-9() *]+)", text).group(1))  # digits, brackets and * only

        def words(text, name):
            return tuple(re.findall('"([^"]*)"', re.search(name + r"\[\w+\] = \{(.*?)\};", text).group(1)))
        for text, name, py, cs in ((calc, "CT_FORMAT", "FORMAT", "Format"), (calc, "CT_STEPS", "MAX_STEPS", "MaxSteps"), (calc, "CT_ALSO", "MAX_ALSO", "MaxAlso"), (inputs, "CT_IDS", "MAX_IDS", "MaxIds"),
                                   (calc, "CT_FILE_MAX", "MAX_BYTES", "MaxBytes"), (calc, "CT_LINE_MAX", "MAX_LINE", "MaxLine"), (calc, "CT_TITLE", "TITLE_SIZE", "TitleSize"), (names, "AO_NAME", "NAME_SIZE", "NameSize"),
                                   (calc, "CT_MS_MAX", "MAX_MS", "MaxMs"), (files, "CT_FILE_NAME", "FILE_NAME_SIZE", "FileNameSize"), (files, "CT_LIST", "MAX_LISTED", "MaxListed")):
            self.assertEqual(getattr(trial_files, py), number(text, name), name)
            self.assertEqual(eval(re.search(r"\b" + cs + r" = ([0-9 *]+)[,;]", sharp).group(1)), number(text, name), name)
        table = re.search(r"k_ao_weapons\[\] = \{(.*?)\n\};", names, re.S).group(1)
        for want, py, cs in ((tuple(re.findall('"([^"]*)"', table)), "WEAPONS", "Weapons"), (words(inputs, "k_ct_word")[1:], "BUTTONS", "Buttons"), (words(inputs, "k_ct_dir")[1:], "STICKS", "Sticks"),
                             (words(calc, "k_ct_stance"), "STANCES", "Stances")):
            self.assertTrue(want)
            self.assertEqual(getattr(trial_files, py), want)
            self.assertEqual(tuple(re.findall('"([^"]*)"', re.search(cs + r" = \{(.*?)\};", sharp, re.S).group(1))), want)
        keys = words(calc, "k_ct_key")
        self.assertEqual((set(trial_files.HEAD_KEYS) | set(trial_files.STEP_KEYS), len(keys)), (set(keys), 15))
        python = (REPO / "launcher/shrine/linux/trial_files.py").read_text(encoding="utf-8")
        reasons = {r for r in re.findall(r'CtBad\(e, \w+, "([^"]*)"', calc)}
        self.assertGreater(len(reasons), 25)
        for r in reasons:
            tail = r.split(" ", 1)[1] if r.endswith("0 to 60000") else r  # wait, delay and hold share one line
            self.assertTrue(tail in python and tail in sharp, r)

    def test_known_by_content(self):
        for text in (trial_text("A"), b"format = 7\nnew = 1\n[step]\n", b"; Combo trial for Nioh 3 (Combo Trials mod).\nbroken", b"title = A\n[step]\ninput = 1\nmove = 0x1\n", trial_text("A").decode().encode("utf-16")):
            self.assertTrue(trial_files.looks(text), text)
        for text in (b"", b"Install: copy the files into the game folder.\nformat = zip\ntitle = My mod\n", b"[Main]\nformat = 1\ntitle = A\nweapon = Sword\n", b"[step]\nStep one: open the zip.\n[step]\nmove = the files\n",
                     b"Combo trial for Nioh 3: how to\n1. press K", b"steps\nname = A\ninput = 1\nmove = 2\n"):
            self.assertFalse(trial_files.looks(text), text)

    def test_file_names(self):
        t = trial_files.parse(trial_text("My combo"))
        self.assertEqual([trial_files.stem_for(t, n) for n in ("Sword 1.txt", "A.TXT")], ["Sword 1", "A"])
        for n in ("CON.txt", "nul.x.txt", "com1.txt", " a.txt", ".a.txt", "a..b.txt", "a..txt", "M\u00fcller.txt", "a\u202etxt.txt", "a:b.txt", "a\\b.txt", "a\nb.txt", "a" * 71 + ".txt", ".txt"):
            self.assertEqual(trial_files.stem_for(t, n), "My combo", n)
        self.assertEqual(trial_files.stem_for(trial_files.parse(trial_text("../../x")), "\u00fc.txt"), "Sword trial")


class TrialTests(Base):
    """Trials of other players go to the mod that plays them (TrialTests.cs: the same)."""

    def setUp(self):
        super().setUp()
        self.addCleanup(mod_catalog.set_installed, [])
        write(self.g("Nioh3Engine.asi"), b"ENGINE-HOST")
        write(self.g("Nioh3Engine.ini"), b"[Mods]\r\n")

    def install(self):
        os.makedirs(self.g("Mods/ComboTrials"))
        write(self.g("Mods/ComboTrials/Nioh3ComboTrials.dll"), b"DLL")

    def there(self):
        return sorted(os.listdir(self.g("Mods/ComboTrials/trials")))

    def drop(self, *paths):
        ok, errors = self.lib.import_paths(list(paths))
        return ok, errors, self.lib.trial_note

    def test_added(self):
        self.install()
        one = self.src("Sword 1.txt", trial_text("Fast loop"))
        self.assertEqual(self.drop(one), ([], [], 'Added the combo "Fast loop" to Combo Trials (Sword 1.txt). In the game: Combo Trials tab, page Trials. No restart needed.'))
        self.assertEqual((self.there(), Path(self.g("Mods/ComboTrials/trials/Sword 1.txt")).read_bytes()), (["Sword 1.txt"], trial_text("Fast loop")))
        os.unlink(one)
        self.drop(self.src("sword 1.TXT", trial_text("Second")))
        self.assertEqual(self.there(), ["Sword 1.txt", "sword 1 (2).txt"])  # the game sees one name in both
        self.assertEqual(Path(self.g("Mods/ComboTrials/trials/Sword 1.txt")).read_bytes(), trial_text("Fast loop"))
        ok, errors, note = self.drop(self.src("Axe 1.txt", trial_text("A")), self.src("Axe 2.txt", trial_text("B")), self.src("New.asi", b"MZ"))
        self.assertEqual((ok, errors), (["New.asi"], []))
        self.assertTrue(note.startswith("Added 2 combos to Combo Trials: Axe 1.txt, Axe 2.txt."), note)
        self.lib.toggle(next(m for m in self.lib.read() if lib.is_trials_mod(m)))
        self.assertTrue(self.drop(self.src("Tonfa 1.txt", trial_text("A")))[2].endswith("Combo Trials is off: turn it on to play it."))

    def test_other_text(self):
        self.install()
        ok, errors, note = self.drop(self.src("About.txt", b"Copy this into the game folder."))
        self.assertEqual((ok, errors, note), (["About.txt"], [], ""))
        self.assertTrue(os.path.isfile(self.g("About.txt")) and not os.path.exists(self.g("Mods/ComboTrials/trials")))
        self.assertIn("About.txt is not a combo trial, so it is treated like any other file.", self.lib.soft_notes)

    def test_refused(self):
        self.assertIn("Combo Trials is not installed. Install that mod first", self.drop(self.src("Sword 1.txt", trial_text("A")))[1][0])
        self.assertFalse(os.path.exists(self.g("Mods/ComboTrials")) or os.path.exists(self.g("Sword 1.txt")))
        self.install()
        bad = self.src("Bad.txt", trial_text("A").replace(b"wait = 0", b"wait = 99999"))
        ok, errors, note = self.drop(bad, self.src("New.txt", b"format = 2\nspeed = fast\n[step]\n"), self.src("Big.txt", trial_text("A") + b"\n" * 30000), self.src("Good.txt", trial_text("Good")))
        self.assertEqual((ok, errors), ([], [
            "Bad.txt - This combo trial has a mistake and was not added. Line 7: wait is no time from 0 to 60000.",
            "New.txt - This trial was made with a newer version of Combo Trials (format 2). Update your mods, then add it again.",
            "Big.txt - This combo trial has a mistake and was not added. The file is too big for a trial."]))
        self.assertTrue(note.startswith('Added the combo "Good"') and self.there() == ["Good.txt"])
        self.assertFalse([n for n in ("Bad.txt", "New.txt", "Big.txt", "Good.txt") if os.path.exists(self.g(n))])
        self.assertIn("in the trials folder already", self.drop(self.g("Mods/ComboTrials/trials/Good.txt"))[1][0])
        for i in range(1, trial_files.MAX_LISTED):
            write(self.g(f"Mods/ComboTrials/trials/n{i}.txt"), b"")
        self.assertIn("already has 200 files", self.drop(os.path.join(self.tmp, "Good.txt"))[1][0])

    def test_links(self):
        self.install()
        real, link, away = self.src("Real.txt", trial_text("A")), os.path.join(self.tmp, "Link.txt"), os.path.join(self.tmp, "away")
        os.makedirs(away)
        try:
            os.symlink(real, link)
            os.symlink(away, self.g("Mods/ComboTrials/trials"), target_is_directory=True)
        except (OSError, NotImplementedError):
            self.skipTest("this process cannot create a symlink")
        self.assertIsNone(trial_files.read(link))
        self.assertTrue(self.drop(real)[1])
        self.assertEqual(os.listdir(away), [])


if __name__ == "__main__":
    unittest.main(verbosity=2)
