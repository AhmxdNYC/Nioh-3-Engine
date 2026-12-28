// trips_save_cover.h - the entry loading screen from the click on: while the game saves before a trip (trips_saves.h, a run's copy in trips_run_game.h, a
// Picture Scroll arena in trips_scroll_game.h), and until the trip's own loading screen or the game's takes over. Nothing new is drawn and the save is not
// touched: this only looks at where the start is, every tick, so every way out (refused, called off, a load, the title) takes the screen down by itself.
// The game must run on for the save, so the player still stands in the world: the pad is kept from the game, and a hit shows the game again.
// Game thread: ScTick. The watch thread: ScWatch. Test: tests/trips_saves_test.c, tests/trips_run_test.c.
#pragma once
enum { SC_MAX_MS = 90000, SC_NATIVE_MS = 8000, SC_LINGER_MS = 500, SC_DEAD_MS = 3000 };
enum { SCW_NO = 0, SCW_TRIP, SCW_RUN, SCW_ARENA };
static struct { int done; uint32_t t0, tGo, tLoad; volatile uint32_t beat; TsState hit; } g_sc;

static int ScWaits(N3TripReq* r, int* call) {  // what waits for its save now
    int w = SCW_NO;
    AcquireSRWLockShared(&g_sv_mx);
    if (SvStarting()) { w = SCW_TRIP; *r = g_svs.req; *call = g_svs.call; }
    ReleaseSRWLockShared(&g_sv_mx);
    if (w) return r->flags & N3TRIP_F_NO_COVER ? SCW_NO : w;
    if (g_rn_st == RN_SAVE || g_rn_st == RN_SECOND || g_rn_st == RN_COPY) return SCW_RUN;
    return g_sa_st == SA_WANTED || g_sa_st == SA_SAVING ? SCW_ARENA : SCW_NO;
}
static void ScOff(const char* why) { if (!g_sc_up) return; g_sc_up = 0; EntryLs(0, why); TsPad(0); }
static void ScOn(int w, const N3TripReq* r, int call, uint32_t now) {
    if (g_el.on || EntryCoverHeld() || ReturnActive()) return;  // another screen is up
    TpCoverEnsure(1);
    if (!ScreenCan()) return;
    if (w == SCW_TRIP) {  // the two lines the trip's own screen will have
        const uint32_t arena = call == SVC_BOSS ? (r->arena_mission ? r->arena_mission : TP_BOSS) : r->arena_mission ? r->arena_mission : r->boss_mission;
        const uint32_t boss = call == SVC_BOSS ? TP_BOSS : r->flags & N3TRIP_F_ARENA_ONLY ? 0 : r->boss_mission;
        ArenaRow* const rb = boss ? FindRow(boss) : 0; ArenaRow* const ra = FindRow(call == SVC_FIGHT && boss ? boss : arena);
        TripOwnSet(call == SVC_BOSS ? N3TRIP_BOSS_MATCH : call == SVC_FIGHT ? r->mode : N3TRIP_BOSS_RUSH, boss, call == SVC_FIGHT && boss ? boss : arena, "waits for its save");
        EntryLsOpen(call == SVC_RUSH && rb ? rb : ra, "the game saves first");
    } else {
        snprintf(g_el.title, sizeof g_el.title, "Loading Picture Scroll"); snprintf(g_el.stage, sizeof g_el.stage, "%s", w == SCW_RUN ? g_rn.arenaName : g_sar.name);
        EntryLsShow("the game saves first");
    }
    if (!g_el.on) return;
    g_sc_up = 1; g_sc.t0 = now; g_sc.tGo = g_sc.tLoad = 0; TsBegin(&g_sc.hit, now);
}
static void ScTickIn(void) {
    N3TripReq r; int call = 0; const uint32_t now = GetTickCount();
    const int w = ScWaits(&r, &call);
    g_sc.beat = now;
    if (!w) g_sc.done = 0;
    if (!w && !g_sc_up) return;
    uint8_t st[5] = {0}; const uint8_t* gs = GameState(); const int gm = gs && SgCopy(st, gs, sizeof st), loading = !gm || st[2];
    if (w) {
        if (loading || st[3] || st[4] || !PlayerChar()) { ScOff("a menu, a load or no player"); return; }  // a menu he has opened: he must see it, the save waits as well
        if (!g_sc_up && !g_sc.done) ScOn(w, &r, call, now);
        if (!g_sc_up) return;
    } else {  // begun, and no screen of the trip took over: the mission's own load comes in a moment. Everything else is over
        if (!g_sc.tGo) g_sc.tGo = now ? now : 1;
        if (loading && !g_sc.tLoad) g_sc.tLoad = now ? now : 1;
        if (!TpNativeRunning() || now - g_sc.tGo > SC_NATIVE_MS || (g_sc.tLoad && now - g_sc.tLoad > SC_LINGER_MS)) { ScOff(g_sc.tLoad ? "the game's own load" : "no trip"); return; }
    }
    uint64_t hp = 0, mx = 0; if (!loading) ActorHp(PlayerChar(), &hp, &mx);
    const int hit = TsStep(&g_sc.hit, now, 0, hp);
    if (hit == TS_HIT || now - g_sc.t0 > SC_MAX_MS) { g_sc.done = 1; ScOff(hit == TS_HIT ? "the player was hit" : "90 s limit"); return; }
    TsPad(1);
}
static void ScTick(void) { __try { ScTickIn(); } __except (EXCEPTION_EXECUTE_HANDLER) { Log("SAVES: loading screen exception %08lX", GetExceptionCode()); g_sc.done = 1; ScOff("exception"); } }
static void ScWatch(void) { if (g_sc_up && GetTickCount() - g_sc.beat > SC_DEAD_MS && GetTickCount() - g_sc.beat < 0x80000000u) ScOff("the game's tick has stopped"); }  // the title: the tick may not run there
