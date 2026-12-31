// bossrush_reset.h - the run's settings back to their defaults, for "Reset this mod" and "Reset this page" (shared/abi/reset_abi.h). Not the player's own list of bosses
// and not his run code. The settings are the worker's: another thread leaves a wish, the next pass does it.
// Included by the mod's .cpp (bossrush/bossrush.cpp, roguelike/roguelike.cpp) inside namespace bossrush (after menu/boss_rush_menu.h, before bossrush_page_ui.h).
const N3Reset* RushReset();  // the mod's .cpp
std::atomic<bool> g_rushResetAsk{false};
int RushHudDiffer() {
    const brush::Settings d;
    const brush::HudPlace p = RushPlace(), q;
    return (g_rushCfg.hud != d.hud) + (g_rushCfg.hudPos != d.hudPos) + (p.x != q.x) + (p.y != q.y) + (p.scale != q.scale);
}
int RushDiffer() {
    if (!g_rushCfgLoaded || g_rushResetAsk.load()) return 0;  // not read yet, or on its way
    const brush::Settings d;
    return RushHudDiffer() + (g_rushCfg.preset != d.preset) + (g_rushCfg.difficulty != d.difficulty) + !g_rushCfg.arenaBoss.empty() + (g_rushCfg.mode != d.mode) +
           (g_rushCfg.kiColors == 0) + (!BR_CARDS && g_rushCfg.picks);  // cards are what Roguelike's run is
}
int RushHudReset() {
    const brush::Settings d;
    g_rushCfg.hud = d.hud;
    g_rushCfg.hudPos = d.hudPos;
    RushPlace();
    g_rushPlace = brush::HudPlace{};
    RushPlaceSave();
    return RushSave() ? 0 : 1;
}
void RushResetTick() {  // the worker, every pass
    RushLoad();
    if (!g_rushResetAsk.load()) return;
    const brush::Settings d;
    g_rushCfg.preset = d.preset;
    g_rushCfg.difficulty = d.difficulty;
    g_rushCfg.mods = d.mods;
    g_rushCfg.arenaBoss.clear();
    g_rushCfg.mode = d.mode;
    g_rushCfg.kiColors = 1;  // shipped ON (RushKiColorsWant)
    if (!BR_CARDS) g_rushCfg.picks = d.picks;
    Log(BR_LOG ": settings reset to the defaults%s", RushHudReset() ? " (NOT saved)" : "");
    RushKiColorsSync();
    g_rushResetAsk = false;
}
// One of the run's own pages: rows only where something can be reset
int RushPageDiffer(int page) { return page == uRushFight || page == fightopt::kPage ? fightopt::Differ(RushFightSet()) : page == uRushHud ? RushHudDiffer() : -1; }
int RushPageReset(int page) { return page == uRushFight || page == fightopt::kPage ? fightopt::Reset(RushFightSet()) : page == uRushHud ? RushHudReset() : 0; }
