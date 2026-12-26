"""Mod Combos: a mod of its own that knows no other mod; the tab is its page; row, code and shipped ini agree.
python3 -I mod/modcombos/tests/manifest_test.py"""
import configparser
import re
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parents[1] / "shared" / "tests"))
from own_manifest import MOD_DIR, Manifest, combo_lines  # noqa: E402

m = Manifest(__file__)
m.is_mod("ModCombos")
m.check(not m.tool and not m.internal and m.on(m.mod, "livetoggle"), "a mod of its own with a card and a live switch")
m.check(not {"combo", "requires"} & set(m.mod) and m.mod.get("uses") == "Menu", "it needs no other mod, only the Menu tool (\"Reset to defaults\")")
row = m.one(m.rows, "key", "All")
m.check(row.get("section") == "Combos" and row.get("type") == "toggle" and row.get("default") == "1", "All combos: a switch in [Combos], on")
ini = configparser.ConfigParser()
ini.optionxform = str
ini.read(HERE.parent / m.ini, encoding="utf-8")
m.check(dict(ini["Combos"]) == {"All": "1"}, "the shipped ini switches nothing off")
code = "".join((HERE.parent / f).read_text(encoding="utf-8") for f in ("modcombos.c", "mc_calc.h", "mc_pages.h"))
m.check(f'"ModCombos", "{m.tab}")' in code and f'n3pk_title(s, "{m.tab}")' in code, "the page has the tab's name, so the menu shows it as the tab")
# the list comes from the manifests: no name of a mod with a combo in the code
text = combo_lines.COMMENT.sub(lambda c: c[0] if c[0][0] == '"' else "", code)
for name in sorted({x for a, b, _ in combo_lines.manifest_lines(MOD_DIR) for x in (a, b)}):
    m.check(not re.search(rf"\b{name}\b", text), f"the code names {name}: the list is Core's")
m.done()
