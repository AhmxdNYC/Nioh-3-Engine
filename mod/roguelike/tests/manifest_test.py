"""Roguelike: a mod of its own in the Bosses group, its settings are on its own page; the shipped ini has the code's own defaults.
python3 -I mod/roguelike/tests/manifest_test.py"""
import configparser
import re
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parents[1] / "shared" / "tests"))
from own_manifest import Manifest  # noqa: E402

m = Manifest(__file__)
m.is_mod("Roguelike")
m.check(m.tab == "Roguelike", "the tab")
m.check("requires" not in m.mod, "needs no other mod")
m.check([(r["key"], r["section"], r["forcombo"], r["default"]) for r in m.combo_rows] == [("RandomWeather", "BossRun", "Weather", "0")], "the switch of its combo with Weather, off at first")
m.check("\nCombo=EnemyAI|smarter enemies in a Full run\n" in (HERE.parent / "manifest.ini").read_text(encoding="utf-8"), "the combo with Enemy AI")
m.check(len(m.rows) == 1, "one row: the menu makes no tab for a manifest without rows (modtabs.h); the other settings are on its own page")
m.check(m.mod.get("category") == "Bosses & Training" and m.mod.get("card") == "Bosses", "in the Bosses group")
text = (HERE.parent / "rl_page.h").read_text(encoding="utf-8")
m.check(f'"Roguelike", "{m.tab}")' in text and f'n3pk_title(s, "{m.tab}")' in text, "the page has the tab's name, so the menu shows it as the tab")
ini = configparser.ConfigParser()
ini.optionxform = str
ini.read(HERE.parent / m.ini, encoding="utf-8")
cfg = (HERE.parent / "rl_config.h").read_text(encoding="utf-8")
keys = re.findall(r'"(\w+)"', re.search(r"k\[\] = \{([^}]*)\}", cfg)[1])
defaults = re.findall(r"= (\d+)[,;]", re.search(r"struct RlCfg \{([^}]*)\}", cfg)[1])
m.check(dict(ini["Roguelike"]) == dict(zip(keys, defaults)) and len(keys) == len(defaults) == 11, "the ini says what the code does without it")
m.check(ini.sections() == ["Roguelike"], "no test switch is shipped")
m.done()
