// bossrush_style.h - Boss Rush end card's Style line: the Style Meter's "stylemeter" service (../shared/abi/stylemeter_abi.h; bound with the
// tools, bossrush_tools.h ToolsBind) -> bossrush_style_calc.h (one final style score and one rank for the whole run) -> HudInputs.style.
// The Style Meter keeps its fight results itself, so this is the same with Training on or off; no Style Meter = no line (rule 4 combo).
// Worker only (RushPublish).
// Included by bossrush.cpp inside namespace bossrush (after bossrush_hud.h, which declares RushStyleTick and calls it from RushPublish).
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
    if (g_styleMeter && g_styleMeter->fight_log) {
        log.size = sizeof log;
        // the run: the state only (no fight copies); the card: the fights after the run's baseline
        if (g_styleMeter->fight_log(active || !g_rushStyle.armed ? 0xFFFFFFFFu : g_rushStyle.base, &log) >= 0) cur = &log;
    }
    if (rose) {
        brush::StyleRunStart(g_rushStyle, cur);
        Log("BossRush: final style score %s (Style Meter %s, last fight #%u)", cur ? "tracked" : "not tracked", !cur ? "missing" : !cur->on ? "off" : !cur->rating ? "on, result card off" : "on",
            cur ? cur->lastSeq : 0u);
    }
    if (active) { brush::StyleRunTick(g_rushStyle, cur); return ""; }
    char now_[96];
    brush::StyleLine(g_rushStyle, cur, g_styleMeter ? g_styleMeter->grade_run : nullptr, g_rush.Cleared(), g_rush.outcome == brush::kCleared, now - g_rush.tEnd, now_, sizeof now_);
    if (strcmp(now_, line)) { Log("BossRush: end card style line: \"%s\"", now_); snprintf(line, sizeof line, "%s", now_); }
    return line;
}
