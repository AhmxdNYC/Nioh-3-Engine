"""Soft Lock: a mod of its own with one switch and no page, and code and shipped ini agree.
python3 -I mod/softlock/tests/manifest_test.py"""
import configparser
import re
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parents[1] / "shared" / "tests"))
from own_manifest import Manifest  # noqa: E402

m = Manifest(__file__)
m.is_mod("SoftLock")
m.check(not m.tool and not m.internal, "a mod of its own with a card, no hidden tool")
m.check("combo" not in m.mod and "requires" not in m.mod, "it needs no other mod")
source = (HERE.parent / "softlock.c").read_text(encoding="utf-8")
ini = configparser.ConfigParser()
ini.optionxform = str
ini.read(HERE.parent / m.ini, encoding="utf-8")
page = m.pages[0] if len(m.pages) == 1 else {}
m.check(not m.rows and "tab" not in m.mod and page.get("type") == "page" and page.get("key") == "switch.SoftLock" and page.get("in") == "page.EnemyAI", "no rows and no tab: one switch, on the Mods page and on the Enemy Encounters page")
m.check(len(page.get("note", "")) <= 64 and len(page.get("help", "")) <= 240 and "recommended" in page.get("note", ""), "its note there fits and recommends it")
m.check(m.on(m.mod, "livetoggle"), "that switch works during the game")
m.check(m.mod.get("defaulton") == "0", "off until it is turned on, by hand or by the first start of Enemy Encounters")
# fine tuning is in the shipped ini only: the same keys and defaults as in the code
RANGE = {"Reach": (0, 200), "Range": (300, 1200), "TurnFrames": (0, 20)}
KEYS = ["Forward", "NoHitLock", "Reach", "Range", "TurnFrames"]
m.check(list(ini["SoftLock"]) == KEYS, "the shipped ini has the keys %s" % ", ".join(KEYS))
m.check(re.findall(r'GetPrivateProfileIntA\(SL_MOD, "(\w+)"', source) and set(re.findall(r'GetPrivateProfileIntA\(SL_MOD, "(\w+)"', source)) == set(KEYS), "the code reads the same keys")
for key in KEYS:
    own = ini["SoftLock"].get(key)
    m.check(re.search(r'GetPrivateProfileIntA\(SL_MOD, "%s", %s, g_sl_ini\)' % (key, own), source), f"{key}: the code reads it with default {own}")
    if key in RANGE:
        m.check(re.search(r'"%s", %s, g_sl_ini\), %d, %d\)' % ((key, own) + RANGE[key]), source), f"{key}: the code keeps it between {RANGE[key][0]} and {RANGE[key][1]}")
m.done()
