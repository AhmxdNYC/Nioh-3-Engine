"""user 2026-12-25: 'I'm in the Fire phase tab and still don't see a 6-hit option'.
The Move list COMBO rows used item ids 0xF5000+ = the Boss Rush ids (kItRushStart 0xF5000 ..
kItRushArenaPick + kMaxRows): UiFillRow asks RushRowText before UiFillRowMoveList, so the Boss Rush code
claimed every COMBO row and it was never drawn as a combo. This test keeps the combo ids out of every other
menu item id / range and keeps the combo rows at the top of their page (right after the state / phase rows,
before the moves) for a boss whose move list is game data only (Rodrigo chr 478923: no hand data)."""
import re, sys, pathlib
ROOT = pathlib.Path(__file__).resolve().parents[3]
BR = ROOT / "mod" / "boss_rematch"
fails = []
def check(cond, msg):
    if not cond: fails.append(msg)

src = {p: p.read_text(encoding="utf-8", errors="replace") for p in list(BR.rglob("*.h")) + list(BR.rglob("*.cpp"))}
allsrc = "\n".join(src.values())
ml = (BR / "menu" / "move_list_menu.h").read_text(encoding="utf-8")
rush = (BR / "menu" / "boss_rush_menu.h").read_text(encoding="utf-8")
rules = (ROOT / "mod" / "shared" / "boss_phase_rules.h").read_text(encoding="utf-8")
remat = (BR / "rematch.cpp").read_text(encoding="utf-8")

base = int(re.search(r"constexpr int kItMlComboBase = (0x[0-9A-Fa-f]+)", ml).group(1), 16)
table = rules[rules.index("kBprCombos[] = {"):rules.index("enum { BPR_COMBO_N")]
ncombo = len(re.findall(r'^\s*\{\d+, "', table, re.M))
check(ncombo >= 8, f"kBprCombos has {ncombo} rows (expected the 8 Rodrigo combos)")
lo, hi = base, base + ncombo

# every named menu id: none may sit inside the combo range
for m in re.finditer(r"\b(kIt\w+)\s*=\s*(0x[0-9A-Fa-f]+)", allsrc):
    name, v = m.group(1), int(m.group(2), 16)
    if name == "kItMlComboBase": continue
    check(not (lo <= v < hi), f"{name} = 0x{v:X} is inside the COMBO ids 0x{lo:X}..0x{hi:X}")

# the Boss Rush range (IsRushItem: kItRushStart .. kItRushArenaPick + kMaxRows)
rs = int(re.search(r"kItRushStart = (0x[0-9A-Fa-f]+)", rush).group(1), 16)
ap = int(re.search(r"kItRushArenaPick = (0x[0-9A-Fa-f]+)", rush).group(1), 16)
mr = int(re.search(r"constexpr int kMaxRows = (\d+)", remat).group(1))
check(hi <= rs or lo >= ap + mr, f"COMBO ids 0x{lo:X}..0x{hi:X} overlap Boss Rush 0x{rs:X}..0x{ap + mr:X} (RushRowText claims them first)")
check("static_assert(kItMlComboBase >= kItRushLast" in rush, "compile-time guard against the Boss Rush overlap is missing")

# other open-ended ranges asked before UiFillRowMoveList: sub pages, style scores, extra weapons
for name, size in (("kItSubOpenBase", 16), ("kItScoreBossBase", 256 + 0x400), ("kItEwPosBase", 16), ("kItMoveBase", 0x10000)):
    m = re.search(rf"\b{name}\s*=\s*(0x[0-9A-Fa-f]+)", allsrc)
    if m:
        v = int(m.group(1), 16)
        check(hi <= v or lo >= v + size, f"COMBO ids overlap {name} range 0x{v:X}..0x{v + size:X}")

# page order: state row, phase row, combo rows of this page, then the moves (top of the page)
blk = remat[remat.index("if (g_uiPages.page == uMoveList) {  // user 2026-12-23 v2: Shift + M Move list"):]
blk = blk[:blk.index("return n;")]
i_state, i_phase = blk.find("add(kItMlState)"), blk.find("add(kItMlPhase)")
i_combo, i_moves = blk.find("add(kItMlComboBase + k)"), blk.find("add(kItMoveBase +")
check(0 <= i_state < i_phase < i_combo < i_moves, "Move list page order must be state, phase, COMBO rows, moves")
check("c->page == g_mlPage" in blk[i_combo - 200:i_combo], "COMBO rows must be filtered by the shown page")
# not gated on hand data: no AUTOMOVES / hand-data condition around the combo rows
check(not re.search(r"hand|Auto", blk[max(0, i_combo - 200):i_combo]), "COMBO rows must not depend on hand move data (Rodrigo is game data only)")

# Rodrigo: Fire phase page (MS_LOW) and Regular page (MS_REG) both have combos, incl. the 6-hit fire combo
rows = re.findall(r'^\s*\{(\d+), "([^"]+)", (MS_\w+),', table, re.M)
fire = [n for c, n, p in rows if c == "478923" and p == "MS_LOW"]
reg = [n for c, n, p in rows if c == "478923" and p == "MS_REG"]
check(any("6-hit fire combo" in n for n in fire), f"6-hit fire combo not on Rodrigo's Fire phase page: {fire}")
check(len(fire) >= 4 and len(reg) >= 4, f"Rodrigo combos: fire {len(fire)} regular {len(reg)}")

# the draw path asks the move list before the Boss Rush rows would ever see these ids (ids are disjoint anyway)
check("MlLogCombos();" in ml, "the per-page combo log line is missing")

if fails:
    print("FAIL move_list_combo_rows_offline:"); [print("  -", f) for f in fails]; sys.exit(1)
print(f"OK move_list_combo_rows_offline: COMBO ids 0x{lo:X}..0x{hi:X} ({ncombo} combos) clear of every menu id; "
      f"Rodrigo Fire phase {len(fire)} / Regular {len(reg)} combo rows at the top of the page")
