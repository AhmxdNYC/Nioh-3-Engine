"""Menu rule audit (TASK #137249, human #137196): a feature with 3+ settings gets its own 'Feature   A: open' page.
Hub pages (Mod menu, Training, Player, Boss health and Ki) may list single rows and open rows only: a helper that adds several
rows of one feature, or a row loop, on a hub page fails this test. Also: every menu page id is unique, every sub page has a
title, open row, footer and Back, and the rows that moved keep their ids (no ini key / default / behaviour change). No game.
F-tr: the Training and Player tabs (and their Player stats / Boss damage and Ki sub pages) are Training's own tabs now
(mod/training/menu/: tr_pages.h ItemsBase, tr_sub_pages.h, practice_stats_menu.h); Boss Rematch keeps uRoot. S25: Soul cores is Soul Cores' own tab (Nioh3SoulCores.dll), not a Boss Rematch page."""
from pathlib import Path
import re
import sys

root = Path(__file__).resolve().parents[1]
src = root.parent  # mod/: Boss Rematch sources live in bossrush/one/ + the feature folders (TASK #186944)
rd = lambda *p: src.joinpath(*p).read_text(encoding="utf-8", errors="replace")
sys.path.insert(0, str(Path(__file__).resolve().parent))
from rematch_src import FILES  # noqa: E402
rm = "\n".join(FILES.values())  # every row and page of the engine, for "is not there"
sp = rd("bossrush", "one", "menu", "sub_pages_menu.h")
pd = rd("bossrush", "one", "menu", "page_defaults_menu.h")
# Training's tab (F-tr)
tp = rd("training", "menu", "tr_pages.h")
tpd = rd("training", "menu", "tr_page_defaults.h")  # Training's defaults (Nioh3Training/tests/tr_page_defaults_test.cpp)
tsp = rd("training", "menu", "tr_sub_pages.h")
ps = rd("training", "menu", "practice_stats_menu.h")
trows = rd("training", "menu", "tr_rows_moved.h") + rd("training", "menu", "tr_pages_moved.h")
fails, checks = [], 0


def check(ok, msg):
    global checks
    checks += 1
    if not ok:
        fails.append(msg)


def block(page, text=None, opener="if (Pages().page == %s) {"):
    """Source of the ItemsBase block for one page: the page's 'if' up to its matching brace."""
    text = rm if text is None else text
    i = text.find(opener % page, text.find("int ItemsBase("))
    if i < 0:
        return None
    j, depth = text.index("{", i), 0
    for k in range(j, len(text)):
        depth += text[k] == "{"
        depth -= text[k] == "}"
        if depth == 0:
            return text[j:k + 1]
    return None


def tblock(page):  # Training's ItemsBase (tr_pages.h): 'if (p == uX) {'
    return block(page, tp, "if (p == %s) {")


# 1. Hub pages: no multi-row feature helper, no row loop. Allowed helpers carry their reason.
HUBS = ["uRoot", "uPracticeHub", "uPlayer", "uBossVitals"]  # uRoot: Boss Rematch; the other three: Training's tab
ALLOWED = {
    ("uPracticeHub", "PstAddHubRows"): "Time of day / Weather / Freeze / Step / Reset fight: session controls of different features",
    ("uPracticeHub", "RhythmAddRows"): "Boss rhythm (Beta): two settings, its switch and its difficulty",
    ("uBossVitals", "BvAddPage"): "the page's own feature (this boss's health and Ki)",
}
helper = re.compile(r"\b([A-Z][A-Za-z0-9]*Add[A-Za-z0-9]*(?:Rows|Page))\s*\(")
for hub in HUBS:
    b = block(hub) if hub == "uRoot" else tblock(hub)
    check(b is not None, "%s: page block not found in ItemsBase" % hub)
    if b is None:
        continue
    for name in helper.findall(b):
        check((hub, name) in ALLOWED, "%s lists %s() flat: a feature with 3+ settings needs its own page (sub_pages_menu.h)" % (hub, name))
    check(not re.search(r"\bfor\s*\(", b), "%s adds rows in a loop: move them to a feature page" % hub)
    ranges = "Sty|Sct|ScEq|ScOv|ScCore" + ("" if hub == "uPlayer" else "|Pst")  # Player settings shows the player's own stat rows itself (menu v4, ff3f37c34)
    check(not re.search(r"add\(kIt(%s)\w*Base" % ranges, b), "%s adds feature rows by id range" % hub)

# 2. Player and Boss health and Ki open the moved features.
pl = tblock("uPlayer") or ""
for row in ("PS_PLAYER_INF_KI", "PS_PLAYER_INF_NIN", "PS_PLAYER_INF_SOUL", "PS_DMG_DEALT", "PS_KI_DEALT", "PS_PLAYER_SPEED"):  # menu v4: on the page itself, no page below it
    check(pl.count("add(kItPstBase + %s)" % row) == 1, "Player lacks its row %s" % row)
check("SubAddOpenRow(add, kSubPlayerStats)" not in pl, "Player shows its stat rows twice: on the page and on a page below it")
check("SubAddOpenRow(add, kSubBossKi)" in (tblock("uBossVitals") or ""), "Boss health and Ki lacks the Boss damage and Ki open row")
check("if (SubAddPage(add)) { add(kItBack); return n; }" in rm, "sub pages must end with Back")
check("if (SubAddPage(add)) { add(kItBack); return add.n; }" in tp, "Training's sub pages must end with Back")
for gone in ("uPracticeHub", "uPlayer", "uBossVitals", "uPlayerStats", "uBossKi"):  # F-tr: one owner per tab
    check(not re.search(r"\b%s\b" % gone, rm + sp + pd), "%s is back in Boss Rematch: it is Training's tab" % gone)

