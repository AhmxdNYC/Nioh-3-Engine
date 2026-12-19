// bossrush_hud.h - Boss Rush HUD, Boss Rematch side: the run -> N3RushHud (bossrush_hud_calc.h) -> Nioh3EngineFix_RushHud (looked up by
// name; EngineFix draws it into the game's frame, overlay/osd/rushhud.h). UI worker, every driver tick; nothing else draws the rush.
// Included by rematch.cpp inside its UI namespace (after bossrush_training.h, before bossrush_driver.h).
uint64_t g_rushSummaryUntil = 0;  // the end-of-run card shows until then (RushEnd)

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
void RushPublish(uint64_t now) {
    static N3RushHud h;  // UI worker only (5 KB)
    static bool shown = false;
    brush::HudInputs in;
    in.on = g_rushCfg.hud;
    in.pos = g_rushCfg.hudPos;
    in.summaryUntil = g_rushSummaryUntil;
    in.wait = g_rushWait;
    int kind = 0;
    if (g_rush.phase == brush::kFighting) {
        in.speedPct = RushSpeedNow(&kind);
        in.speedEvent = kind ? N3RushKindName(kind) : "";
    }
    const bool show = brush::FillHud(g_rush, now, in, h);
    if (!show && !shown) return;  // already hidden: nothing to send
    const N3RushHudSetFn f = RushHudExport();
    if (!f) return;
    f(show ? &h : nullptr);
    if (show != shown) Log("BossRush: HUD %s (%s, %s)", show ? "shown" : "hidden", h.mode == N3HUD_SUMMARY ? "end-of-run card" : "run", brush::HudPosName(g_rushCfg.hudPos));
    shown = show;
}
