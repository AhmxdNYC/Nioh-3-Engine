"""Offline (#106936, human #92460;  2026-12-21 'all bosses'): the open-world list is re-enabled LOCALLY behind
[Rematch] AllBossRoutes (default 0). OpenWorld() needs a catalogue 'reach' AND summonChr; with the key at 0 every reach is
cleared at load, so the rows stay greyed exactly as when the list was parked. The old raw-warp FieldArrive path is no longer
used by the menu (it failed when streaming did not re-centre, #89480): field rows go through Training's FightNowChr."""
import pathlib, re, sys
root = pathlib.Path(__file__).resolve().parents[1]
core = (root / ".." / "boss_rematch" / "rematch_core.h").read_text(encoding="utf-8", errors="replace")
rm = (root / ".." / "boss_rematch" / "rematch.cpp").read_text(encoding="utf-8", errors="replace")
fail = []
if not re.search(r"bool OpenWorld\(\) const \{ return route == kX && reach && summonChr; \}", core):
    fail.append("OpenWorld() must require reach and summonChr")
if 'IniInt(L"Rematch", L"AllBossRoutes", 0) == 0' not in rm:
    fail.append("[Rematch] AllBossRoutes must default to 0 (new feature off by default)")
i = rm.find("void ExecField(int row, const Snap& s) {")
body = rm[i:i + 3000] if i >= 0 else ""
if "Nioh3Training_FieldArrive" in body: fail.append("ExecField must not use the raw-warp FieldArrive any more")
if "Nioh3Training_FightNowChr" not in body: fail.append("ExecField field rows go through Training's FightNowChr")
i = rm.find("bool ActOpenWorld(int row) {")
if i < 0 or "ReachDlcRefusal" not in rm[i:i + 1200]: fail.append("ActOpenWorld must run the fail-closed DLC check")
if fail:
    print("\n".join("FAIL: " + f for f in fail)); sys.exit(1)
print("PASS open-world / all bosses: gated by AllBossRoutes (default 0), Training arena route, fail-closed DLC check")
