"""Which menu rows may change when a mod or tool is missing (run_mod_matrix.py, tested by row_rules_test.py). Everywhere else no row may go."""
import collections
import re

BOSSES_WHY = "needs the Bosses tool"
NO_LIST = ("No bosses: the Bosses tool is missing or did not start", "Close the game and install the mods again with Nioh3-Setup.exe")
HEADS = ("-- Combos --", "-- Needs another mod --")  # a combo goes from one to the other when its partner is off or missing
RUSH_END = ("-- Display --", r"Boss Rush HUD: < (ON|OFF) > A: place and size")  # what stands after the bosses, with single spaces

# page.HudLayout (Menu) has one row for the HUD part of each mod, "<name>: <where it is>": a mod whose DLL is not there has no part on the screen.
HUD_ROW = {
    "StyleMeter": ("Style Meter",),                # it hands its place to the page when it starts, so without its DLL there is none
    "DpsMeter": ("DPS Meter",),                    # the same
    "FrameMeter": ("Frame Meter",),                # the same
    "AttackNames": ("Attack names",),              # the same
    "ComboTrials": ("Combo Trials",),              # the same
    "BossRush": ("Boss Rush HUD",),                # the same
    "Roguelike": ("Roguelike HUD", "Boss run HUD"),  # the same; it has two, one for each way to play
}
# Without the Menu tool: rows it does the work for (services "reset" and "codes"). It is also the menu itself, so no player can see these pages then.
MENU_ROWS = {
    "page.BossRush": ("Saved runs and codes >",),  # "codes" reads/writes saved run codes
    "page.BossRush.Home": ("-- Defaults --", "Reset this mod A: reset"),  # "reset" puts the settings back; the heading has only that row under it
    "page.CamKi": ("Reset this mod",),             # "reset"
    "page.ColorFilters": ("Reset this mod",),      # "reset"
    "page.ComboTrials": ("Paste code",),           # "codes" reads the pasted trial
    "page.EnemyAI": ("Enter a code", "This world's code (A copies)", "Reset this page"),  # "codes" twice, "reset"
    "page.ModCombos": ("Reset this page",),        # "reset"
    "page.Roguelike": ("Copy or paste a setup", "Reset this mod"),  # "codes", "reset"
    "page.SoulCores": ("-- Defaults --", "Reset this page A: reset", "Reset this mod A: reset"),  # "reset" twice and their heading
    "page.Training": ("-- Defaults --", "Reset this mod A: reset"),  # "reset" and its heading
    "page.Training.Player": ("-- Defaults --", "Reset this page A: reset"),  # "reset" and its heading
}
# Whole pages that need it: the saved looks are kept as codes, without "codes" the page could neither read nor write them (the mod's log says so).
MENU_PAGES = ("page.CombatColors",)


def spaced(s):
    """a missing mod's name as the game writes it (shared/n3combo_calc.h Spaced)"""
    return re.sub(r"(?<=[a-z])(?=[A-Z])|(?<=[A-Za-z])(?=[A-Z][a-z])", " ", s)


def manifest_combos(text):
    """(Name, DisplayName, the partners of its Combo= lines, its ForCombo= rows as (partner, type, label))"""
    mod, combos, sets, block, kind = {}, [], [], {}, ""

    def close():
        if kind == "row" and "forcombo" in block:
            sets.append((block["forcombo"], block.get("type", "").lower(), block.get("label", "")))
    for raw in text.splitlines():
        ln = raw.strip()
        if not ln or ln[0] in ";#":
            continue
        if ln[0] == "[":
            close()
            kind, block = ln.strip("[]").lower(), {}
        elif "=" in ln:
            k, v = (x.strip() for x in ln.split("=", 1))
            if kind == "mod":
                if k.lower() == "combo":
                    combos.append(v.split("|")[0].strip())
                else:
                    mod[k.lower()] = v
            else:
                block[k.lower()] = v
    close()
    return mod["name"], mod.get("displayname", ""), combos, sets


def combo_rows(manifests):
    """the rows the Mod Combos page has for these manifests: one per two mods, and one per setting that is not the combo's own switch"""
    shown = {n: d for n, d, _, _ in manifests if d}
    out, seen = [], set()
    for name, _, combos, _ in manifests:
        for p in combos:
            if frozenset((name, p)) in seen:
                continue
            seen.add(frozenset((name, p)))
            out.append(f"{shown.get(name) or spaced(name)} + {shown.get(p) or spaced(p)}")
            switch = False
            for n, _, _, sets in manifests:
                for q, kind, label in sets:
                    if (n, q) not in ((name, p), (p, name)):
                        continue
                    if kind == "toggle" and not switch:
                        switch = True
                    else:
                        out.append(label[:48])
    return collections.Counter(out)


