"""Style Meter: every setting of the meter is a row of its tab.
python3 -I mod/stylemeter/tests/manifest_test.py"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "shared" / "tests"))
from own_manifest import Manifest  # noqa: E402

m = Manifest(__file__)
m.is_mod("StyleMeter")
m.check(m.tab == "Style Meter", "the tab")
m.check(m.display == "Style Meter", "the shown name")
m.check(not m.tool and not m.internal, "a mod of its own with a card, no hidden tool")
KEYS = """RankPtsPct DrainPct DecayDelayMs KiPerfectPts PopUps Motion StyleMeterScale PopUpMs
        HitPts DodgePts KiPts CounterPts NinjutsuPts StyleSwitchPts WeaponSwapPts
        StartupBonusPct RepeatPct DecayRampPct StyleMeterX StyleMeterY StyleMeterOpacity AlwaysOn
        ShowMeter ClassicRankColors""".split()
for key in KEYS:
    m.check(m.one(m.rows, "key", key).get("section") == "StyleMeter", f"{key} is in [StyleMeter]")
m.check(m.one(m.rows, "key", "ClassicRankColors").get("type") == "list", "the rank colors are a list")
size = m.one(m.rows, "key", "StyleMeterScale")
m.check((size.get("min"), size.get("max")) == ("25", "400"), "the size goes from 25 to 400 %")
m.check(m.rows and m.rows[0].get("label") == "Show on screen", "the first row is Show on screen")
m.check(all(r.get("key") != "StyleMeter" for r in m.rows), "no on/off row: the Mods page is the only switch")
combo = {r["key"]: (r["section"], r["type"], r["forcombo"], r["default"]) for r in m.combo_rows}
m.check(combo == {"ResultCard": ("StyleMeter", "list", "BossRush", "1"), "SoulCorePts": ("StyleMeter", "slider", "SoulCores", "40")}, "the settings of its combos are on the Mod Combos page")
key = m.one(m.hotkeys, "key", "HotKey")
m.check((key.get("section"), key.get("default"), key.get("shift")) == ("StyleMeter", "L", "StyleMeter.HotKeyShift"), "Shift + L turns the meter on and off")
m.check(m.mod.get("livetoggle") == "1", "the shortcut needs the meter loaded while it is off")
m.done()
