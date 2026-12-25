// rm_reach.cpp - the bosses no mission of the list belongs to: see rm_reach.h. The trip, the saves, the loading screen, the boss and the way home are the
// Trips tool's, as in a Boss Rush of one boss. The Battlefield of Carnage is the game's own: its fight, its rewards, its way home.
#include "rm_reach.h"
#include "reach_calc.h"
#include "rematch.h"
#include "rm_attempt.h"
#include "rm_calls.h"
#include "rm_fight.h"
#include "rm_rows.h"
#include "rm_say.h"
#include "rm_warp.h"

namespace addon {
namespace rematch {
namespace {
reach::Run g_run;
std::atomic<int> g_runRow{-1};
int g_world = -1;
float g_at[4] = {};
std::atomic<int> g_reachState{reach::kOff}, g_overRow{-1}, g_askRow{-1};
ULONGLONG g_askAt = 0;
const Row* RowOf(int row) { return row >= 0 && (size_t)row < Rows().size() ? &Rows()[(size_t)row] : nullptr; }
uint32_t BossCount(int kind, uint32_t cap) {
    const auto* b = (const N3BossesApi*)N3ToolGet(N3_BOSSES_SVC, 1, N3_BOSSES_DLL);
    return b && (b->caps & cap) && b->counter ? b->counter(kind) : 0u;
}
int WorldNow() { int stage = 0; return StageWorld(&stage); }
reach::In InNow() {
    reach::In i = {};
    const N3TripsApi* t = BrTrips();
    i.trip = t ? t->state() : -1;
    if (t) {
        i.sessions = t->counter(N3TRIPS_CN_SESSIONS); i.bossRefused = t->counter(N3TRIPS_CN_TRAVEL_REF);
        i.losses = t->counter(N3TRIPS_CN_LOSSES); i.refusals = t->counter(N3TRIPS_CN_REFUSALS);
    }
    i.begins = BossCount(N3_BEV_BOSSMODE_START, N3_BOSSES_CAP_BOSSMODE); i.ends = BossCount(N3_BEV_BOSSMODE_END, N3_BOSSES_CAP_BOSSMODE);
    i.deaths = BossCount(N3_BEV_PLAYER_DIED, N3_BOSSES_CAP_PLAYERDIED);
    const Snap s = ReadSnap();
    i.player = s.player; i.loading = s.st[2] != 0;
    float p[4];
    if (g_run.st > reach::kComing && s.player && !i.loading && PlayerPos(p)) {
        const float x = p[0] - g_at[0], z = p[2] - g_at[2];
        i.away = WorldNow() != g_world || x * x + z * z > 12000.f * 12000.f;  // 120 m
    }
    return i;
}
}  // namespace

bool ReachRow(int row) { const Row* r = RowOf(row); return r && r->reach != rcore::kNoReach; }
const char* CanReach(int row) {
    const Row* r = RowOf(row);
    if (!r) return "boss row unavailable";
    if (r->reach == rcore::kNoReach) return r->reason[0] ? r->reason : "no route";
    if (!BrTripsBossTrips()) return "needs the Arena Trip tool of this version";
    if (r->reach != rcore::kReachCarnage) return DlcLockForRow(row);
    if (!(BrTripsCaps() & N3TRIPS_CAP_CARNAGE)) return "the Battlefield of Carnage is not in this game version";
    return N3CarnageDlcWhy(r->reachAt, OwnsDlcBit(8), OwnsDlcBit(9));
}
bool ReachFighting() { return g_reachState.load() == reach::kFighting; }
int ReachRunRow() { const int st = g_reachState.load(); return st == reach::kComing || st == reach::kFighting ? g_runRow.load() : -1; }
int ReachOverRow() { return g_overRow.load(); }
void ExecReach(int row) {
    const Row* r = RowOf(row);
    if (const char* why = CanReach(row)) return Refuse(why);
    char why[160] = "";
    if (r->reach == rcore::kReachCarnage) {
        N3CarnageReq q = {};
        q.size = sizeof q; q.floor = r->reachAt; q.target = 6;
        snprintf(q.owner, sizeof q.owner, "BossMatches");
        if (!BrTripsCarnage(q)) { BrTripsLastRefusal(why, sizeof why); return Refuse(why); }
        Log("Rematch: %s: Battlefield of Carnage, floor %d, its Floor Boss (seed %07X)", r->id, q.floor, q.seed);
        Result("%s: started on Carnage floor %d", r->name, q.floor);
        return;
    }
    reach::Run next;
    reach::Begin(next, InNow());
    if (!BrTripsBossTrip(r->summonChr, r->reach == rcore::kReachArena ? (uint32_t)r->reachAt : 0u)) { BrTripsLastRefusal(why, sizeof why); return Refuse(why); }
    g_run = next; g_runRow = row; g_overRow.store(-1); g_reachState.store(reach::kComing);
    if (r->reach == rcore::kReachArena) Log("Rematch: %s: trip to him (character %u) in the arena of mission 0x%X", r->id, r->summonChr, r->reachAt);
    else Log("Rematch: %s: trip to him (character %u) at his own place", r->id, r->summonChr);
}
bool ReachAgain(const char* via) {
    const int row = g_overRow.load();
    if (row < 0) return false;
    if (BrTripsFightAgain(via)) g_askRow.store(row);  // the tool says when (ReachTick)
    else Post(kReqFight, row, via);
    return true;
}
void ReachTick() {
    const ULONGLONG t = Ms();
    const int over = g_overRow.load(), asked = g_askRow.load();
    if (over >= 0 || asked >= 0) {
        if (over >= 0) BrTripsAgainOffer();  // Fight again of any other menu or key means this fight
        if (asked < 0) g_askAt = 0;
        else if (!g_askAt) g_askAt = t;
        const int row = asked >= 0 ? asked : over;
        if (BrTripsAgainTake()) { g_askRow.store(-1); Post(kReqFight, row, "fight again"); }
        else if (g_askAt && t - g_askAt > 10000) { g_askRow.store(-1); g_askAt = 0; }
    }
    if (g_run.st == reach::kOff) return;
    const reach::Event e = reach::Step(g_run, InNow(), t);
    g_reachState.store(g_run.st);
    if (e == reach::kNothing) return;
    const bool wasOver = g_overRow.exchange(g_run.st == reach::kOver ? g_runRow.load() : -1) >= 0;
    const char* const name = RowName(g_runRow);
    static const char* const kSay[] = {"", "the fight is on", "it did not start", "he could not be placed there", "won", "lost", "the player is gone"};
    Log("Rematch: %s: %s", name, kSay[e]);
    if (e == reach::kStarted) { PlayerPos(g_at); g_world = WorldNow(); return; }
    if (e == reach::kGone && wasOver) return;  // it was over already
    BrTripsFlowEnd(e == reach::kWon ? "Cleared" : e == reach::kLost ? "Defeated" : "Ended");
    if (e == reach::kWon) { ToastF(cGreen, 6000, "One boss: %s defeated", name); Result("%s defeated", name); }
    else if (e == reach::kLost) { ToastF(cOrange, 6000, "One boss: %s won", name); Result("%s won", name); }
    else if (e == reach::kNotStarted) {
        char why[160] = "";
        BrTripsLastRefusal(why, sizeof why);
        Result("%s did not start: %s", name, why[0] ? why : "no reason given");
    } else if (e == reach::kBossRefused) {
        ToastF(cOrange, 8000, "One boss: %s could not be placed there. Taking you back.", name);
        Result("%s could not be placed there", name);
        BrTripsReturnHome();
    }
}
}  // namespace rematch
}  // namespace addon