def combo_page(r0, r1, manifests, gone, norm):
    """page.ModCombos without the mod `gone` (None = its manifest is still there): exactly its combos go. A combo that only names it stays,
    with its name as the game can still write it."""
    def n(c):
        return collections.Counter({norm(k): v for k, v in c.items()})
    have, left = n(combo_rows(manifests)), n(combo_rows([m for m in manifests if m[0] != gone]))
    a, b, bad = (*(collections.Counter(x for x in r if x not in HEADS) for r in (r0, r1)), [])
    if have - a:
        bad.append(f"with everything present these combos of the manifests are not shown: {sorted((have - a).elements())}")
    want = a - (have - left) + (left - have)
    if want - b:
        bad.append(f"lost rows: {sorted((want - b).elements())}")
    if b - want:
        bad.append(f"rows that should not be there: {sorted((b - want).elements())}")
    return bad


def _less(r0, r1, goes):
    """r1 is r0 without exactly the rows that goes(row) names: every one of them was there and is gone, and nothing else is lost"""
    one = [re.sub(r"\s+", " ", x).strip() for x in r0]
    two = collections.Counter(re.sub(r"\s+", " ", x).strip() for x in r1)
    out, stay = [x for x in one if goes(x)], collections.Counter(x for x in one if not goes(x))
    bad = [f"lost rows: {sorted((stay - two).elements())}"] if stay - two else []
    if left := [x for x in two if goes(x)]:
        bad.append(f"rows that should be gone: {left}")
    return out, bad


def hud_page(r0, r1, away):
    """page.HudLayout without the mods `away`: exactly their rows go"""
    names = [n for m in sorted(away) for n in HUD_ROW.get(m, ())]
    out, bad = _less(r0, r1, lambda x: any(x.startswith(n + ":") for n in names))
    if miss := [n for n in names if not any(x.startswith(n + ":") for x in out)]:
        bad.append(f"with everything present these parts are not listed: {miss}")
    return bad


def menu_rows(page, r0, r1):
    """a page of MENU_ROWS without the Menu tool: exactly those rows go"""
    want = MENU_ROWS[page]
    out, bad = _less(r0, r1, lambda x: x in want)
    if miss := [w for w in want if w not in out]:
        bad.append(f"with everything present these rows are not shown: {miss}")
    return bad


def without_menu_rows(page, r0):
    """the rows of a page as they should be without the Menu tool"""
    return [x for x in r0 if re.sub(r"\s+", " ", x).strip() not in MENU_ROWS[page]]


def rush_page(raw0, raw1, norm):
    """page.BossRush without the Bosses tool: the title, Start and Arena say that it is missing, the 'View bosses in this run' sub-page row
    (or older inline numbered bosses) is replaced by '-- Bosses in this run --' + the two 'No bosses' rows, every other row is as before."""
    is_boss = re.compile(r"^\W*\d+\. ").match
    is_lineup = re.compile(r"^\W*View bosses in this run \(").match
    bad, rest0, rest1 = [], [], [norm(x) for x in raw1]
    has_lineup = any(is_lineup(x) for x in raw0)
    has_inline = any(is_boss(x) for x in raw0)
    for x in raw0:
        if not is_boss(x) and not is_lineup(x):
            rest0.append(norm(x))
    if not has_inline and not has_lineup:
        bad.append("with everything present it lists no boss")
    if left := [x for x in raw1 if is_boss(x) or is_lineup(x)]:
        bad.append(f"still lists bosses: {left}")
    for what, find in (("title", r"^Boss Rush \("), ("Start", r"^\W*Start: "), ("Arena", r"^\W*(?:Run )?[Aa]rena: ")):
        old, new = [x for x in rest0 if re.match(find, x)], [x for x in rest1 if re.match(find, x)]
        if len(old) != 1 or len(new) != 1:
            bad.append(f"{what}: {len(new)} rows, with everything present {len(old)}, should be 1")
        elif BOSSES_WHY not in new[0]:
            bad.append(f"{what} does not say '{BOSSES_WHY}': {new[0]}")
        rest0, rest1 = [x for x in rest0 if x not in old], [x for x in rest1 if x not in new]
    if has_inline:
        said = [int(m[1]) for x in raw0 if (m := re.match(r"^\W*Start: .*\((\d+) boss", x))]
        if said and sum(1 for x in raw0 if is_boss(x)) < said[0]:  # cut off
            end = [x for x in rest1 if x not in rest0 and any(re.fullmatch(e, re.sub(r"\s+", " ", x)) for e in RUSH_END)]
            if len(end) != len(RUSH_END):
                bad.append(f"the rows after the bosses are not all there: {end}")
            rest0 += end
    a, b = collections.Counter(rest0), collections.Counter(rest1)
    extra = list(NO_LIST)
    if has_lineup and "-- Bosses in this run --" not in a:
        extra.append("-- Bosses in this run --")
    want = a + collections.Counter(norm(x) for x in extra)
    if want - b:
        bad.append(f"lost rows: {sorted((want - b).elements())}")
    if b - want:
        bad.append(f"rows that should not be there: {sorted((b - want).elements())}")
    return bad
