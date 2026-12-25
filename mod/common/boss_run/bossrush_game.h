// bossrush_game.h - Boss Rush, game side: the requests a run makes and the signals it follows, each through a tool (bossrush_tools.h).
// Inside Boss Rematch these were its request queue (Post kReqFight / kReqHere / kReqRushTravel, ExecDirect / ExecHere / ExecRushTravel),
// its gates (Snap / Gates / RushHereGate) and its fight counters (fight::g_ends / g_fights / g_active, the cover's DEAD read).
//   Post(kind, row)  : kReqFight = the Trips tool's native Fight now (the run's first boss in its own arena; with g_arenaOnlyRow, the
//                      arena only), kReqHere = the boss in the run's arena (Trips rush_fight: Fight now's transition and in-place swap at
//                      the arena's poses; on a build without the swap, the Bosses tool's summon where the player stands), kReqRushTravel =
//                      the Trips tool's travel to the run's arena (with its first boss when g_rushTravelBossRow is set). Only with the
//                      player verified in the run's arena for kReqHere (brush::InRunArena). Refusals: g_refusals / g_last.
//   RushArenaTick    : samples "the player is in the run's arena" (running mission + position, common/world_read.h) every 250 ms.
//   wins / deaths    : the Bosses tool's boss-mode end / player-died / slot DEAD, the Trips tool's "swapped boss dead" bit and losses.
// Included by the mod's .cpp (bossrush/bossrush.cpp, roguelike/roguelike.cpp) inside namespace bossrush (after bossrush_mods.h).
enum ReqKind : uint32_t { kReqNone = 0, kReqFight = 6, kReqHere = 15, kReqRushTravel = 16 };
std::atomic<uint32_t> g_refusals{0}, g_fightStarts{0};
SRWLOCK g_lock = SRWLOCK_INIT;
char g_last[200] = "";  // the last refusal (g_lock)
std::atomic<int> g_arenaOnlyRow{-1};  // the next kReqFight goes to this arena with no boss ('Train in this arena')
std::atomic<int> g_rushArenaRow{-1};  // the run's arena (set by the driver while a run is on); -1 = none
std::atomic<int> g_rushInArena{0};    // 1 = the player is in it (sampled every 250 ms)
std::atomic<bool> g_rushArenaAnyMission{false};  // the run went there with the rush travel (in-place swap: the running mission stays the old one)
std::atomic<uint32_t> g_rushTravelPosted{0};
std::atomic<int> g_rushTravelBossRow{-1};  // the run's boss the next trip places on arrival; -1 = arena only
std::atomic<bool> g_rushWatch{false};      // a run's boss is starting / fighting (the driver's deaths count then)
brush::SlotFight g_slotFight, g_ownFight;  // natives + ours (no boss-mode counters) / this run's own summons (FightNow)
int g_rushSlot = 0;                        // the Bosses tool slot of a plain summon (no in-place swap on this build); 0 = none

void Refuse(const char* why) {
    AcquireSRWLockExclusive(&g_lock);
    snprintf(g_last, sizeof g_last, "%s", why ? why : "?");
    ReleaseSRWLockExclusive(&g_lock);
    g_refusals.fetch_add(1);
    Log(BR_LOG ": request refused: %s", why ? why : "?");
}
void Result(const char* what) { Log(BR_LOG ": %s", what); }

