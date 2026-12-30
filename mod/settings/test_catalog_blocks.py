"""What our mods tell Mod Forge in catalog.json beside the rows of the settings page: shortcuts, quick profiles, two keys for one setting.
python3 -I mod/settings/test_catalog_blocks.py

Mod Forge reads it as it is (launcher/forge-core/SettingsCatalog.cs, Keybinds.cs AddOwn), so a slip here would show as a missing row or a wrong
default there. Shortcuts: Mod Forge reads [Hotkey] in the installed manifests, like the in-game menu; what is here is for our mods of before they
had such blocks and for what a manifest cannot say. That both pages list the same is launcher/forge-core-tests/ManifestHotkeyTests.cs.
"""
import fnmatch
import json
import os
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
CATALOG = json.loads((ROOT / "mod/settings/catalog.json").read_text(encoding="utf-8"))
HOTKEY = {"section", "key", "default", "format", "keys", "when", "shift", "gesture", "pad", "label", "help", "helpWithShift", "neverOff", "tripleTap", "opensMenu"}
ROW = {"section", "key", "label", "help", "default", "kind", "lo", "hi", "step", "choices", "choiceLabels", "live"}
AREAS = {"stream", "fps", "load", "crash", "meters", "rush", "training", "outfit", "menu", "update", "core"}
PROFILES = {"desktop", "handheld60", "bosslab", "perfonly"}


def blocks(text):
    """[(block, {key: value})] of an ini; the last of two equal keys counts"""
    out = []
    for line in text.splitlines():
        line = line.strip()
        if line.startswith("[") and "]" in line:
            out.append((line[1:line.index("]")].strip().lower(), {}))
        elif "=" in line and line[0] not in ";#" and out:
            k, v = line.split("=", 1)
            out[-1][1][k.strip()] = v.strip()
    return out


def manifests(name):
    """our manifests, without the made-up ones in build folders: another test may write or delete those at this moment"""
    out = []
    for folder, dirs, files in os.walk(ROOT / "mod"):
        dirs[:] = [d for d in dirs if d != "build"]
        out += [Path(folder) / f for f in fnmatch.filter(files, name)]
    return sorted(out)


MANIFESTS = {}
for path in manifests("manifest.ini"):
    found = blocks(path.read_text(encoding="utf-8-sig"))
    head = next((d for b, d in found if b == "mod"), {})
    if head.get("Dll"):
        MANIFESTS[head["Dll"][:-4]] = (path.parent, found)


READ_IN = {  # mods whose code reads keys that no ini and no manifest lists
    "Nioh3ColorFilters": ("mod/colorfilters/cf_settings_calc.h", "mod/colorfilters/colorfilters.cpp"),
    "Nioh3CamKiProbe": ("mod/shared/camki_ini.h",),
    "Nioh3Outfits": ("mod/outfits/outfitany.h",),
    "Nioh3Training": ("mod/practice/practice_keys.h",),
}


def is_read(stem, key):
    return any(f'"{key}"' in (ROOT / f).read_text(encoding="utf-8-sig") for f in READ_IN.get(stem, ()))


def known_keys(stem):
    """{(section, key): shipped value or None}: the mod's ini, its rows and pages in the catalog, its rows in its manifest"""
    out = {(r["section"], r["key"]): r["default"] for m, d in CATALOG.items() for r in d["settings"] if ("Nioh3" + r["owner"] if r.get("owner") else m) == stem}
    out.update({(r["section"], r["key"]): r.get("default") for p in CATALOG.get(stem, {}).get("pages", []) for r in p["rows"] if "section" in r and "key" in r})
    folder, found = MANIFESTS[stem]
    out.update({(d["Section"], d["Key"]): d.get("Default") for b, d in found if b in ("row", "feature", "hotkey") and "Key" in d and "Section" in d})
    for ini in [folder / (stem + ".ini")]:
        if ini.is_file():
            section = ""
            for line in ini.read_text(encoding="utf-8-sig").splitlines():
                m = re.match(r"\s*(?:\[([^\]]+)\]|(\w+)\s*=)", line)
                if m and m[1]:
                    section = m[1]
                elif m:
                    out.setdefault((section, m[2]), None)
    return out