# 3. Page ids unique across the add-on (a reused id would open the wrong page).
ids = {}
for f in [g for d in ("bossrush/one", "soul_cores", "practice", "style_meter", "boss_vitals", "training/menu") for g in (src / d).rglob("*.*")]:  # BR feature folders (TASK #186060, #186944)
    for name, val in re.findall(r"\b(u[A-Z]\w*)\s*=\s*(\d{3})\b", f.read_text(encoding="utf-8", errors="replace")):
        if name in ids and ids[name] != val:
            fails.append("page %s declared twice (%s, %s)" % (name, ids[name], val))
        ids[name] = val
vals = {}
for name, val in ids.items():
    check(val not in vals, "page id %s used by %s and %s" % (val, vals.get(val), name))
    vals[val] = name

# 4. Every sub page: table row (label, title, footer), a rows case and a page-defaults case.
pat = r"\{(u\w+), \"([^\"]+)\", \"([^\"]+)\",\s*\"([^\"]+)\"\}"
pages = [(sp, pd) + t for t in re.findall(pat, sp)] + [(tsp, tpd) + t for t in re.findall(pat, tsp)]
check(len(pages) == 2, "expected 2 sub pages (Player stats / Boss damage and Ki in Training; S25: Soul cores is its own tab), found %d" % len(pages))  # 2.0.28: no Style meter / Extra weapon slots (their own tabs)
for gone in ("uStyle", "uWeapons", "kSubStyle", "kSubWeapons", "PstAddStyleRows", "EwAddRows"):
    check(gone not in sp, "%s is back on a Boss Rematch page: Style Meter / Extra Weapons settings live only in their own tabs" % gone)
for owner, defaults, page, label, title, foot in pages:
    check(page in ids, "%s has no page id" % page)
    check(("if (p == %s)" % page) in owner, "%s lists no rows in SubAddPage" % page)
    check(page in defaults, "%s has no defaults to reset" % page)
    check(len(foot) > 20 and title, "%s needs a title and a footer" % page)

# 5. Moved rows keep their ids and helpers (behaviour, ini keys and defaults unchanged).
check("kItStyBase" not in ps and "Nioh3Training_StyleSet" not in ps, "2.0.28: no Style Meter rows in Boss Rematch (Style Meter tab)")
check("add(kItPstBase + PS_PLAYER_INF_KI)" in ps and "PS_PLAYER_SPEED" in ps, "player stat rows: same PS_* ids")
for gone in ("uSoulCores", "kSubSoulCores", "kItScForms", "SctAddCoreRows", "ScEqAddRows", "SctAddHubRow", "BR_SOULCORE"):
    check(gone not in sp, "%s is back on a Boss Rematch page: Soul Cores draws its own tab (S25, Nioh3SoulCores.dll)" % gone)
check("PstAddBossRows(add)" in tsp, "Boss damage and Ki page lists PstAddBossRows")
# human 2026-12-17: the Stone of Penance row's footer shows what the picked +value does (HP / Ki / damage, the game's own table),
# from the Training export Nioh3Training_SopEffect; display only, it fits the 240-char footer.
tr = (root.parent / "training" / "stone_penance_game.h").read_text(encoding="utf-8", errors="replace")
check("SopEffectLine(eff, sizeof eff);" in trows and 'TrainingExport("Nioh3Training_SopEffect")' in trows, "Stone of Penance footer lacks the effect line")
check("N3T_API int Nioh3Training_SopEffect(int v, char* buf, int n)" in tr, "Training lacks the Nioh3Training_SopEffect export")
check("SopWrite" not in tr.split("Nioh3Training_SopEffect", 1)[1], "the effect line must not write the game")
# human 2026-12-17: "higher level cannot be selected" -> the row goes up to the Stone's own max (5 / 7 / 9), not the offered record.
sh = (root.parent / "common" / "stone_penance.h").read_text(encoding="utf-8", errors="replace")
check("return SopKindMax(kind);" in sh, "Stone row must allow up to the Stone's own max, not the record")
check("limited to your record" not in trows, "Stone row still says it is limited to your record")

# "Fight options": one shared page (common/fight_options.h), one row that opens it in every boss mode, no copy of its rows in Boss Practice or Boss Match.
run = rd("common", "boss_run", "menu", "boss_rush_menu.h")
check("add(fightopt::kItOpen);" in (tblock("uPracticeHub") or ""), "Boss Practice lacks the Fight options row")
check(rm.count("add(fightopt::kItOpen);") == 1 and "fightopt::Rows(FightSet(), add);" in sp, "Boss Match lacks the Fight options row or its page")
check("add(kItRushFight);" in run and "fightopt::Rows(RushFightSet(), add)" in run, "the boss run lacks the Fight options row or its page")
rows = ps + tp + tsp
for one in ("PS_DMG_TAKEN", "PS_BOSS_SPEED", "PS_BOSS_NUMBERS", "PS_DARK_REALM"):
    check("add(kItPstBase + %s)" % one not in rows, "%s has a second row in Training: it is on Fight options" % one)

if fails:
    print("\n".join("FAIL " + f for f in fails))
    sys.exit(1)
print("menu sub-page rule (TASK #137249): %d checks PASS, %d hub pages flat-free, %d sub pages" % (checks, len(HUBS), len(pages)))
