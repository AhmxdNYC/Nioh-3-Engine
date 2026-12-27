"""Combat Colors: a mod of its own with its own ini.
python3 -I mod/combatcolors/tests/manifest_test.py"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "shared" / "tests"))
from own_manifest import Manifest  # noqa: E402

m = Manifest(__file__)
m.is_mod("CombatColors")
m.check(not m.tool and not m.internal, "a mod of its own with a card, no hidden tool")
# the colour rows, all off by default: one Type=color each (its sliders and the shared colours come with it, common/color_calc.h)
text = (Path(__file__).resolve().parents[1] / "manifest.ini").read_text(encoding="utf-8")
rows = [dict(x.split("=", 1) for x in r.splitlines() if "=" in x and not x.startswith(";")) for r in text.split("[Row]")[1:]]
OFF = "Off (game's own)"
want = {("KiColor", "Preset"): OFF, ("KiPulse", "Preset"): OFF, ("PerfectKiPulse", "Color"): "Same as Ki Pulse," + OFF, ("Shockwave", "Preset"): OFF, ("SlashSamurai", "Preset"): OFF,
        ("SlashNinja", "Preset"): OFF, ("MartialArts", "Preset"): OFF, ("GuardianSpirit", "Preset"): OFF, ("Talisman", "Preset"): OFF, ("HandGlow", "Preset"): "The game's own", ("AfterImageSamurai", "Preset"): OFF, ("AfterImageNinja", "Preset"): OFF,
        **{(s, "OutlineColor"): "White" for s in ("KiColor", "KiPulse", "Shockwave", "Slash", "MartialArts", "GuardianSpirit", "Talisman", "HandGlow")}, ("Body", "YourColor"): "White", ("Body", "BossColor"): "White"}
colors = {(r["Section"], r["Key"]): r for r in rows if r["Type"] == "color" and "Sets" not in r}
m.check({k: r["Items"] for k, r in colors.items()} == want, "twelve colours and ten of outlines, each with the mod's own choices in front (saved numbers: never add one there)")
m.check([(r["Section"], r["Key"], r["Sets"], r["Items"]) for r in rows[:1]] == [("All", "Preset", "all", "Each its own,All off (game's own)")], "the row for all colours is the first one")
m.check({k: r.get("Hue") for k, r in colors.items() if "Hue" in r} == {("PerfectKiPulse", "Color"): "45"}, "the perfect Ki Pulse's own colour starts at gold")
m.check(all(r["Default"] == "0" for r in rows if r["Type"] == "color" or r["Section"] == "StyleGlow") and [x.strip() for x in text.splitlines() if x.startswith("Combo=")] == ["Combo=StyleMeter|rank colour from S on; Martial Arts and spirit attack keep yours"], "every colour is off by default, one combo: Style Meter")
sliders = {(r["Section"], r["Key"]): (r["Default"], r["Min"], r["Max"]) for r in rows if r["Type"] == "slider" and r["Key"] in ("Lasts", "Size", "Thickness") and r["Section"] != "Body"}
lasts, size = ("100", "50", "300"), ("100", "50", "200")
wantLook = {("KiColor", "Size"): size, **{(s, "Lasts"): lasts for s in ("KiPulse", "PerfectKiPulse", "Shockwave", "SlashSamurai", "SlashNinja", "MartialArts", "GuardianSpirit", "AfterImageSamurai", "AfterImageNinja")},
            **{(s, "Size"): size for s in ("KiPulse", "PerfectKiPulse", "Shockwave", "SlashSamurai", "SlashNinja", "MartialArts", "GuardianSpirit", "Talisman", "HandGlow")}, ("MartialArts", "Thickness"): lasts, ("GuardianSpirit", "Thickness"): lasts, ("Talisman", "Thickness"): lasts, ("SlashSamurai", "Thickness"): lasts, ("SlashNinja", "Thickness"): lasts}
m.check(sliders == wantLook, "lasts, size and thickness start at 100 percent, the game's own (ranges as in cc_look_game.h)")
m.check([(r["Section"], r["Default"]) for r in rows if r["Key"] == "Outline"] == [(s, "0") for s in ("KiColor", "KiPulse", "Shockwave", "Slash", "MartialArts", "GuardianSpirit", "Talisman", "AfterImage", "HandGlow", "Body")], "no outline by default")
m.check([(r["Section"], r["Default"]) for r in rows if r["Key"] == "Use"] == [(s, "1") for s in ("KiColor", "KiPulse", "PerfectKiPulse", "Shockwave", "Slash", "MartialArts", "GuardianSpirit", "Talisman", "AfterImage")], "one switch in front of each group")
m.check(len(rows) <= 80 and len(text.encode()) <= 16384, "the menu takes 80 rows and 16384 bytes, the rest would be left out")
m.check([(r["Default"], r["Items"]) for r in rows if (r["Section"], r["Key"]) == ("HandGlow", "Hand")] == [("0", "Off,Right hand,Left hand,Both hands")], "the hand glow is off by default")
m.check([(r["section"], r["key"], r["default"], r["forcombo"]) for r in m.combo_rows] == [("StyleGlow", "Rainbow", "0", "StyleMeter")], "the rank colour: off by default, on the Mod Combos page only")
m.check(all(len(x.strip().split("|", 1)[1]) <= 64 for x in text.splitlines() if x.startswith("Combo=")), "a combo text over 64 characters is dropped (kMaxComboText in n3manifest.h)")
# the looks as codes (cc_codes_calc.h): every row but the one for all and the combo's, with the same numbers, or a code would say something else
import re  # noqa: E402
calc = (Path(__file__).resolve().parents[1] / "cc_codes_calc.h").read_text(encoding="utf-8")
have = re.findall(r'^    \{"(\w+)", "(\w+)", "([^"]+)", CCS_(\w+), (\d+), (\d+), (\d+), (\d+), (\d+), "([^"]*)"\},$', calc, re.M)
def ccs(r):
    items = r.get("Items", "")
    kind, n = r["Type"].upper(), len(items.split(","))
    front, lo, hi, step = {"COLOR": (n, 0, 0, r.get("Hue", 200)), "TOGGLE": (0, 0, 1, 1), "LIST": (0, 0, n - 1, 1)}.get(kind) or (0, r["Min"], r["Max"], r["Step"])
    return (r["Section"], r["Key"], r["Label"], kind, *map(str, (front, r["Default"], lo, hi, step)), items)
m.check(sorted(have) == sorted(ccs(r) for r in rows if "Sets" not in r and "ForCombo" not in r), "the rows in cc_codes_calc.h are those of manifest.ini (a new row goes to the END of k_ccs)")
m.done()
