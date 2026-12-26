"""py -I mod/tests/mod_matrix/row_rules_test.py - row_rules.py on made-up rows and on the real manifests: right pages pass, each fault is found."""
import collections
import importlib.util
import re
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
spec = importlib.util.spec_from_file_location("row_rules", HERE / "row_rules.py")
rr = importlib.util.module_from_spec(spec)
spec.loader.exec_module(rr)
fails = 0


def norm(s):  # as in run_mod_matrix.py
    s = re.sub(r"^\[?[\d:. ]+\]?\s*", "", s)
    return re.sub(r"0x[0-9a-fA-F]+|\b[0-9A-F]{6,}\b|\d+", "#", s).strip()


def check(what, ok):
    global fails
    if not ok:
        fails += 1
        print("FAIL " + what)


# --- the game's own texts, so that a reworded row is seen here and not in a long run
cat = (ROOT / "mod/common/boss_catalog_svc.h").read_text(encoding="utf-8")
for t in rr.NO_LIST:
    check(f"boss_catalog_svc.h still says '{t}'", f'"{t}"' in cat)
check("spaced", [rr.spaced(x) for x in ("SoulCores", "BossRematch", "Weather", "EnemyAI", "HUDMeter")] == ["Soul Cores", "Boss Rematch", "Weather", "Enemy AI", "HUD Meter"])

# --- Mod Combos
A = rr.manifest_combos("[Mod]\nName=Alpha\nDisplayName=Alpha!\nCombo=BetaMod|x\nCombo=Gamma|y\n[Row]\nType=toggle\nLabel=Own switch\nForCombo=BetaMod\n"
                       "[Row]\nType=slider\nLabel=How much\nForCombo=BetaMod\n[Row]\nType=toggle\nLabel=no combo\n")
B = rr.manifest_combos("[Mod]\nName=BetaMod\nDisplayName=Beta & Co\n; Combo=Nothing|z\nCombo=Gamma|z\n")
G = rr.manifest_combos("[Mod]\nName=Gamma\nDisplayName=Gamma\n")
M = [A, B, G]
full = ["Mod Combos", "All combos", "-- Combos --", "Alpha! + Beta & Co", "How much", "Alpha! + Gamma", "Beta & Co + Gamma"]
check("rows of the manifests", rr.combo_rows(M) == collections.Counter(full[3:]))


def page(new, gone, old=full):
    return rr.combo_page(old, new, M, gone, norm)


no_a = ["Mod Combos", "All combos", "-- Combos --", "Beta & Co + Gamma"]
no_b = ["Mod Combos", "All combos", "-- Combos --", "Alpha! + Gamma", "-- Needs another mod --", "Alpha! + Beta Mod", "How much"]
check("nothing is missing", not page(full, None))
check("Alpha gone: its rows go", not page(no_a, "Alpha"))
check("Beta gone: its own go, Alpha's stays under its plain name", not page(no_b, "BetaMod"))
check("Alpha gone but its rows are still there", page(full, "Alpha"))
check("Alpha gone and Beta's combo went too", page(no_a[:-1], "Alpha"))
check("Alpha gone, one more row", page(no_a + ["Alpha! + Gamma"], "Alpha"))
check("Alpha gone and 'All combos' went too", page([x for x in no_a if x != "All combos"], "Alpha"))
check("Beta gone and Alpha's combo with it is lost", page([x for x in no_b if "Beta Mod" not in x], "BetaMod"))
check("Beta gone and the setting is lost", page([x for x in no_b if x != "How much"], "BetaMod"))
check("nothing missing, a combo swapped for another row", page([x if x != "Alpha! + Gamma" else "???" for x in full], None))
check("the reference itself lacks a combo", page(full[:-1], None, full[:-1]))

# --- the real manifests: a new combo is covered by itself
real = [rr.manifest_combos(p.read_text(encoding="utf-8-sig")) for p in sorted((ROOT / "mod").glob("*/manifest.ini"))]
rows = [k for k, v in rr.combo_rows(real).items() for _ in range(v)]
check("the real manifests have combos", any(" + " in r for r in rows))
for name, _, combos, _ in real:
    left = [k for k, v in rr.combo_rows([m for m in real if m[0] != name]).items() for _ in range(v)]
    check(f"without {name}", not rr.combo_page([norm(r) for r in rows], [norm(r) for r in left], real, name, norm))
    if combos:
        check(f"without {name}, rows unchanged", rr.combo_page([norm(r) for r in rows], [norm(r) for r in rows], real, name, norm))

