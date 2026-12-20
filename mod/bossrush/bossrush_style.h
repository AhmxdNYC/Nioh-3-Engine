// bossrush_style.h - Boss Rush end card's Style line: Nioh3StyleMeter_FightLog + Nioh3StyleMeter_GradeRun (looked up
// by name in the Style Meter DLL, ../../shared/sm_fight_log_abi.h) -> bossrush_style_calc.h (one final style score and one rank for the
// whole run) -> HudInputs.style. The Style Meter keeps its fight results itself, so
// this is the same with Training on or off; no Style Meter (or an older one without the log) = no line (rule 4 combo). Worker only (RushPublish).
// Included by bossrush.cpp inside namespace bossrush (after bossrush_hud.h, which declares RushStyleTick and calls it from RushPublish).
N3SmGradeRunFn g_rushStyleGrade = nullptr;  // Nioh3StyleMeter_GradeRun: the run's rank by the meter's own rules (found with the log)
N3SmFightLogFn RushStyleExport() {
    static N3SmFightLogFn f = nullptr;
    static uint64_t nextTry = 0;
    const uint64_t now = Ms();
    if (!f && now >= nextTry) {  // the Style Meter may load after us: retry every 2 s
        nextTry = now + 2000;
        HMODULE m = GetModuleHandleA("Nioh3StyleMeter.dll");
        if (!m) m = N3ModA("Nioh3StyleMeter");
        N3SmFightLogFn lf = m ? reinterpret_cast<N3SmFightLogFn>(GetProcAddress(m, N3SMFIGHTLOG_EXPORT)) : nullptr;
        N3SmGradeRunFn gf = m ? reinterpret_cast<N3SmGradeRunFn>(GetProcAddress(m, N3SMGRADERUN_EXPORT)) : nullptr;
        if (lf && gf) {  // both or neither: a meter without the grader cannot rank the run (no line)
            f = lf; g_rushStyleGrade = gf;
            Log("BossRush: Style Meter fight log + run grader found (%s, %s): the end card shows the run's final style score", N3SMFIGHTLOG_EXPORT, N3SMGRADERUN_EXPORT);
        }
    }
    return f;
}
brush::StyleRun g_rushStyle;
// the Style line for this tick ("" = none). Reads the meter only while a run is live or its end card is up.
const char* RushStyleTick(uint64_t now) {
    static N3SmFightLog log;  // UI worker only (9 KB)
    static char line[96];
    static bool was = false;
    const bool active = g_rush.Active();
    const bool card = g_rush.phase == brush::kDone && now < g_rushSummaryUntil;
    const bool rose = active && !was;
    was = active;
    if (!active && !card) return "";
    const N3SmFightLog* cur = nullptr;
    if (const N3SmFightLogFn f = RushStyleExport()) {
        log.size = sizeof log;
        // the run: the state only (no fight copies); the card: the fights after the run's baseline
        if (f(active || !g_rushStyle.armed ? 0xFFFFFFFFu : g_rushStyle.base, &log) >= 0) cur = &log;
    }
    if (rose) {
        brush::StyleRunStart(g_rushStyle, cur);
        Log("BossRush: final style score %s (Style Meter %s, last fight #%u)", cur ? "tracked" : "not tracked", !cur ? "missing or without the fight log" : !cur->on ? "off" : !cur->rating ? "on, result card off" : "on",
            cur ? cur->lastSeq : 0u);
    }
    if (active) { brush::StyleRunTick(g_rushStyle, cur); return ""; }
    char now_[96];
    brush::StyleLine(g_rushStyle, cur, g_rushStyleGrade, g_rush.Cleared(), g_rush.outcome == brush::kCleared, now - g_rush.tEnd, now_, sizeof now_);
    if (strcmp(now_, line)) { Log("BossRush: end card style line: \"%s\"", now_); snprintf(line, sizeof line, "%s", now_); }
    return line;
}
