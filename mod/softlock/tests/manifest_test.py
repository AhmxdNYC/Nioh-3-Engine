"""Soft Lock: a mod of its own, and rows, code and shipped ini agree.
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
KEYS = ["Aim", "Forward", "NoHitLock", "Reach", "Range", "TurnFrames"]
m.check([r["key"] for r in m.rows] == KEYS, "the rows are %s" % ", ".join(KEYS))
m.check(list(ini["SoftLock"]) == KEYS, "the shipped ini has the same keys")
for key in KEYS:
    row = m.one(m.rows, "key", key)
    own = ini["SoftLock"].get(key)
    m.check(row.get("section") == "SoftLock" and row.get("default") == own, f"{key}: the shipped ini has the row's default")
    m.check(re.search(r'GetPrivateProfileIntA\(SL_MOD, "%s", %s, g_sl_ini\)' % (key, own), source), f"{key}: the code reads it with default {own}")
    if row.get("type") == "slider":
        m.check(re.search(r'"%s", %s, g_sl_ini\), %s, %s\)' % (key, own, row["min"], row["max"]), source), f"{key}: the code keeps it between Min and Max")
m.done()