// ---- Trips tool signals ----
uint32_t TripsCounter(int id) { const int v = g_trips && g_trips->counter ? g_trips->counter(id) : 0; return v > 0 ? (uint32_t)v : 0u; }
int ReturnInfo() { return g_trips && g_trips->state ? g_trips->state() : -1; }  // N3TRIPS_ST_* (1/2/4/8/16 = the old Training ReturnInfo export)
// a trip is still on its way: the loading screen is up or the player is not released yet
bool RushTripBusy() { const int ri = ReturnInfo(); return ri > 0 && (ri & (N3TRIPS_ST_PENDING | N3TRIPS_ST_RUNNING)); }
// a trip the tool refused later on its game-thread tick is one refusal here too (its reason: last_refusal)
uint32_t g_tripRefSeen = 0;
bool g_tripRefInit = false;
void TripsRefusalTick() {
    if (!g_trips) return;
    const uint32_t n = TripsCounter(N3TRIPS_CN_REFUSALS);
    if (!g_tripRefInit || !g_rush.Active()) { g_tripRefInit = true; g_tripRefSeen = n; return; }  // only the run's own trips count
    if (n == g_tripRefSeen) return;
    g_tripRefSeen = n;
    char w[160] = "the Trips tool refused the trip";
    if (g_trips->last_refusal) g_trips->last_refusal(w, (int)sizeof w);
    Refuse(w);
}
// ---- Bosses tool signals (monotonic counters; 0 while the capability is not on this build) ----
uint32_t BossCounter(int kind, uint32_t cap) { return g_bosses && (g_bosses->caps & cap) && g_bosses->counter ? g_bosses->counter(kind) : 0u; }
uint32_t BossModeEnds() { return BossCounter(N3_BEV_BOSSMODE_END, N3_BOSSES_CAP_BOSSMODE); }
uint32_t BossModeStarts() { return BossCounter(N3_BEV_BOSSMODE_START, N3_BOSSES_CAP_BOSSMODE); }
bool BossFightActive() { return g_slotFight.active; }  // a native HUD boss or our own summon stands alive (FightNow, every driver tick)
uint32_t PlayerDeaths() { return BossCounter(N3_BEV_PLAYER_DIED, N3_BOSSES_CAP_PLAYERDIED); }
// fights started: a swap / native Fight now that placed a boss (Trips), or our plain summon (local)
uint32_t FightsStarted() { return TripsCounter(N3TRIPS_CN_FIGHTS) + g_fightStarts.load(); }
// the plain summon's boss is dead (the in-place swap reports its own: ReturnInfo bit 2)
bool RushSlotDead() {
    if (!g_rushSlot || !g_bosses || !g_bosses->slot_info) return false;
    N3BossInfo bi{};
    bi.size = sizeof bi;
    return g_bosses->slot_info(g_rushSlot, &bi) && bi.state == N3_BS_DEAD;
}
// death detection for the run: the player's native DEAD edge (Bosses) or the Trips tool's rush-fight losses
bool RushDeathsSeen() { return (g_bosses && (g_bosses->caps & N3_BOSSES_CAP_PLAYERDIED)) || g_trips; }
int TripsSessions() { return (int)TripsCounter(N3TRIPS_CN_SESSIONS); }
int TripsTravelRefused() { return (int)TripsCounter(N3TRIPS_CN_TRAVEL_REF); }
int TripsLosses() { return (int)TripsCounter(N3TRIPS_CN_LOSSES); }
// a new run starts full (Trips version 13; elixirs and ammo from 14 on); on = false: the run is over before he could take it
void TripsRefill(bool on) { if (N3_SVC_HAS(g_trips, N3TripsApi, refill) && g_trips->refill) g_trips->refill(BR_ID, on); }
// Fight again goes through the Trips tool (version 14): it answers with again_take(), and then the run starts over. false = no tool, or an older one
bool TripsFightAgain(const char* why) { return N3_SVC_HAS(g_trips, N3TripsApi, fight_again) && g_trips->fight_again && g_trips->fight_again(BR_ID, why) != 0; }
void TripsFlowEnd(const char* why) { if (g_trips && g_trips->flow_end) g_trips->flow_end(why); }
bool RushPracticeOn();  // the mod's .cpp: a Practice session runs (its idle boss is no fight, a run may begin beside it)

// ---- where the player is (common/world_read.h) ----
bool RushInArenaNow(int arenaRow, const N3World& w) {
    if (arenaRow < 0 || (size_t)arenaRow >= g_rows.size()) return false;
    return brush::InRunArena(g_rows[(size_t)arenaRow], w.missionOk != 0, w.mission, w.posOk != 0, w.pos, g_rushArenaAnyMission.load());
}
void RushArenaTick(ULONGLONG t) {  // game thread (Core tick), or the worker on a loader without ticks
    static ULONGLONG next = 0;
    const int ar = g_rushArenaRow.load();
    if (ar < 0) { g_rushInArena.store(0); return; }
    if (t < next) return;
    next = t + 250;
    N3World w;
    N3WorldRead(&w);
    g_rushInArena.store(RushInArenaNow(ar, w) ? 1 : 0);
}

