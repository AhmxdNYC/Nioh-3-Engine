// bossrush_training.h - Boss Rush -> Nioh3Training: the Rush modifiers config (Nioh3Training_RushSet / RushInfo, ../shared/rush_abi.h)
// and the arena "Where I'm standing" check (Nioh3Training_Summon / CanSummon). Every export by name: an older Training = stock / own arena.
// Included by rematch.cpp inside its UI namespace (with the other bossrush_*.h, before menu/boss_rush_menu.h).
// ---- Rush modifiers -> Nioh3Training (speed events, health, damage, momentum, move cancelling) ----
// The config of the current boss is sent at once and then every second while a run is on (Training drops it after N3RUSH_LEASE_MS
// without a refresh); the run's end (any reason) sends "off". Default difficulty sends nothing (stock).
using RushSetFn = int (*)(const N3RushCfg*);
using RushInfoFn = int (*)(int*, int*);
RushSetFn RushSetExport() { static RushSetFn f; static int tries; if (!f && tries < 50) { ++tries; f = (RushSetFn)TrainingExport("Nioh3Training_RushSet"); } return f; }
bool RushModsSupported() { return RushSetExport() != nullptr; }
bool g_rushModsSent = false;
uint64_t g_rushModsAt = 0;
int g_rushModsBoss = -1;
uint32_t g_rushSeed = 1;
void RushModsSend(bool on, uint64_t now) {
    const RushSetFn f = RushSetExport();
    if (!f) return;
    N3RushCfg c;
    std::memset(&c, 0, sizeof c);
    if (on) c = brush::BuildRushCfg(g_rushCfg.mods, g_rush.cur, g_rushSeed);
    if (!on || !c.on) {
        if (g_rushModsSent) { f(nullptr); g_rushModsSent = false; Log("BossRush: modifiers off"); }
        return;
    }
    if (g_rushModsSent && g_rushModsBoss == g_rush.cur && now - g_rushModsAt < 1000) return;
    const int ok = f(&c);
    if (!g_rushModsSent || g_rushModsBoss != g_rush.cur)
        Log("BossRush: modifiers %s for boss %d/%d (%s: chance %d %%, health %d %%, damage %d %%, speed base %d %%, decide frame %d %%)", ok ? "set" : "REFUSED",
            g_rush.cur + 1, g_rush.Total(), g_rush.diff.c_str(), c.chancePct, c.hpPct, c.dmgPct, c.basePct, c.recoveryPct);
    g_rushModsSent = ok != 0;
    g_rushModsBoss = g_rush.cur;
    g_rushModsAt = now;
}
// Training's live boss speed / event for the overlay (0 = unknown or no event)
int RushSpeedNow(int* kind) {
    static RushInfoFn f; static int tries;
    if (!f && tries < 50) { ++tries; f = (RushInfoFn)TrainingExport("Nioh3Training_RushInfo"); }
    int pct = 100, k = 0;
    if (!f || !f(&pct, &k)) { *kind = 0; return 0; }
    *kind = k;
    return pct;
}

bool RushHereSupported() { return TrainingExport("Nioh3Training_Summon") && TrainingExport("Nioh3Training_CanSummon"); }
const char* RushHereWhy(int row) {
    if (!RushHereSupported()) return "needs a newer Nioh3Training";
    if (row < 0 || (size_t)row >= g_rows.size() || !g_rows[(size_t)row].missionId || g_rows[(size_t)row].route == rcore::kE) return "not a summonable boss";
    using CanFn = int (*)(uint32_t);
    if (!((CanFn)TrainingExport("Nioh3Training_CanSummon"))(g_rows[(size_t)row].missionId)) return "Training cannot summon it outside its arena";
    return nullptr;
}
bool g_rushLastHere = false;  // the current boss was requested with summon-here (a refusal then falls back to its own arena)
int g_rushOwnOnly = -1;       // run index that must use its own arena (summon-here was refused for it)
