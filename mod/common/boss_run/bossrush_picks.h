// bossrush_picks.h - Boss Rush "Run picks": the shared cards (common/run_cards_game.h) in a Boss Rush run. Here: what they ask of the run, the run code, when a
// pick is due (RushPickHold: the next boss waits, and the time does not count), and the boss's part through the difficulty's config (bossrush_mods.h).
// Included by the mod's .cpp (bossrush/bossrush.cpp, roguelike/roguelike.cpp) inside namespace bossrush (after bossrush_hud.h, before bossrush_driver.h).
// The mod gives RcOwnAsk / RcOwnGet before it: his own build is read once at the start of the run, then only cards it can use are offered.
// Only with BR_CARDS 1; without cards: bossrush_nopicks.h.
#include "../run_cards_game.h"
bool RcActive() { return g_rush.Active(); }
bool RcFighting() { return g_rush.phase == brush::kFighting; }
int RcFight() { return g_rush.cur; }
std::string RcWhere(int fight) { return "fight " + std::to_string(fight + 1) + "/" + std::to_string(g_rush.Total()); }
bool RcFoePart() { return RushModsSupported(); }
void RcFoeSoon() { g_rushModsAt = 0; }
bool RcTripBusy() { return RushTripBusy(); }
bool RcCanPress() { return RushCardCanPress(); }
int RcFreeHealth() { return CantDieGet(); }

// ---- the code ----
int g_pkNext = 0;        // the code the next run gets when none is fixed (shown in the menu, so its random bosses can be shown)
int g_pkStart = 0;       // the code of the run that is about to begin
bool g_pkFixed = false;  // this run's code was a fixed one
int RushPickCode() {
    if (g_rushCfg.pickCode) return g_rushCfg.pickCode;
    if (!g_pkNext) g_pkNext = RunCardsNewCode();
    return g_pkNext;
}
uint32_t RushPickShuffle() { return g_rushCfg.picks ? brush::PickHash((uint32_t)RushPickCode(), 1) : 0; }  // the random runs' draw; 0 = not ours
void RushPickArm(int code) { g_pkStart = code; if (code == g_pkNext) g_pkNext = 0; }                         // Start / Fight again
void RushPickArmAgain() { RushPickArm(g_pk.code); }
std::string RushPickTag() { return g_rush.Active() ? brush::PickRecTag(g_pk.on, g_pkFixed ? g_pk.code : 0) : brush::PickRecTag(g_rushCfg.picks, g_rushCfg.pickCode); }
std::string RushPickEnd(const char* style) { return g_rush.phase == brush::kDone ? brush::PickEndLine(g_pk, style) : std::string(style ? style : ""); }

// ---- the names bossrush.cpp, the HUD and the menu use ----
std::string RushPickList() { const std::string s = RunCardsList(true); return s.size() < sizeof(N3RushHud{}.picks) ? s : RunCardsList(); }  // too many cards for both: the names alone
bool RushPickUp() { return g_pkUp; }  // bossrush_hud.h: the HUD waits (the same layer)
int g_pkOwnTries = 0;     // left to ask for his build; -1 = asked, the answer is on its way
uint64_t g_pkOwnAt = 0;
void RushPickOwn(uint64_t now) {
    if (!g_pkOwnTries || now - g_pkOwnAt < 250) return;
    g_pkOwnAt = now;
    if (!g_pk.on || !g_rush.Active()) { g_pkOwnTries = 0; return; }
    if (g_pkOwnTries > 0) { g_pkOwnTries = RcOwnAsk() ? -1 : g_pkOwnTries - 1; return; }
    n3run::PickOwn own;
    if (!RcOwnGet(&own)) return;
    g_pkOwnTries = 0;
    if (own.known) g_pk.own = own;
    Log(BR_LOG ": his build %s", own.known ? "read: only cards it can use are offered" : "could not be read: every card is offered");
}
void RushPickTick(uint64_t now) { RunCardsTick(now); RushPickOwn(now); }
bool RushPickTake(int i) { return RunPickTake(i); }
void RushPickWon(int fight, uint64_t splitMs) { RunCardsWon(fight, splitMs); }
void RushPickDied(int fight) { RunCardsDied(fight); }
void RushPickOnBoss(N3RushCfg& c) { if (g_pk.on) brush::PickOnBoss(c, brush::PickSum(g_pk, g_rush.cur)); }

// ---- the pick ----
constexpr uint64_t kRushPickDropMs = 5000;  // with no overlay there is no menu either: the run goes on without the pick
uint64_t g_pkHoldAt = 0;
void RushPickClose() { RunPickClose(); g_pkHoldAt = 0; }
// true = the next boss waits for the pick. Its time counts for nobody: not for the run, not for the boss.
bool RushPickHold(uint64_t now) {
    brush::Run& r = g_rush;
    if (!g_pk.on || r.phase != brush::kQueued || r.cur < 1 || g_pk.done >= r.cur) return false;
    if (r.readyAt > now + brush::kBetweenMs - 1200) return true;  // the kill first
    if (!brush::PickOpen(g_pk)) {
        const brush::PickHabit habit = PkHabit();
        if (!brush::PickWays(g_pk, r.cur, g_pkCan, &habit)) { Log(BR_LOG ": no pick before fight %d: not enough cards on this game version (0x%X)", r.cur + 1, g_pkCan); return false; }
        g_pkHoldAt = now;
        RunPickOpened(now);
        RunPickLog(r.cur);
    }
    const uint64_t dt = now - g_pkHoldAt;
    g_pkHoldAt = now;
    r.held += dt; r.segT0 += dt; r.readyAt = now + 1500;
    char next[96];
    snprintf(next, sizeof next, "Next: %.60s  (%d of %d)", r.e[(size_t)r.cur].name.c_str(), r.cur + 1, r.Total());
    return RunPickStep(now, r.cur, next, kRushPickDropMs);
}
void RushPickBegin() {
    const int code = g_pkStart ? g_pkStart : RushPickCode();
    RunCardsBegin(g_rushCfg.picks, code, false);
    g_pkHoldAt = 0;
    g_pkFixed = g_pk.on && g_rushCfg.pickCode == g_pk.code;
    g_pkStart = 0;
    if (!g_pk.on) return;
    g_pkOwnTries = 40; g_pkOwnAt = 0;
    g_rushSeed = brush::PickHash((uint32_t)g_pk.code, 2);  // the boss's speed changes come from the code too
    Log(BR_LOG ": run picks on, code %05d%s", g_pk.code, g_rushCfg.pickCode ? " (fixed)" : "");
}
