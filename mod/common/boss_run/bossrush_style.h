// bossrush_style.h - the end card's Style line: the Style Meter's "stylemeter" service (../../shared/abi/stylemeter_abi.h) -> bossrush_style_calc.h (one final style score and one rank for the whole run) -> HudInputs.style.
// The Style Meter keeps its fight results itself, so this is the same with Training on or off; no Style Meter = no line (rule 4 combo).
// Worker only (RushPublish).
// Included by the mod's .cpp (bossrush/bossrush.cpp, roguelike/roguelike.cpp) inside namespace bossrush (after bossrush_hud.h, which declares RushStyleTick and calls it from RushPublish).
// The mod's .cpp says whether the player has the combo on, RushStyleIsOn: N3ComboIsOn with the names of its Combo= line as text.
bool RushStyleIsOn(uint64_t now);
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
    static N3ComboSlot slot;
    const N3StyleMeterSvc* const there = static_cast<const N3StyleMeterSvc*>(N3SlotBind(&slot, g_core, N3_STYLEMETER_SVC, 1, now));
    const N3StyleMeterSvc* const meter = RushStyleIsOn(now) ? there : nullptr;  // switched off: as without the meter
    if (N3_SVC_HAS(meter, N3StyleMeterSvc, result_hold)) meter->result_hold(1);  // one card at a time: the run's own
    const N3SmFightLog* cur = nullptr;
    if (meter && meter->fight_log) {
        log.size = sizeof log;
        // the run: the state only (no fight copies); the card: the fights after the run's baseline
        if (meter->fight_log(active || !g_rushStyle.armed ? 0xFFFFFFFFu : g_rushStyle.base, &log) >= 0) cur = &log;
    }
    if (rose) {
        brush::StyleRunStart(g_rushStyle, cur);
        Log(BR_LOG ": final style score %s (Style Meter %s, last fight #%u)", cur ? "tracked" : "not tracked", !cur ? "missing, or its combo is off" : !cur->on ? "off" : !cur->rating ? "on, not rating" : "on",
            cur ? cur->lastSeq : 0u);
    }
    if (active) { brush::StyleRunTick(g_rushStyle, cur); return ""; }
    char now_[96];
    brush::StyleLine(g_rushStyle, cur, meter ? meter->grade_run : nullptr, g_rush.Cleared(), g_rush.outcome == brush::kCleared, now - g_rush.tEnd, now_, sizeof now_);
    if (strcmp(now_, line)) { Log(BR_LOG ": end card style line: \"%s\"", now_); snprintf(line, sizeof line, "%s", now_); }
    return line;
}