// ---- gates ----
// a trip of this kind can start now (the Trips tool's gate: loading, paused, no save, a trip running, a native request pending,
// a Picture Scroll ...); nullptr = yes. Online play and co-op are not refused here.
const char* Gates(uint32_t tripFlags) {
    if (const char* why = RushToolsWhy()) return why;
    static char why[160];
    why[0] = 0;
    if (g_trips->can_start && !g_trips->can_start(tripFlags, why, (int)sizeof why)) return why[0] ? why : "not now";
    return nullptr;
}
// The gate of a run's boss in the run's arena (kReqHere): the trip gate for the in-place swap, no trip still running, and not inside
// another boss fight (a Practice session's idle boss is no fight: the swap replaces it). A multi-boss roster is the
// Bosses tool's: its native rows stay alive (BossFightActive) until the last one dies; no lookup into Training.
const char* RushHereGate() {
    if (const char* why = Gates(N3TRIP_F_SWAP_ONLY)) return why;
    const int st = ReturnInfo();
    if (st > 0 && (st & (N3TRIPS_ST_PENDING | N3TRIPS_ST_RUNNING | N3TRIPS_ST_RETURNING))) return "a trip is still running";
    if (BossFightActive() && !RushPracticeOn()) return "in a boss fight";
    return nullptr;
}

// ---- requests ----
void RushReq(N3TripReq& q, uint32_t boss, uint32_t arena, uint32_t flags) {
    std::memset(&q, 0, sizeof q);
    q.size = sizeof q;
    q.flags = flags;
    q.mode = N3TRIP_BOSS_RUSH;
    q.boss_mission = boss;
    q.arena_mission = arena;
    snprintf(q.owner, sizeof q.owner, BR_ID);
}
void ExecHere(int row) {
    if (row < 0 || (size_t)row >= g_rows.size() || !g_rows[(size_t)row].missionId || g_rows[(size_t)row].route == rcore::kE) { Refuse("no boss to summon here"); return; }
    if (const char* why = RushHereWhy(row)) { Refuse(why); return; }
    const int ar = g_rushArenaRow.load();
    N3World w;
    N3WorldRead(&w);
    if (!RushInArenaNow(ar, w)) { Refuse("the player is not in the run's arena"); return; }  // never summon elsewhere
    const uint32_t m = g_rows[(size_t)row].missionId;
    if (g_trips->caps & N3TRIPS_CAP_SWAP) {  // Fight now's own transition and the in-place arena swap at the run arena's poses
        N3TripReq q;
        RushReq(q, m, g_rows[(size_t)ar].missionId, 0);
        const int rc = g_trips->rush_fight(&q);
        Log(BR_LOG ": arena swap (Fight now transition) %s (0x%X) in the run's arena %s -> %d", g_rows[(size_t)row].name, m, g_rows[(size_t)ar].id, rc);
        if (!rc) { char why[160] = "the Trips tool refused the summon"; if (g_trips->last_refusal) g_trips->last_refusal(why, (int)sizeof why); Refuse(why); return; }
        g_rushSlot = 0;
    } else {  // no in-place swap on this build: the Bosses tool's summon where the player stands (its HP bar, cleaned up after death)
        N3SpawnReq q{};
        q.size = sizeof q;
        q.id = m;
        q.flags = N3_SP_BAR | N3_SP_AUTOCLEAN;
        snprintf(q.owner, sizeof q.owner, BR_ID);
        const int slot = g_summon->spawn(&q);
        Log(BR_LOG ": summon %s (0x%X) in the run's arena %s -> slot %d", g_rows[(size_t)row].name, m, g_rows[(size_t)ar].id, slot);
        if (slot <= 0) { char why[160] = "the Bosses tool refused the summon"; if (g_summon->last_why) g_summon->last_why(why, (int)sizeof why); Refuse(why); return; }
        g_rushSlot = slot;
        g_fightStarts.fetch_add(1);
    }
    Result("boss summoned in the run's arena");
}
// The run's arena trip (kReqRushTravel): the Trips tool's travel: Fight now's loading screen, fade, same-world warp or cross-world switch,
// the arena hold and settle, with no boss (or the run's first boss placed on arrival) and no Training session. The driver sees it end
// through ReturnInfo (no swap running) and the arena check.
void ExecRushTravel(int row) {
    const int boss = g_rushTravelBossRow.exchange(-1);
    if (row < 0 || (size_t)row >= g_rows.size() || !g_rows[(size_t)row].missionId) { Refuse("no arena row"); return; }
    if (const char* why = RushTravelWhy()) { Refuse(why); return; }
    const bool withBoss = boss >= 0 && (size_t)boss < g_rows.size();
    const uint32_t bm = withBoss ? g_rows[(size_t)boss].missionId : 0;
    N3TripReq q;
    RushReq(q, bm, g_rows[(size_t)row].missionId, 0);
    const int rc = g_trips->travel(&q);
    Log(BR_LOG ": travel to %s (0x%X)%s%s -> %d", g_rows[(size_t)row].id, g_rows[(size_t)row].missionId, withBoss ? " with its first boss " : " (arena only)",
        withBoss ? g_rows[(size_t)boss].name : "", rc);
    if (!rc) { char why[160] = "the Trips tool refused the trip"; if (g_trips->last_refusal) g_trips->last_refusal(why, (int)sizeof why); Refuse(why); return; }
    g_rushSlot = 0;
    g_rushTravelPosted.fetch_add(1);
    Result(withBoss ? "travelling to the run's arena with its boss" : "travelling to the run's arena");
}
// The native Fight now (kReqFight): the boss's own arena, or with g_arenaOnlyRow the arena only
void ExecFight(int row) {
    const int arenaOnly = g_arenaOnlyRow.exchange(-1);
    if (const char* why = CanArena(row)) { Refuse(why); return; }
    const Row& r = g_rows[(size_t)row];
    N3TripReq q;
    RushReq(q, r.missionId, 0, (arenaOnly == row ? N3TRIP_F_ARENA_ONLY : 0) | N3TRIP_F_NATIVE_ONLY);
    q.start_point = r.fightStart;
    const int rc = g_trips->fight_now(&q);
    Log(BR_LOG ": Fight now %s (0x%X)%s -> %d", r.name, r.missionId, arenaOnly == row ? " (arena only, no boss)" : "", rc);
    if (!rc) { char why[160] = "the Trips tool refused Fight now"; if (g_trips->last_refusal) g_trips->last_refusal(why, (int)sizeof why); Refuse(why); return; }
    g_rushSlot = 0;
    Result(arenaOnly == row ? "travelling to the run's arena (no boss)" : "Fight now started");
}
// one request, run at once on the Boss Rush worker (every tool call is any-thread; the tools queue their game work themselves)
bool Post(uint32_t kind, int row, const char* label) {
    Log(BR_LOG ": request %s (row %d)", label ? label : "?", row);
    if (kind == kReqHere) ExecHere(row);
    else if (kind == kReqRushTravel) ExecRushTravel(row);
    else if (kind == kReqFight) ExecFight(row);
    else return false;
    return true;
}

