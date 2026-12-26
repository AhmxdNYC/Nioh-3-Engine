"""Combat Flow: manifest.ini, Nioh3CombatFlow.ini, and combatflow.c agree on every row, default, and hotkey.
python3 -I mod/combatflow/tests/manifest_test.py"""
import configparser
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parents[1] / "shared" / "tests"))
from own_manifest import Manifest  # noqa: E402

m = Manifest(__file__)
m.is_mod("CombatFlow")
m.check(not m.tool and not m.internal, "a mod of its own with a card, no hidden tool")
m.check("combo" not in m.mod and "requires" not in m.mod, "it needs no other mod")

source = (HERE.parent / "combatflow.c").read_text(encoding="utf-8")
ini = configparser.ConfigParser()
ini.optionxform = str
ini.read(HERE.parent / m.ini, encoding="utf-8")

expected = {
    ("GuardianSpirit", "OverallSpeed"): "100",
    ("GuardianSpirit", "WindupSpeed"): "100",
    ("GuardianSpirit", "AfterLastHit"): "0",
    ("GuardianSpirit", "AfterHitSpeed"): "250",
    ("GuardianSpirit", "IncludeSummon"): "1",
    ("Cancel", "Dodge"): "1",
    ("Cancel", "Mist"): "1",
    ("Cancel", "Block"): "0",
    ("ExtraWeapons", "Enabled"): "0",
    ("ExtraWeapons", "Control"): "0",
    ("ExtraWeapons", "DirectFlash"): "1",
    ("ExtraWeapons", "HudOverlay"): "1",
    ("ExtraWeapons", "HudStyle"): "0",
    ("ExtraWeapons", "HudCorner"): "0",
    ("ExtraWeapons", "WaitInModTrips"): "1",
}

m.check({(r["section"], r["key"]) for r in m.rows} == set(expected), "manifest rows match expected set")
for (sec, key), default in expected.items():
    row = next(r for r in m.rows if r["section"] == sec and r["key"] == key)
    m.check(row.get("default") == ini[sec].get(key) == default, f"{sec}.{key}: default {default} agrees")
    m.check(f'"{sec}", "{key}"' in source, f"{sec}.{key}: combatflow.c reads it")

hot = m.one(m.hotkeys, "key", "Hotkey")
m.check(hot.get("section") == "Cancel" and hot.get("default") == ini["Cancel"].get("Hotkey"), "Cancel.Hotkey agrees")
m.done()
