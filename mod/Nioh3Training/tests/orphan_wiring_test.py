# user 2026-12-25: the missed-round-boss fix is wired where the Rodrigo log needs it (source check, offline).
import pathlib, sys
R = pathlib.Path(__file__).resolve().parents[2] / "training"
def src(n): return (R / n).read_text(encoding="utf-8")
act, ses, spn, bhk, pump = src("training_actors.h"), src("training_session.h"), src("training_spawn.h"), src("boss_ai/boss_hotkeys_game.h"), src("training_pump.h")
checks = [
    ("WatchTick handle fallback", "OrphanWatchFallbackDue(GetTickCount() - g_watch_t0)" in act and "i == forced" in act),
    ("WatchTick safe handle read", "ActorHandleSafe(cur[i]) == g_watch_id" in act),
    ("session handle remembered", "g_sess_h = r; g_sess_chr = g_sp.id;" in spn),
    ("OrphanTrack before the round clear", ses.index('OrphanTrack("round reset")') < ses.index("TrainClear2(why, 1); PlayerRecoverFull();")),
    ("retry grace before the beaten branch", ses.index("RetryGraceIgnore(g_tr.beaten") < ses.index("else if (ph == PH_BEATEN) {")),
    ("boss keys take the orphan back", 'OrphanTrack("boss key")' in bhk and bhk.index('OrphanTrack("boss key")') < bhk.index('"No Training boss: summon one first"')),
    ("Stand still key answers outside a session", "k == BHK_STILL ||" in bhk and "Stand still works in a Boss Match" in bhk),
    ("watch exception logged", "SPAWN watch: exception" in pump),
]
bad = [n for n, ok in checks if not ok]
for n, ok in checks: print(("ok   " if ok else "FAIL ") + n)
sys.exit(1 if bad else 0)
