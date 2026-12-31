"""Source check: the lost round boss, the death choice, x100 and Shift + P are wired where they have to be (the rules: orphan_rules_test.c, death_mode_test.c, dmg_boost_test.c)."""
import pathlib, sys
M = pathlib.Path(__file__).resolve().parents[2]
src = lambda n: (M / n).read_text(encoding="utf-8")
ses, spn, bhk, pump, nof, prc, sm = (src(n) for n in ("training/training_session.h", "training/training_spawn.h", "training/boss_ai/boss_hotkeys_game.h",
    "training/training_pump.h", "training/training_nofinisher.h", "practice/practice_stats_game.h", "stylemeter/stylemeter.c"))
cut = lambda s, a, b: s[s.index(a):s.index(b, s.index(a))]
close, stop, tick = cut(ses, "static void TrainAgainClose(", "\n}\n"), cut(ses, "static void TrainStop(", "\n}"), cut(ses, "static void TrainTick(", "\n}\n")
adj, ki = cut(nof, "static void TrHpAdjust(", "\n}\n"), cut(prc, "static void TrKiAdjust(", "\n}\n")
checks = [
    ("the session's boss is remembered", "g_sess_h = r; g_sess_chr = g_sp.id;" in spn),
    ("taken back before the round is cleared", close.index("OrphanTrack(") < close.index("TrainClear2(why, 1)")),
    ("the boss keys take him back", bhk.index('OrphanTrack("boss key")') < bhk.index('"No Training boss: summon one first"')),
    ("the watch's exception is logged", "SPAWN watch: exception" in pump),
    ("a normal death is asked first, then the grace, then beaten", tick.index("DM_DIED") < tick.index("RetryGraceIgnore(") < tick.index("g_tr.beaten = 1;")),
    ("nothing of a stopped session goes on", tick.index("TrainBeatenTick(now);") < tick.index("if (!g_tr.active) return;\n    KillFadeDue();")),
    ("a stopped session forgets the death", "g_tr_died = 0" in stop and ses.count("memset(&g_tr, 0, sizeof g_tr);") == ses.count("memset(&g_tr, 0, sizeof g_tr); g_tr_died = 0; g_sess_h = 0;") == 2),
    ("x100 before the floors that keep a boss alive", adj.index("DmgxScale(") < adj.index("BvHpDmgFloor(") and ki.index("DmgxScaleKi(") < ki.index("BvKiDmgFloor(")),
    ("the scores are told before they look", "ki_add(N3CB_PRE, 90, TrKiPre" in pump and "ki_add(N3CB_PRE, 100, SmKiPre" in sm and sm.count("N3CB_HIT_NO_SCORE") == 2),
    ("x100 is never saved", "DamageBoost" not in "".join(l for l in (bhk + nof + prc).splitlines() if "Profile" in l)),
]
for n, ok in checks: print(("ok   " if ok else "FAIL ") + n)
sys.exit(any(not ok for _, ok in checks))