class Blocks(unittest.TestCase):
    def test_every_mod_is_one_of_ours(self):
        for stem, data in CATALOG.items():
            self.assertIn(stem, MANIFESTS)
            self.assertIn("settings", data)
            self.assertLessEqual(set(data), {"settings", "groups", "groupLabels", "codeDefault", "ownerIniOnly", "iniOnly", "hotkeys", "profiles", "pages", "live", "forgeUses", "reportAreas", "resetKeeps"}, stem)

    def test_shortcuts(self):
        seen = 0
        for stem, data in CATALOG.items():
            if "hotkeys" not in data:
                continue
            keys = known_keys(stem)
            self.assertEqual(set(data["hotkeys"]), {"name", "priority", "rows"})
            for r in data["hotkeys"]["rows"]:
                seen += 1
                at = (r["section"], r["key"])
                with self.subTest(at):
                    self.assertLessEqual(set(r), HOTKEY)
                    self.assertIn(r["format"], ("name", "code", "button", "mask", "gesture"))
                    self.assertEqual("keys" in r, r["format"] in ("name", "code"))
                    self.assertEqual("pad" in r, r["format"] == "gesture")
                    self.assertTrue(r["label"] and (r.get("help") or r.get("gesture")))
                    self.assertTrue(r.get("default") or keys.get(at), "no default")
                    for other in [at] + [tuple(r[k].split(".", 1)) for k in ("when", "shift", "gesture") if k in r]:
                        self.assertIn(other, keys)
        self.assertGreaterEqual(seen, 16)

    def test_a_shortcut_waits_only_for_settings_that_exist(self):
        """When= and TellWhen= in a manifest. A key that is not there counts as 1 (tools/menu/menu/hotkeys.h), so a dead one is never noticed."""
        seen = 0
        for path in manifests("manifest*.ini"):
            found = blocks(path.read_text(encoding="utf-8-sig"))
            head = next((d for b, d in found if b == "mod"), {})
            for block, d in found:
                if block == "row" and d.get("Type", "").lower() == "page":
                    continue  # page When= names a Core ctx value (e.g. saves.page), not an ini key
                for name, value in d.items():
                    if name.lower() not in ("when", "tellwhen"):
                        continue
                    for item in filter(None, (i.strip() for i in value.split(","))):
                        seen += 1
                        with self.subTest(file=str(path.relative_to(ROOT)), line=f"{name}={value}"):
                            self.assertRegex(item, r"^\w+\.\w+$")
                            self.assertIn(tuple(item.split(".")), known_keys(head["Dll"][:-4]), "no settings file and no row of this mod has it")
        self.assertGreater(seen, 10)

    def test_shortcuts_here_agree_with_the_manifest(self):
        """Only the catalog against the manifests: where both have a shortcut they say the same. A mod with [Hotkey] needs no entry here."""
        seen = 0
        for stem, data in CATALOG.items():
            _, found = MANIFESTS[stem]
            declared = {(d["Section"], d["Key"]): (d.get("Default"), d.get("Shift")) for b, d in found if b == "hotkey" and "Key" in d}
            keys = known_keys(stem)
            for r in data.get("hotkeys", {"rows": []})["rows"] if declared else []:
                if r["format"] != "gesture":
                    with self.subTest((stem, r["key"])):
                        seen += 1
                        at = (r["section"], r["key"])
                        self.assertIn(at, declared, "the mod declares its shortcuts, and not this one: no page shows it any more")
                        self.assertEqual((r.get("default") or keys[at], r.get("shift")), declared[at])
        self.assertGreater(seen, 10)

    def test_quick_profiles(self):
        for stem, data in CATALOG.items():
            for name, p in data.get("profiles", {}).items():
                self.assertIn(name, PROFILES)
                self.assertLessEqual(set(p), {"set", "note"})
                keys = {k for s in CATALOG for k in known_keys(s)} if stem == "Nioh3EngineFix" else known_keys(stem)  # its file was the menu's once
                for line in p["set"]:
                    self.assertRegex(line, r"^\w+\.\w+=[\w.-]+$")
                    self.assertIn(tuple(line.split("=", 1)[0].split(".", 1)), keys)

    def test_words_for_choices(self):
        rows = [r for d in CATALOG.values() for r in d["settings"] + [r for p in d.get("pages", []) for r in p["rows"]] if "choiceLabels" in r]
        self.assertGreater(len(rows), 10)
        for r in rows:
            with self.subTest(r["key"]):
                self.assertTrue(set(r["choices"].split("|")) & set(r["choiceLabels"]))
                for value, words in r["choiceLabels"].items():
                    self.assertTrue(words.startswith(value + " — "), words)

    def test_pages_and_live_keys(self):
        for stem, data in CATALOG.items():
            keys = known_keys(stem)
            for p in data.get("pages", []):
                self.assertLessEqual(set(p), {"source", "id", "name", "group", "everyMs", "liveWhile", "otherwise", "rows"})
                self.assertEqual("liveWhile" in p, "otherwise" in p)
                self.assertGreater(p["everyMs"], 0)
                for r in p["rows"]:
                    with self.subTest((stem, r["key"])):
                        self.assertLessEqual(set(r), ROW)
                        self.assertTrue((r["section"], r["key"]) in keys or is_read(stem, r["key"]))
                        self.assertTrue(r["label"] and r["help"])
                        self.assertIn(r["kind"], ("number", "choice", "toggle"))
                        if r["kind"] == "number":
                            self.assertTrue(r["lo"] <= int(r["default"]) <= r["hi"] and r["step"] > 0)
                if "liveWhile" in p:
                    self.assertIn(tuple(p["liveWhile"].split(".")), {(r["section"], r["key"]) for r in p["rows"]})
            for full in data.get("live", {"keys": []})["keys"]:
                section, key = full.split(".")
                if key != "*" and (section, key) not in keys:
                    self.assertTrue(is_read(stem, key), key)

    def test_what_mod_forge_uses(self):
        uses = {}
        for stem, data in CATALOG.items():
            for what, keys in data.get("forgeUses", {}).items():
                self.assertNotIn(what, uses)
                uses[what] = keys
                if what != "installId":  # made by Mod Forge or the game, so the shipped ini only tells about it
                    self.assertIn(tuple(keys[0].split(".")), known_keys(stem))
                else:
                    self.assertIn(keys[0].split(".")[1], next(MANIFESTS[stem][0].glob(stem + ".ini")).read_text(encoding="utf-8-sig"))
        core = "".join(f.read_text(encoding="utf-8-sig") for f in (ROOT / "launcher/forge-core").glob("*.cs"))
        self.assertEqual(set(uses), set(re.findall(r'(?:SettingsCatalog\.Uses|\bget)\("(\w+)"\)', core)))

    def test_what_a_reset_of_all_mods_keeps(self):
        keeps_by_stem = {}
        for stem, (_, found) in MANIFESTS.items():
            head = next((d for b, d in found if b == "mod"), {})
            vals = [x.strip() for x in head.get("ResetKeeps", "").split(",") if x.strip()]
            if vals:
                keeps_by_stem[stem] = vals
                for full in vals:
                    with self.subTest((stem, full)):
                        self.assertIn(tuple(full.split(".")), known_keys(stem))
        for stem, data in CATALOG.items():
            for full in data.get("resetKeeps", []):
                with self.subTest((stem, full)):
                    self.assertIn(tuple(full.split(".")), known_keys(stem))
        self.assertIn("Spawns.WorldCode", keeps_by_stem.get("Nioh3EnemyAI", []))

    def test_areas_of_a_report(self):
        for stem, data in CATALOG.items():
            keys = {k for s in CATALOG for k in known_keys(s)} if stem == "Nioh3EngineFix" else known_keys(stem)
            for area, says in data.get("reportAreas", {}).items():
                with self.subTest((stem, area)):
                    self.assertIn(area, AREAS)
                    self.assertLessEqual(set(says), {"says", "settings", "tags", "words"})
                    self.assertFalse(area == "crash" and "tags" in says, "a crash word counts anywhere in a line, not only as the first")
                    for word in says.get("tags", []) + says.get("words", []):
                        self.assertRegex(word, r"^\w+\*?$")
                    for name in says.get("settings", []):
                        section, key = name.split(".") if "." in name else (None, name)
                        if stem != "Nioh3EngineFix" and key != "*":  # Engine Fix also has names of its older versions
                            self.assertTrue([k for k in keys if k[1] == key and section in (None, k[0])], name)
        fix = CATALOG["Nioh3EngineFix"]["reportAreas"]
        self.assertGreater(sum(len(a.get("words", [])) for a in fix.values()), 120)

    def test_two_keys_for_one_setting(self):
        rows = {(m, r["section"] + "." + r["key"]): r for m, d in CATALOG.items() for r in d["settings"]}
        twins = [(m, r) for (m, _), r in rows.items() if "twin" in r]
        self.assertTrue(twins)
        for m, r in twins:
            its, others = r["choices"].split("|"), rows[(m, r["twin"])]["choices"].split("|")
            self.assertEqual(len(its), len(others))
            self.assertTrue(all(re.fullmatch(r"\d+", c) for c in its))
            self.assertEqual((r["default"], rows[(m, r["twin"])]["default"]), (its[0], others[0]))


if __name__ == "__main__":
    unittest.main()
