"""Heavier Movement: a mod of its own; all sliders start at the game's own value (0, Animation speed and Hit stop 100), and rows, code and shipped ini agree.
python3 -I mod/heaviermove/tests/manifest_test.py"""
import configparser
import re
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parents[1] / "shared" / "tests"))
from own_manifest import Manifest  # noqa: E402

m = Manifest(__file__)
m.is_mod("HeavierMovement")
m.check(not m.tool and not m.internal, "a mod of its own with a card, no hidden tool")
m.check("combo" not in m.mod and "requires" not in m.mod, "it needs no other mod")
code = (HERE.parent / "hm_unproven.h").read_text(encoding="utf-8")
source = (HERE.parent / "heaviermove.c").read_text(encoding="utf-8")
ini = configparser.ConfigParser()
ini.optionxform = str
ini.read(HERE.parent / m.ini, encoding="utf-8")
want = {"JumpRise": "HM_JUMP_MAX", "JumpFall": "HM_JUMP_MAX", "FallWeight": "HM_FALL_MAX", "TopFallSpeed": "HM_TOP_MAX", "AnimationSpeed": "HM_ANIM_MAX", "TurnSpeed": "HM_TURN_MAX", "AttackTurnSpeed": "HM_ATTACK_TURN_MAX", "HitStop": "HM_STOP_MAX"}
m.check({r["key"] for r in m.rows} == set(want), "the rows are %s" % ", ".join(want))
m.check(set(ini["HeavierMovement"]) == set(want), "the shipped ini has the same keys")
for key, name in want.items():
    row = m.one(m.rows, "key", key)
    top = re.search(r"#define %s (\d+)" % name, code)
    m.check(row.get("section") == "HeavierMovement" and row.get("type") == "slider", f"{key}: a slider in [HeavierMovement]")
    own = "100" if key in ("AnimationSpeed", "HitStop") else "0"
    low = re.search(r"#define HM_ANIM_MIN (\d+)", code)[1] if key == "AnimationSpeed" else "0"
    m.check(row.get("default") == ini["HeavierMovement"].get(key) == own and row.get("min") == low, f"{key}: {own} = the game's own is the default")
    m.check(top and row.get("max") == top[1], f"{key}: Max is {name}")
    m.check(f'GetPrivateProfileIntA(HM_MOD, "{key}", {own}, g_hm_ini)' in source, f"{key}: the code reads it with default {own}")
m.done()
