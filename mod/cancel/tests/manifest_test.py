"""Cancel: a mod of its own; Dodge and Mist on, Block off; rows, code and shipped ini agree.
python3 -I mod/cancel/tests/manifest_test.py"""
import configparser
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parents[1] / "shared" / "tests"))
from own_manifest import Manifest  # noqa: E402

m = Manifest(__file__)
m.is_mod("Cancel")
m.check(not m.tool and not m.internal, "a mod of its own with a card, no hidden tool")
m.check("combo" not in m.mod and "requires" not in m.mod, "it needs no other mod")
source = (HERE.parent / "cancel.c").read_text(encoding="utf-8")
ini = configparser.ConfigParser()
ini.optionxform = str
ini.read(HERE.parent / m.ini, encoding="utf-8")
want = {"Dodge": "1", "Mist": "1", "Block": "0"}
m.check({r["key"] for r in m.rows} == set(want), "the rows are %s" % ", ".join(want))
for key, on in want.items():
    row = m.one(m.rows, "key", key)
    m.check(row.get("section") == "Cancel" and row.get("type") == "toggle", f"{key}: a switch in [Cancel]")
    m.check(row.get("default") == ini["Cancel"].get(key) == on, f"{key}: {on} is the default")
    m.check(f'GetPrivateProfileIntA(CN_MOD, "{key}", {on}, g_cn_ini)' in source, f"{key}: the code reads it with default {on}")
hot = m.one(m.hotkeys, "key", "Hotkey")
m.check(hot.get("section") == "Cancel" and hot.get("default") == ini["Cancel"].get("Hotkey"), "the key is the same in the manifest and the ini")
m.check(set(ini["Cancel"]) == {*want, "Hotkey"}, "the shipped ini has the same keys")
m.done()