// ---- the trip's loading screen label (the run's name, boss k of N, the arena) ----
void TripLabelRush(int bossRow, int arenaRow, const std::string& run, int cur, int total) {
    if (!g_trips || !g_trips->label) return;
    N3TripLabel l{};
    l.size = sizeof l;
    l.version = N3TRIPLABEL_VERSION;
    l.mode = N3TRIP_BOSS_RUSH;
    if (bossRow >= 0 && (size_t)bossRow < g_rows.size()) { l.bossMission = g_rows[(size_t)bossRow].missionId; snprintf(l.boss, sizeof l.boss, "%s", g_rows[(size_t)bossRow].name); }
    if (arenaRow >= 0 && (size_t)arenaRow < g_rows.size()) { l.arenaMission = g_rows[(size_t)arenaRow].missionId; snprintf(l.arena, sizeof l.arena, "%s", g_rows[(size_t)arenaRow].name); }
    l.index = bossRow >= 0 ? cur + 1 : 0;
    l.total = total;
    snprintf(l.run, sizeof l.run, "%s", run.c_str());
    snprintf(l.what, sizeof l.what, "%s", BR_NAME);
    g_trips->label(&l);
}

// ---- the fight signals (bossrush_fight_calc.h): the game's boss-mode counters through the Bosses tool, else its slot table ----
brush::FightSignals FightNow() {
    const bool bossMode = g_bosses && (g_bosses->caps & N3_BOSSES_CAP_BOSSMODE);
    int nAlive = 0, nDead = 0, oAlive = 0, oDead = 0;
    if (g_bosses && g_bosses->slots) {
        static N3BossInfo bi[32];
        for (N3BossInfo& b : bi) b.size = sizeof b;
        const int n = g_bosses->slots(bi, 32);
        for (int i = 0; i < n && i < 32; ++i) {
            const bool native = bi[i].kind == N3_BK_NATIVE, own = bi[i].kind == N3_BK_SPAWNED && !strcmp(bi[i].owner, BR_ID);
            const bool alive = bi[i].state == N3_BS_ALIVE || bi[i].state == N3_BS_LOADING, dead = bi[i].state == N3_BS_DEAD;
            if (native) { nAlive += alive; nDead += dead; }
            else if (own) { oAlive += alive; oDead += dead; }
        }
    }
    g_ownFight.Step(oAlive, oDead);
    g_slotFight.Step(nAlive + oAlive, nDead + oDead);
    return brush::PickFight(bossMode, BossModeStarts(), BossModeEnds(), nAlive, g_slotFight, g_ownFight);
}