# --- Boss Rush without the Bosses tool
WHY = "needs the Bosses tool (Mods\\Tools\\Bosses\\Nioh3Bosses.dll)"
TOP = ["  Run: < Main story >   A: all runs", "-- Rush modifiers --", "  Difficulty: < Default >", "-- Arena --"]
MID = ["-- Records --", "  Record: none yet for this run, difficulty and arena   A: all records", "-- Bosses in this run --"]
END, BACK = ["-- Display --", "  Boss Rush HUD: < ON >   A: place and size"], ["  Back   B / Esc / Backspace"]
MEN = ["   1. Tokugawa Kunimatsu    summoning in place is not available", "   2. Yamagata Masakage    ready"]


def was_page(bosses, tail):
    return ["Boss Rush (1.5.6) - not on this game version", f"> Start: Main story ({bosses} bosses)   A: start", *TOP,
            "  Run arena: < none >   (not on this game version)   A: all arenas", *MID, *MEN, *tail, *BACK]


was, short = was_page(17, []), was_page(2, END)  # the first is cut off at 24 lines
now = [f"Boss Rush (1.5.6) - {WHY}", "> Start: Main story   (needs the Bosses tool)", *TOP, f"  Run arena: < none >   ({WHY})   A: all arenas", *MID,
       "  " + rr.NO_LIST[0], "  " + rr.NO_LIST[1], *END, *BACK]


def rush(new, old=was):
    return rr.rush_page(old, new, norm)


for ref, old in (("cut off", was), ("whole", short)):
    check(f"{ref}: the page without the tool", not rush(now, old))
    check(f"{ref}: the page as with the tool", rush(old, old))
    for i, x in enumerate(now):
        check(f"{ref}: row {i} is lost: {x}", rush(now[:i] + now[i + 1:], old))
        check(f"{ref}: another row took the place of row {i}", rush(now[:i] + ["  Something else"] + now[i + 1:], old))
    for i in (0, 1, 6):
        check(f"{ref}: row {i} does not name the tool", rush(now[:i] + [old[i]] + now[i + 1:], old))
    check(f"{ref}: a boss is still listed", rush(now + [MEN[0]], old))
    check(f"{ref}: a row nobody expects", rush(now + ["  Something new"], old))
    check(f"{ref}: the reference lists no boss", rush(now, [x for x in old if x not in MEN]))

# --- the HUD layout, and the pages without the Menu tool
hud = ["HUD layout", "Style Meter: on, usual place and size", "Roguelike HUD: on, usual place and size", "Boss run HUD: on, usual place and size"]
check("Roguelike gone: both its parts go", not rr.hud_page(hud, hud[:2], {"Roguelike"}))
check("a mod without a part: nothing goes", not rr.hud_page(hud, hud, {"Weather"}))
check("Roguelike gone, one part is left", rr.hud_page(hud, hud[:3], {"Roguelike"}))
check("Roguelike gone and another part went too", rr.hud_page(hud, hud[:1], {"Roguelike"}))
check("nothing is missing and a part is", rr.hud_page(hud, hud[:2], set()))
check("the reference lacks the part", rr.hud_page(hud[:2], hud[:2], {"Roguelike"}))
cam = ["Camera and Ki", "Shake: ON", "Reset this mod"]
check("no Menu: the reset row goes", not rr.menu_rows("page.CamKi", cam, cam[:2]))
check("no Menu: the reset row is still there", rr.menu_rows("page.CamKi", cam, cam))
check("no Menu: another row went too", rr.menu_rows("page.CamKi", cam, cam[:1]))
check("no Menu: the reference lacks the reset row", rr.menu_rows("page.CamKi", cam[:2], cam[:2]))

combos = ["Mod Combos", "Reset  this page", "A + B"]
less = rr.without_menu_rows("page.ModCombos", combos)
check("no Menu: Mod Combos keeps all but its reset row", less == ["Mod Combos", "A + B"])
check("no Menu: the combos as they should be", not rr.combo_page(less, less, [], None, str))
check("no Menu: a combo went too", rr.combo_page(less, less[:1], [], None, str))
check("no Menu: a row nobody expects on Mod Combos", rr.combo_page(less, less + ["C + D"], [], None, str))
check("no Menu: Mod Combos still has its reset row", rr.combo_page(less, combos, [], None, str))

print("row_rules_test: " + ("ALL OK" if not fails else f"{fails} FAILED"))
sys.exit(1 if fails else 0)
