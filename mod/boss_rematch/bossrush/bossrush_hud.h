// bossrush_hud.h - Boss Rush HUD, Boss Rematch side: the run -> N3RushHud (bossrush_hud_calc.h) -> Nioh3EngineFix_RushHud (looked up by
// name; EngineFix draws it into the game's frame, overlay/osd/rushhud.h). UI worker, every driver tick; nothing else draws the rush.
// Included by rematch.cpp inside its UI namespace (after bossrush_training.h, before bossrush_driver.h).
uint64_t g_rushSummaryUntil = 0;  // the end-of-run card shows until then (RushEnd)
std::atomic<int> g_rushCardHold{0};  // 2.0.16-test8: 1 while a run or its end card is up (Style Meter keeps its result cards: Nioh3BossRematch_RushResultHold)

N3RushHudSetFn RushHudExport() {
    static N3RushHudSetFn f = nullptr;
    static uint64_t nextTry = 0;
    const uint64_t now = Ms();
    if (!f && now >= nextTry) {  // EngineFix may load after us: retry every 2 s
        nextTry = now + 2000;
        if (HMODULE m = N3ModW(L"Nioh3EngineFix")) f = reinterpret_cast<N3RushHudSetFn>(GetProcAddress(m, N3RUSHHUD_EXPORT));
    }
    return f;
}
// 2.0.16-test8 dev-test text ([BossRush] RushDebugHud = 1 in Nioh3BossRematch.ini, default 0; read once): the run's lines here, then
// Training's live lines (Nioh3Training_RushDebug: boss HP / Ki, speed event, move cancels, player health modes)
const char* RushArenaName();  // bossrush_driver.h
bool RushDebugOn() {
    static int v = -1;
    if (v < 0) { v = IniInt(L"BossRush", L"RushDebugHud", 0) ? 1 : 0; Log("BossRush: RushDebugHud %d (dev-test text, left, mid-height)", v); }
    return v == 1;
}
void RushDebugFill(N3RushHud& h, uint64_t now) {
    const brush::Run& r = g_rush;
    const brush::Mods m = g_rushCfg.difficulty == brush::kDiffCustom ? g_rushCfg.mods : brush::DiffMods(g_rushCfg.difficulty);
    const brush::Entry* e = r.Current();
    int n = 0;
    auto line = [&](const char* fmt, auto... a) { if (n < N3RUSHHUD_DBG_LINES) snprintf(h.dbg[n++], sizeof h.dbg[0], fmt, a...); };
    line("RUSH DEBUG %.28s | %s | arena %.24s | %s | %llus", r.label.c_str(), r.diff.c_str(), RushArenaName(), brush::PhaseName(r.phase),
         (unsigned long long)(r.Elapsed(now) / 1000));
    line("boss %d/%d %.40s", r.cur + 1, r.Total(), e ? e->name.c_str() : "-");
    line("tier: %s | health %d%% dmg %d%% (+%d/boss) base spd %d%% (+%d/boss) cancel %d%%/%dms", brush::ModeName(g_rushCfg.mode), m.v[brush::kMHpPct], m.v[brush::kMDmgPct], m.v[brush::kMMomDmg],
         m.v[brush::kMBaseSpd], m.v[brush::kMMomSpd], m.v[brush::kMCancelChance], m.v[brush::kMCancelCd]);
    using Fn = int (*)(char*, int);
    static Fn f = nullptr; static bool tried = false;
    if (!f && !tried) { tried = true; f = (Fn)TrainingExport("Nioh3Training_RushDebug"); }
    char t[640] = "";
    if (f) f(t, sizeof t); else snprintf(t, sizeof t, "Nioh3Training_RushDebug missing (older Nioh3Training)");
    for (char* p = t; *p && n < N3RUSHHUD_DBG_LINES;) { char* q = strchr(p, '\n'); if (q) *q = 0; line("%s", p); if (!q) break; p = q + 1; }
    h.nDbg = n;
}
void RushPublish(uint64_t now) {
    static N3RushHud h;  // UI worker only (5 KB)
    static bool shown = false;
    RushRecTick(now);  // Boss Rush records (bossrush_records.h): follow the run, record it once it is done
    brush::HudInputs in;
    in.on = g_rushCfg.hud;
    in.pos = g_rushCfg.hudPos;
    in.summaryUntil = g_rushSummaryUntil;
    in.wait = g_rushWait;
    in.note = RushRecNote();
    int kind = 0;
    if (g_rush.phase == brush::kFighting) {
        in.speedPct = RushSpeedNow(&kind);
        in.speedEvent = kind ? N3RushKindName(kind) : "";
    }
    bool show = brush::FillHud(g_rush, now, in, h);
    g_rushCardHold.store(brush::RushCardHold(g_rush, now, g_rushSummaryUntil) ? 1 : 0);
    if (RushDebugOn() && (g_rush.Active() || show)) { RushDebugFill(h, now); if (!show) { h.mode = N3HUD_RUN; show = true; } }
    if (!show && !shown) return;  // already hidden: nothing to send
    const N3RushHudSetFn f = RushHudExport();
    if (!f) return;
    f(show ? &h : nullptr);
    if (show != shown) Log("BossRush: HUD %s (%s, %s)", show ? "shown" : "hidden", h.mode == N3HUD_SUMMARY ? "end-of-run card" : "run", brush::HudPosName(g_rushCfg.hudPos));
    shown = show;
}
