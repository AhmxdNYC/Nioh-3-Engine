// bossrush_mods.h - Boss Rush -> the Combat tool (combat_abi.h): the Rush modifiers config (mods_set / mods_info, N3RushCfg) and the
// boss Ki bar colours (kibar_tint). Was bossrush_training.h (Training's RushSet / RushInfo / RushKiColors exports) inside Boss Rematch.
// No Combat tool = the difficulty runs stock (the Difficulty row says why).
// Included by the mod's .cpp (bossrush/bossrush.cpp, roguelike/roguelike.cpp) inside namespace bossrush (after bossrush_state.h).
// ---- Rush modifiers -> Combat (speed events, health, damage, momentum, move cancelling) ----
// The config of the current boss is sent at once and then every second while a run is on (the tool drops it after N3RUSH_LEASE_MS
// without a refresh); the run's end (any reason) sends "off". Default difficulty sends nothing (stock).
bool RushModsSupported() { return g_combat && g_combat->mods_set; }
// test12 (user 02:47): the boss Ki bar colours (Combat draws them). -1 = no Combat tool.
int RushKiColorsGet() { return g_combat && g_combat->kibar_tint ? g_combat->kibar_tint(BR_ID, -1) : -1; }
int RushKiColorsSet(int on) { return g_combat && g_combat->kibar_tint ? g_combat->kibar_tint(BR_ID, on ? 1 : 0) : -1; }
// B8 (audit M23): the boss Ki bar colours are Boss Rush's own setting (ki_colors= in Nioh3BossRush_lists.txt, edited on the Boss Rush
// tab only). Combat only draws them: Boss Rush pushes its value whenever they differ (a change, a run start, every second of a run).
// Never set yet = on (the default the colours always had).
int RushKiColorsWant() {
    if (g_rushCfg.kiColors < 0) {
        g_rushCfg.kiColors = 1;
        RushSave();
        Log(BR_LOG ": Ki bar colours ON (default; " BR_NAME "'s own setting from now on)");
    }
    return g_rushCfg.kiColors;
}
void RushKiColorsSync() {
    const int want = RushKiColorsWant(), cur = RushKiColorsGet();
    if (cur >= 0 && cur != want) { RushKiColorsSet(want); Log(BR_LOG ": Ki bar colours %s sent to the Combat tool", want ? "ON" : "OFF"); }
}
// The boss rhythm (common/boss_rhythm.h): Boss Rush always has it, Roguelike's boss run only when the player wants it. A run keeps what it began with.
bool RushRhythmWant();          // bossrush_nopicks.h / the mod's .cpp, as the next two
void RushRhythmSet(bool on);
const char* RushRhythmHelp();
bool g_rushRhythm = true;       // the run's (RushBegin)
bool RushRhythm() { return g_rush.phase == brush::kIdle ? RushRhythmWant() : g_rushRhythm; }
bool RushFieldUsed(int f) { return RushRhythm() || f == brush::kMHpPct || f == brush::kMDmgPct || f == brush::kMMomDmg || f == brush::kMBaseSpd; }  // a value of the difficulty that counts
int RushSteadySpeed() { return g_rushCfg.difficulty == brush::kDiffCustom ? g_rushCfg.mods.v[brush::kMBaseSpd] : rhythm::SpeedOf(g_rushCfg.difficulty); }
std::string RushDiffText() {    // the run's difficulty on the HUD and the end card
    return std::string(brush::DiffName(g_rushCfg.difficulty)) + (BR_CARDS && rhythm::Has(RushRhythm(), g_rushCfg.difficulty) ? std::string(", ") + rhythm::kShort : std::string());
}
bool g_rushModsSent = false;
uint64_t g_rushModsAt = 0;
int g_rushModsBoss = -1;
uint32_t g_rushSeed = 1;
void RushPickOnBoss(N3RushCfg& c);  // bossrush_picks.h: the cards' part of the boss
void RushModsSend(bool on, uint64_t now) {
    if (!RushModsSupported()) return;
    N3RushCfg c;
    std::memset(&c, 0, sizeof c);
    if (on) c = brush::BuildRushCfgMode(g_rushCfg.mods, g_rush.cur, g_rushSeed, g_rushCfg.mode);  // test11: the Modifiers filter
    if (on && !RushRhythm()) { c = brush::BuildRushCfg(g_rushCfg.mods, g_rush.cur, g_rushSeed); rhythm::Off(c, RushSteadySpeed()); }
    if (on) RushPickOnBoss(c);
    static uint64_t kiSyncAt = 0;
    if (on && now - kiSyncAt >= 1000) { kiSyncAt = now; RushKiColorsSync(); }  // B8: Boss Rush's own Ki bar colour setting, once a second in a run
    if (!on || !c.on) {
        if (g_rushModsSent) { g_combat->mods_set(BR_ID, nullptr); g_rushModsSent = false; Log(BR_LOG ": modifiers off"); }
        return;
    }
    if (g_rushModsSent && g_rushModsBoss == g_rush.cur && now - g_rushModsAt < 1000) return;
    const int ok = g_combat->mods_set(BR_ID, &c);
    if (!g_rushModsSent || g_rushModsBoss != g_rush.cur)
        Log(BR_LOG ": modifiers %s for boss %d/%d (%s, %s: chance %d %%, health %d %%, Ki %d %%, damage %d %%, speed base %d %%, decide frame %d %%)", ok ? "set" : "REFUSED",
            g_rush.cur + 1, g_rush.Total(), g_rush.diff.c_str(), brush::ModeName(g_rushCfg.mode), c.chancePct, c.hpPct, c.kiPct, c.dmgPct, c.basePct, c.recoveryPct);
    g_rushModsSent = ok != 0;
    g_rushModsBoss = g_rush.cur;
    g_rushModsAt = now;
}
// the live boss speed / event for the overlay (0 = unknown or no event)
int RushSpeedNow(int* kind) {
    int pct = 100, k = 0;
    if (!g_combat || !g_combat->mods_info || !g_combat->mods_info(&pct, &k)) { *kind = 0; return 0; }
    *kind = k;
    return pct;
}
bool g_rushLastHere = false;  // the current boss was requested with the in-place swap / summon
