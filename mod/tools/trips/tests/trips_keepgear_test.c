// trips_keepgear_test.c - the trip state other mods wait on (Core ctx key N3CTX_TRIP_KEEPGEAR): the rules (trips_keepgear_calc.h), then
// the whole tool (trips.c) with a fake Core and NO Training attached, so the key has a writer with Training off; then the
// gear guards for every caller. Exit 0 = PASS.
#include "../trips.c"
#include "../../../shared/tests/game_aligned.h"
static int g_n, g_f;
#define CHECK(c) do { ++g_n; if (!(c)) { ++g_f; printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); } } while (0)

static KgIn In(uint32_t now, int world, uint32_t mission) { const KgIn i = {now, world, 0, 1, mission, 1}; return i; }
static void Rules(void) {
    static uint8_t worlds[256]; worlds[0xDF] = 1;
    KgState s = {{0}, {0}}; KgIn i;
    CHECK(KgLevel(&s, worlds, 1) == 0);
    KgBegin(&s, 0x100, 0xB1, 1000, 0); CHECK(KgLevel(&s, worlds, 1) == 1);
    KgBegin(&s, 0x200, 0xDF, 1000, 0); CHECK(KgLevel(&s, worlds, 1) == 2);  // the tutorial / dojo world
    // a native mission: request, load, fight, home in ANOTHER world
    i = In(1100, 0xA0, 0x1); CHECK(KgStep(&s, &i) == KG_NONE && KgLevel(&s, worlds, 1) == 2);  // still at home, the load has not begun
    i = In(5000, -1, 0); CHECK(KgStep(&s, &i) == KG_NONE);                                    // loading
    i = In(9000, 0xDF, 0x200); CHECK(KgStep(&s, &i) == KG_ARRIVED);
    i = In(900000, 0xDF, 0x200); CHECK(KgStep(&s, &i) == KG_NONE && KgLevel(&s, worlds, 1) == 2);  // never by a timer in the arena
    i.busy = 1; i.world = 0xA0; CHECK(KgStep(&s, &i) == KG_NONE && KgLevel(&s, worlds, 1) == 2);    // a switch still runs
    i = In(900100, 0xA0, 0x1); CHECK(KgStep(&s, &i) == KG_LEFT_WORLD && KgLevel(&s, worlds, 1) == 0);
    // a native mission in the SAME world as home: over once its mission is, not on a short read of 0
    KgBegin(&s, 0x300, 0xB1, 1000, 0);
    i = In(1100, 0xB1, 0x1); CHECK(KgStep(&s, &i) == KG_ARRIVED);
    i = In(20000, 0xB1, 0x1); CHECK(KgStep(&s, &i) == KG_NONE && KgLevel(&s, worlds, 1) == 1);  // its mission has not run yet
    i = In(30000, 0xB1, 0x300); CHECK(KgStep(&s, &i) == KG_NONE);
    i = In(40000, 0xB1, 0); CHECK(KgStep(&s, &i) == KG_NONE);
    i = In(41000, 0xB1, 0x300); CHECK(KgStep(&s, &i) == KG_NONE);
    i = In(50000, 0xB1, 0x1); CHECK(KgStep(&s, &i) == KG_NONE);
    i = In(53100, 0xB1, 0x1); CHECK(KgStep(&s, &i) == KG_LEFT_MISSION && KgLevel(&s, worlds, 1) == 0);
    // an in-place trip: the home mission keeps running, the trip stays until Return
    KgBegin(&s, 0x400, 0xB1, 1000, 0);
    i = In(2000, 0xB1, 0x1); KgStep(&s, &i);
    i = In(9000000, 0xB1, 0x1); CHECK(KgStep(&s, &i) == KG_NONE && KgLevel(&s, worlds, 1) == 1);
    // never arrived
    KgEnd(&s); KgBegin(&s, 0x500, 0xB2, 1000, 0);
    i = In(181000, 0xB1, 0x1); CHECK(KgStep(&s, &i) == KG_NONE);
    i = In(181002, 0xB1, 0x1); CHECK(KgStep(&s, &i) == KG_NEVER_ARRIVED && KgLevel(&s, worlds, 1) == 0);
    // mission id new, world still old: a world the table names is never replaced, so the dojo's scripts still find the trip on
    KgBegin(&s, 0x610, 0xDF, 1000, 0);
    i = In(1200, 0xB1, 0x610); CHECK(KgStep(&s, &i) == KG_NONE && !s.cur.arrived && s.cur.world == 0xDF);
    i = In(1450, 0xDF, 0x610); CHECK(KgStep(&s, &i) == KG_ARRIVED && KgLevel(&s, worlds, 1) == 2);
    KgBegin(&s, 0x610, 0xDF, 1000, 0); i = In(1200, -1, 0); KgStep(&s, &i);  // the same after a load
    i = In(1450, 0xB1, 0x610); CHECK(KgStep(&s, &i) == KG_NONE && s.cur.world == 0xDF && KgLevel(&s, worlds, 1) == 2);
    // the same with a world the table does not name: only read after a load and with the stage ready
    KgBegin(&s, 0x600, 0, 1000, 0);
    i = In(1200, 0xB1, 0x600); CHECK(KgStep(&s, &i) == KG_NONE && s.cur.world == -1 && KgLevel(&s, worlds, 1) == 1);
    i = In(2000, -1, 0x600); KgStep(&s, &i);
    i = In(9000, 0xB1, 0x600); i.ready = 0; CHECK(KgStep(&s, &i) == KG_NONE && s.cur.world == -1);
    i = In(9250, 0xDF, 0x600); CHECK(KgStep(&s, &i) == KG_ARRIVED && KgLevel(&s, worlds, 1) == 2);
    // a retry: another mission id for a moment before and after a 10 s load is not "its mission is over"
    i = In(20000, 0xDF, 0x1); CHECK(KgStep(&s, &i) == KG_NONE);
    i = In(20250, -1, 0); KgStep(&s, &i);
    i = In(30250, 0xDF, 0x1); CHECK(KgStep(&s, &i) == KG_NONE && KgLevel(&s, worlds, 1) == 2);
    i = In(30500, 0xDF, 0x600); CHECK(KgStep(&s, &i) == KG_NONE);
    i = In(40000, 0xDF, 0x1); KgStep(&s, &i); i = In(42000, 0xDF, 0x1); i.busy = 1; KgStep(&s, &i);  // the same for a running switch
    i = In(44000, 0xDF, 0x1); CHECK(KgStep(&s, &i) == KG_NONE); i = In(44250, 0xDF, 0x600); KgStep(&s, &i);
    // a refused trip leaves the player on the one before it; refused from home = none
    KgBegin(&s, 0x700, 0xB1, 3000, 0); KgRefused(&s); CHECK(s.cur.mission == 0x600 && s.cur.arrived && KgLevel(&s, worlds, 1) == 2);
    KgEnd(&s); KgBegin(&s, 0x700, 0xB1, 3000, 0); KgRefused(&s); CHECK(KgLevel(&s, worlds, 1) == 0);
    // from the mission's own shrine: no trip in a plain world, gear protection in a stripping one and while nobody knows yet
    KgEnd(&s); KgBegin(&s, 0x800, 0xB1, 1000, 1); CHECK(KgLevel(&s, worlds, 1) == 0 && KgLevel(&s, worlds, 0) == 3);
    KgBegin(&s, 0x800, 0xDF, 1000, 1); CHECK(KgLevel(&s, worlds, 1) == 2 && KgLevel(&s, worlds, 0) == 2);
    KgBegin(&s, 0x800, 0, 1000, 1); CHECK(KgLevel(&s, worlds, 1) == 3);
}
// a rescan while others read: a flag that stays set never reads 0
static volatile LONG g_scanStop, g_scanBad;
static DWORD WINAPI FlagReader(LPVOID p) { (void)p; while (!g_scanStop) if (!*(volatile uint8_t*)&as_kg_worlds[0xDF]) InterlockedIncrement(&g_scanBad); return 0; }
static void Rescan(void) {
    static AsMis ms[3000]; for (int i = 0; i < 3000; ++i) ms[i].world = 0xB1;
    ms[2999].world = 0xDF; ms[2999].inventory = 1;
    CHECK(!as_kg_known); AsKgPublish(ms, 3000); CHECK(as_kg_known && as_kg_worlds[0xDF] == 1 && !as_kg_worlds[0xB1]);
    const HANDLE h = CreateThread(0, 0, FlagReader, 0, 0, 0); CHECK(h != 0);
    for (int i = 0; i < 20000; ++i) AsKgPublish(ms, 3000);
    g_scanStop = 1; WaitForSingleObject(h, INFINITE); CHECK(g_scanBad == 0);
    ms[2999].inventory = 0; AsKgPublish(ms, 3000); CHECK(!as_kg_worlds[0xDF]);  // a flag that is really gone goes
    as_kg_known = 0;
}

static int64_t g_val = -99; static int g_sets;
static void FakeSet(const char* key, int64_t v) { if (!strcmp(key, "trip.keepgear")) { g_val = v; ++g_sets; } }
static int64_t FakeGet(const char* key, int64_t def) { (void)key; return def; }
static N3TripReq Req(uint32_t mission) { N3TripReq r; memset(&r, 0, sizeof r); r.size = sizeof r; r.boss_mission = r.arena_mission = mission; return r; }
static void ToolWithoutTraining(void) {
    static Nioh3CoreApi core; core.version = 4; core.size = sizeof core; core.ctx_set = FakeSet; core.ctx_get = FakeGet;
    InitializeCriticalSection(&g_logcs);
    // a zeroed "game image" on the known build: only the stage manager, the game state and the mission state exist
    static uint8_t stage[0x1000], game[0x1000]; static uint64_t mgr[4]; static uint8_t mission[0x100];
    B = (uintptr_t)VirtualAlloc(0, 0x4800000, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE); CHECK(B != 0); if (!B) return;
    *(uint64_t*)(B + 0x45B9E58) = (uint64_t)(uintptr_t)stage; *(uint64_t*)(B + 0x4759910) = (uint64_t)(uintptr_t)game;
    *(uint64_t*)(B + 0x47514D0) = (uint64_t)(uintptr_t)mgr; mgr[1] = (uint64_t)(uintptr_t)mission;
#define WORLD stage[0x500]
#define MISSION (*(uint32_t*)(mission + 0x28))
#define TICK() do { Sleep(260); KeepGearTick(); } while (0)
    g_rows[0].mission = 0x1CBC; g_rows[0].world = 0xDF; snprintf(g_rows[0].id, sizeof g_rows[0].id, "R1CBC"); g_nrows = 1; g_tp_table_once = 1;
    const N3TripsApi* t = &g_tp_api;
    CHECK(!g_th_on);                                    // Training off / not installed
    N3TripReq r = Req(0x1CBC);
    t->trip_began(&r); CHECK(g_sets == 0 && g_kg.cur.mission == 0x1CBC);  // no Core v4: nothing to write, no crash
    KeepGearEnd("test");
    g_core = &core;
    as_kg_worlds[0xDF] = 1;
    t->trip_began(&r); CHECK(g_val == N3TRIP_KEEPGEAR_SANDBOX);  // Boss Matches' own native request: written at once, before the mission's scripts run
    { const int n = g_sets; t->trip_began(&r); CHECK(g_sets == n); }  // on change only
    g_rh_moved = 1; RhDone("test"); CHECK(g_val == N3TRIP_KEEPGEAR_NONE);  // Return ends it (one that gives up: trips_leave_test.c)
    g_rows[0].world = 0xB1;
    t->trip_began(&r); CHECK(g_val == N3TRIP_KEEPGEAR_TRIP);
    r = Req(0x9999); t->trip_began(&r); CHECK(g_val == N3TRIP_KEEPGEAR_TRIP);  // a mission the table does not have is a trip too
    KeepGearEnd("test"); CHECK(g_val == N3TRIP_KEEPGEAR_NONE);
    // a start at the mission's own shrine: nobody waits; the gear is protected until the game-data scan says the world is harmless
    r = Req(0x1CBC); r.flags = N3TRIP_F_SHRINE; t->trip_began(&r); CHECK(g_val == N3TRIP_KEEPGEAR_GEAR_ONLY && !KeepGearTripOn());
    as_kg_known = 1; KgPublish(); CHECK(g_val == N3TRIP_KEEPGEAR_NONE);
    g_rows[0].world = 0xDF; t->trip_began(&r); CHECK(g_val == N3TRIP_KEEPGEAR_SANDBOX); g_rows[0].world = 0xB1;
    KeepGearEnd("test"); CHECK(g_val == N3TRIP_KEEPGEAR_NONE);
    r = Req(0x1CBC); r.size = 8; t->trip_began(&r); t->trip_began(0); CHECK(g_val == N3TRIP_KEEPGEAR_NONE);  // bad requests
    // the tool's own travel entry (Boss Rush): refused here (no game), so the player is on no trip afterwards; the start itself was published
    WORLD = 0xB1; MISSION = 1;
    { const int n = g_sets; g_cfg_fade = 0; CHECK(!TpTravelEntry(0x1CBC)); CHECK(g_val == N3TRIP_KEEPGEAR_NONE && g_sets == n + 2); }
    // the tool's own tick follows the trip: the dojo's own mission loads, then the player goes home
    g_rows[0].world = 0xDF; r = Req(0x1CBC);
    t->trip_began(&r); TICK(); CHECK(g_val == N3TRIP_KEEPGEAR_SANDBOX);
    game[0x58A] = 1; WORLD = 0; TICK(); CHECK(g_val == N3TRIP_KEEPGEAR_SANDBOX);  // loading
    game[0x58A] = 0; WORLD = 0xB1; MISSION = 0x1CBC; TICK(); CHECK(g_val == N3TRIP_KEEPGEAR_SANDBOX && !g_kg.cur.arrived);  // mission id new, world still old
    game[0x58A] = 0; WORLD = 0xDF; MISSION = 0x1CBC; TICK(); CHECK(g_val == N3TRIP_KEEPGEAR_SANDBOX && g_kg.cur.arrived);
    WORLD = 0xB1; MISSION = 1; TICK(); CHECK(g_val == N3TRIP_KEEPGEAR_NONE);
    CHECK(N3_SVC_HAS(t, N3TripsApi, trip_began) && t->hdr.version >= 3);
    // a run: hands off from its first moment to the end of the compare, his own things in between; at once, not four times a second
    for (int own = 0; own < 2; ++own) for (int st = RN_OFF; st <= RN_STUCK; ++st) {
        g_rn.how = own ? N3RUN_OWN_GEAR : N3RUN_OTHER; g_rn_st = st; KeepGearTick();
        CHECK(g_val == (st == RN_OFF ? N3TRIP_KEEPGEAR_NONE : own && st == RN_IN ? N3TRIP_KEEPGEAR_OWN_RUN : N3TRIP_KEEPGEAR_HANDS_OFF));
        CHECK(!N3TripKeepGearOn(g_val) && !KeepGearLevel());  // no trip: nothing is skipped, nothing is logged as a trip's item
    }
    g_rn_st = RN_OFF; KeepGearTick(); CHECK(g_val == N3TRIP_KEEPGEAR_NONE);
    for (int l = 0; l < 4; ++l) CHECK(KgSays(l, KG_RUN_NONE, 0) == l && KgSays(l, KG_RUN_NONE, 1) == N3TRIP_KEEPGEAR_HANDS_OFF && KgSays(l, KG_RUN_OWN, 0) == N3TRIP_KEEPGEAR_OWN_RUN);
}
// Training's side comes and goes through the service's host_api(), no DLL export
static void HostApi(void) {
    const N3TripsHostApi* h = N3_SVC_HAS(&g_tp_api, N3TripsApi, host_api) ? g_tp_api.host_api() : 0;
    CHECK(h && h->size == sizeof *h && h->version == N3_TRIPS_HOST_VERSION); if (!h) return;
    CHECK(h->view && h->attach && h->xw_state && h->xw_attach && h->xw_load_ini && h->xw_cellcap_set && h->xw_cell_stats);
    CHECK(h->view()->rows == g_rows && h->view()->size == sizeof(N3TripsView));
    CHECK(h->xw_state()->api == &g_dr_api && h->xw_state()->xw == &g_xw);
    static N3TripsHost host; host.size = sizeof host; host.version = N3_TRIPS_HOST_VERSION;
    h->attach(&host); CHECK(g_th_on);
    h->attach(0); CHECK(!g_th_on);
}
// version 5: the tool's own files, read for Boss Matches; missing = nothing, no crash, and the tool's table is untouched
static void FilesForOthers(void) {
    char dir[MAX_PATH], tsv[MAX_PATH + 32], ini[MAX_PATH + 32]; GetTempPathA(sizeof dir, dir);
    snprintf(g_dir, sizeof g_dir, "%sn3trips_%lu", dir, GetCurrentProcessId()); CreateDirectoryA(g_dir, 0); g_game_dir[0] = 0;
    snprintf(tsv, sizeof tsv, "%s\\Nioh3Trips_arenas.tsv", g_dir); snprintf(ini, sizeof ini, "%s\\Nioh3Trips.ini", g_dir);
    const N3TripsApi* t = &g_tp_api; N3TripArenaPoint p[3]; const int rows = g_nrows;
    CHECK(N3_SVC_HAS(t, N3TripsApi, arena_points) && N3_SVC_HAS(t, N3TripsApi, setting) && t->hdr.version >= 5);
    CHECK(t->arena_points(p, 3) == 0 && t->setting(N3TRIPS_SET_LOADSCREEN_END_MS) == -1);
    FILE* f = fopen(tsv, "w"); CHECK(f != 0); if (!f) return;
    fputs("# hdr\n0x2EE9\t348323\t0xB1\t371449\t340693\t143923\t11871\t244615\t155.5\t1\t2\t3\tstart\tR2EE9\tOtoroshi\n"
          "0\t0\t0\t5\t0\t0\t0\t0\t0\t0\t0\t0\tsummon\tS5\tNo mission\nshort\tline\n"
          "0x0034\t1\t0x96\t1\t1\t9\t8\t7\t0\t0\t0\t0\tarena\tR0034\tx\n", f); fclose(f);
    CHECK(t->arena_points(0, 0) == 2 && t->arena_points(p, 3) == 2);
    CHECK(p[0].mission == 0x2EE9 && p[0].pos[0] == 143923.f && p[0].pos[3] == 155.5f && !strcmp(p[0].kind, "start") && p[1].mission == 0x34 && p[1].pos[2] == 7.f);
    p[1].mission = 77; CHECK(t->arena_points(p, 1) == 2 && p[1].mission == 77);  // never past cap
    WritePrivateProfileStringA("ArenaSwap", "LoadingScreenEndMs", "1200", ini); WritePrivateProfileStringA("ArenaSwap", "CoverReleaseMs", "300", ini);
    CHECK(t->setting(N3TRIPS_SET_LOADSCREEN_END_MS) == 1200 && t->setting(N3TRIPS_SET_COVER_RELEASE_MS) == 300 && t->setting(99) == -1);
    // version 9: the key Boss Matches' settings page shows; on when the file does not say; saved in the tool's own file, other keys kept
    CHECK(N3_SVC_HAS(t, N3TripsApi, set_setting) && t->hdr.version >= 9 && t->setting(N3TRIPS_SET_KEEP_GEAR) == 1);
    for (int v = 0; v < 2; ++v) {
        CHECK(t->set_setting(N3TRIPS_SET_KEEP_GEAR, v) == 1 && t->setting(N3TRIPS_SET_KEEP_GEAR) == v);
        for (int k = 0; k < 500 && g_set_keep >= 0; ++k) (Sleep)(10);
        CHECK(g_set_keep == -1 && t->setting(N3TRIPS_SET_KEEP_GEAR) == v && GetPrivateProfileIntA("Rematch", "KeepGearInArenas", 9, ini) == v);
    }
    CHECK(!t->set_setting(N3TRIPS_SET_KEEP_GEAR, 2) && !t->set_setting(N3TRIPS_SET_LOADSCREEN_END_MS, 1) && t->setting(N3TRIPS_SET_LOADSCREEN_END_MS) == 1200);
    CHECK(g_nrows == rows);
    DeleteFileA(tsv); DeleteFileA(ini); RemoveDirectoryA(g_dir);
}
// version 6: a Picture Scroll trip's loading screen with no Training, then Training's when it is attached
static int g_ls = -1, g_hostCover; static char g_lsTitle[64], g_lsStage[96];
static int FakeLoad(int on, const char* title, const char* stage) { g_ls = on; snprintf(g_lsTitle, sizeof g_lsTitle, "%s", title); snprintf(g_lsStage, sizeof g_lsStage, "%s", stage); return 1; }
static int HostCover(const char* n, int on) { (void)n; g_hostCover += on ? 1 : 10; return 1; }
static void ScrollScreen(void) {
    const N3TripsApi* t = &g_tp_api; CHECK(N3_SVC_HAS(t, N3TripsApi, scroll_cover) && !g_th_on); g_tp_cover_once = 1; g_cfg_entry_ls = 1;
    p_osdLoad = 0; CHECK(t->scroll_cover("The Scroll", 1) == 0 && !g_ts.active);  // no Engine Fix: no screen
    p_osdLoad = FakeLoad;
    CHECK(t->scroll_cover("The Scroll", 1) == 1 && g_ls == 1 && !strcmp(g_lsTitle, "Loading Picture Scroll") && !strcmp(g_lsStage, "The Scroll"));
    EntryLs(0, "player can move"); CHECK(g_ls == 1);  // the entry screen's own rules do not end it
    EntryLsTick(); CHECK(g_ls == 1 && g_ts.active);
    CHECK(t->scroll_cover(0, 0) == 1 && g_ls == 0 && !g_ts.active && !EntryCoverHeld());
    CHECK(t->scroll_cover(0, 0) == 1);  // twice is harmless
    t->scroll_cover("B", 1); g_ts.t0 = GetTickCount() - TS_MAX_MS; EntryLsTick(); CHECK(g_ls == 0 && !g_ts.active);
    static N3TripsHost host; host.size = sizeof host; host.version = N3_TRIPS_HOST_VERSION; host.ScrollCover = HostCover;
    TpAttach(&host); g_ls = -1; t->scroll_cover("C", 1); t->scroll_cover(0, 0); CHECK(g_hostCover == 11 && g_ls == -1 && !g_ts.active); TpAttach(0);
    p_osdLoad = 0;
}
// ---- the script guards (trips_guard.h), end to end: a synthetic script table + bindings with the game's layout in the fake image, and the
// real fight_now / trip_began of every caller. Boss Rematch is not in this process at all: that is "Boss Rematch off or missing".
static int g_ctorN, g_finN, g_bodyN, g_reqN, g_reserved, g_restoreN; static uint32_t g_reqMission;
static void FakeCtor(uint8_t* ctx, uint64_t vm) { const uint16_t r = 7; ++g_ctorN; if (vm == 0x1234) memcpy(ctx + 0x10C, &r, 2); }
static void FakeFin(uint8_t* p) { (void)p; ++g_finN; }
static void FakeBody(void) { ++g_bodyN; }
static uint64_t FakeIsReserved(uint64_t a) { return a == 0x77 ? (uint64_t)g_reserved : 0; }
static void FakeRestore(uint64_t a) { if (a == 0x88) { ++g_restoreN; g_reserved = 0; } }
static void FakeRequest(uint32_t mission, uint8_t slot, uint32_t start, const uint32_t* p) {  // MissionRequestById: the mission queue takes it
    GAME_ALIGNED(p, 16);  // 24BAD35
    uint8_t* q = (uint8_t*)(B + 0x45BC420); const uint64_t mode = 2; (void)slot;
    ++g_reqN; g_reqMission = mission; memset(q, 0, 0x138); memcpy(q + 4, &mission, 4); memcpy(q + 0xC, &start, 4); memcpy(q + 0x14, &mode, 8);
}
static uint8_t* Jump(uintptr_t at, void* fn) { uint8_t* p = (uint8_t*)at; p[0] = 0x48; p[1] = 0xB8; memcpy(p + 2, &fn, 8); p[10] = 0xFF; p[11] = 0xE0; return p; }
static uint8_t* Rel(uint8_t* q, uintptr_t to) { const int32_t r = (int32_t)(to - (uintptr_t)(q + 4)); memcpy(q, &r, 4); return q + 4; }
static uint64_t FakeBeaten(uint64_t db, uint32_t id) { (void)db; (void)id; return 1; }  // bosses he has beaten: the clear guard (trips_scroll_test.c) stays out of it
#define NATIVE(i) (B + 0x100000 + (uintptr_t)(i) * 0x600)
static void Binding(uintptr_t at, int form) {  // the three starts the game's bindings have
    static const uint8_t h0[] = {0x40, 0x53, 0x48, 0x81, 0xEC, 0x60, 0x01, 0, 0}, h1[] = {0x48, 0x89, 0x5C, 0x24, 0x10, 0x48, 0x81, 0xEC, 0x68, 0x01, 0, 0};
    static const uint8_t h2[] = {0x48, 0x8B, 0xC4, 0x48, 0x89, 0x58, 0x10, 0x48, 0x81, 0xEC, 0x68, 0x01, 0, 0};
    static const uint8_t arg[] = {0x48, 0x8B, 0xD1, 0x48, 0x8D, 0x4C, 0x24, 0x20, 0xE8}, res[] = {0x0F, 0xB7, 0x9C, 0x24, 0x2C, 0x01, 0, 0, 0x48, 0x8D, 0x8C, 0x24, 0x30, 0x01, 0, 0, 0xE8};
    static const uint8_t e0[] = {0x0F, 0xB7, 0xC3, 0x48, 0x81, 0xC4, 0x60, 0x01, 0, 0, 0x5B, 0xC3}, e1[] = {0x0F, 0xB7, 0xC3, 0x48, 0x81, 0xC4, 0x68, 0x01, 0, 0, 0x48, 0x8B, 0x5C, 0x24, 0x10, 0xC3};
    uint8_t* q = (uint8_t*)at;
#define PUT(a) (memcpy(q, a, sizeof a), q += sizeof a)
    if (form == 0) PUT(h0); else if (form == 1) PUT(h1); else PUT(h2);
    PUT(arg); q = Rel(q, B + 0x400000); *q++ = 0xE8; q = Rel(q, B + 0x400040); PUT(res); q = Rel(q, B + 0x400020);
    if (form == 0) PUT(e0); else PUT(e1);
}
static void FakeScripts(void) {
    IMAGE_DOS_HEADER* dos = (IMAGE_DOS_HEADER*)B; dos->e_magic = IMAGE_DOS_SIGNATURE; dos->e_lfanew = 0x100;
    IMAGE_NT_HEADERS64* nt = (IMAGE_NT_HEADERS64*)(B + 0x100); nt->Signature = IMAGE_NT_SIGNATURE; nt->OptionalHeader.SizeOfImage = 0x4800000;
    Jump(B + 0x400000, (void*)FakeCtor); Jump(B + 0x400020, (void*)FakeFin); Jump(B + 0x400040, (void*)FakeBody);
    Jump(B + 0x400060, (void*)FakeIsReserved); Jump(B + 0x400080, (void*)FakeRestore); Jump(B + 0x2239600, (void*)FakeRequest);
    Jump(B + 0x702B64, (void*)FakeBeaten); *(uint64_t*)(B + 0x4751848) = 0x77;
    memcpy((void*)(B + 0x1FF000), "xMission::BossBattleMode", 25);  // the same text inside another string is not the name
    uint64_t* t = (uint64_t*)(B + 0x300000);
    for (int i = 0; i < GD_N + 2; ++i) {
        char* nm = (char*)(B + 0x200000 + (uintptr_t)i * 64); snprintf(nm + 1, 63, "%s", i < GD_N ? g_gd[i].name : i == GD_N ? "Mission::BossBattleMode" : "Item::ResetReserveItem");
        t[i * 2] = (uint64_t)(uintptr_t)(nm + 1); t[i * 2 + 1] = NATIVE(i);
        if (i < GD_N) Binding(NATIVE(i), i % 3);
    }
    uint8_t* q = (uint8_t*)NATIVE(GD_N + 1);  // Item::ResetReserveItem: if (IsReserved([g1])) Restore([g2])
    static const uint8_t mov[] = {0x48, 0x8B, 0x0D}, tst[] = {0x66, 0x85, 0xC0, 0x74, 0x0C};
    PUT(mov); q = Rel(q, B + 0x500000); *q++ = 0xE8; q = Rel(q, B + 0x400060); PUT(tst); PUT(mov); q = Rel(q, B + 0x500008); *q++ = 0xE8; q = Rel(q, B + 0x400080); *q = 0xC3;
    *(uint64_t*)(B + 0x500000) = 0x77; *(uint64_t*)(B + 0x500008) = 0x88;
}
// the host = Training attached: no in-place swap here, its native entry is armed and the tool makes the request ("Choose an arena")
static int g_hostSwaps, g_hostTold = -1;
static int HostSwap(uint32_t m, int a) { (void)m; (void)a; ++g_hostSwaps; return 0; }
static int HostRoute(uint32_t m) { (void)m; return 1; }
static void HostResult(uint32_t m, int ok) { (void)m; g_hostTold = ok; }
enum { C_RUSH, C_TRAINING, C_TRAINING_ALONE, C_N };
static int Start(int who, uint32_t mission) {  // one caller's own request, as its code makes it
    static N3TripsHost host; N3TripReq r = Req(mission);
    memset(&g_tn, 0, sizeof g_tn); g_tn_host = 0; g_tp_state = TPS_IDLE; KeepGearEnd("test"); GdTick(1); GdTick(0); g_reqN = 0; g_hostTold = -1; g_hostSwaps = 0; memset((void*)(B + 0x45BC420), 0, 0x138);
    r.arena_mission = 0; r.start_point = 3;
    if (who == C_RUSH) { r.flags = N3TRIP_F_NATIVE_ONLY; r.mode = N3TRIP_BOSS_RUSH; snprintf(r.owner, sizeof r.owner, "BossRush"); }  // bossrush_game.h ExecFight
    else { r.mode = N3TRIP_TRAINING; snprintf(r.owner, sizeof r.owner, "Training"); }                                               // tr_pages.h
    host.size = sizeof host; host.version = N3_TRIPS_HOST_VERSION; host.FightNowApi = HostSwap; host.NativeEntryRoute = HostRoute; host.NativeEntryResult = HostResult;
    if (who == C_TRAINING) TpAttach(&host);
    g_sv_go = (LONG)GetCurrentThreadId();  // the save before a start and the hold are not looked at here: trips_saves_test.c
    const int ok = g_tp_api.fight_now(&r);
    TpAttach(0);
    if (who == C_TRAINING) CHECK(g_hostSwaps == 1 && g_hostTold == ok);  // the in-place swap is still tried first; the armed entry hears the answer
    CHECK(g_reqN == ok);
    return ok;
}
static uint64_t Script(int i) { g_ctorN = g_finN = g_bodyN = 0; const uint64_t r = ((uint64_t (*)(uint64_t))NATIVE(i))(0x1234); CHECK(r == 7 && g_ctorN == 1 && g_finN == 1); return (uint64_t)g_bodyN; }
static void Refused(const char* text) {  // every caller, an arena that takes the gear; every other arena still starts
    char why[160];
    for (int who = 0; who < C_N; ++who) {
        CHECK(!Start(who, 0x1CBC)); g_tp_api.last_refusal(why, sizeof why); CHECK(strstr(why, text) != 0 && !KeepGearLevel() && !g_tn.active);
        CHECK(Start(who, 0x34));
    }
    CHECK(g_tp_api.gear_refusal(0x1CBC, 0) && strstr(g_tp_api.gear_refusal(0x1CBC, 0), text));  // Boss Matches asks before its own request
    CHECK(g_tp_api.gear_refusal(0x9999, 0) && g_tp_api.gear_refusal(0x9999, 0xDF) && !g_tp_api.gear_refusal(0x9999, 0xB1) && !g_tp_api.gear_refusal(0x34, 0));
    as_kg_worlds[0xC7] = 1; CHECK(g_tp_api.gear_refusal(0x9999, 0xC7) != 0); as_kg_worlds[0xC7] = 0;  // a world only the game-data scan knows
}
static void Guards(void) {
    static uint8_t tab[0x1400], chr[0x1000]; char ini[MAX_PATH + 32]; const N3TripsApi* t = &g_tp_api;
    CHECK(N3_SVC_HAS(t, N3TripsApi, gear_refusal) && t->hdr.version >= 8);
    GetTempPathA(sizeof g_dir - 32, g_dir); snprintf(g_dir + strlen(g_dir), 32, "n3tripsg_%lu", GetCurrentProcessId()); CreateDirectoryA(g_dir, 0); snprintf(ini, sizeof ini, "%s\\Nioh3Trips.ini", g_dir);
    *(uint64_t*)(B + 0x4745348) = (uint64_t)(uintptr_t)tab; *(uint64_t*)(tab + 0x1338) = *(uint64_t*)(tab + 0x1360) = (uint64_t)(uintptr_t)chr;
    g_rows[0].mission = 0x1CBC; g_rows[0].world = 0xDF; g_rows[0].start = 3; g_rows[1] = g_rows[0]; g_rows[1].mission = 0x34; g_rows[1].world = 0xB1; g_nrows = 2;
    as_kg_worlds[0xDF] = 0;  // before the game-data scan has finished: the world is known without it
    FakeScripts();
    Refused("still starting");
    // a strip binding the guard cannot take over: failed, not half protected
    uint8_t keep[16]; memcpy(keep, (void*)NATIVE(2), 16); memset((void*)NATIVE(2), 0xCC, 16);
    GdInstall(0); CHECK(g_gd_state == GD_FAILED && !g_gd[2].on && g_gd[0].on);
    Refused("cannot be protected");
    // the player's own choice: nothing is refused
    WritePrivateProfileStringA("Rematch", "KeepGearInArenas", "0", ini); g_gd_isRes = 0; GdInstall(0); CHECK(g_gd_state == GD_OFF && g_gd_isRes);
    for (int who = 0; who < C_N; ++who) CHECK(Start(who, 0x1CBC));
    DeleteFileA(ini);
    // another mod's hook is on it already (a jump to its code): chained, and theirs still runs outside a trip
    memcpy((void*)NATIVE(2), keep, 16); Binding(B + 0x410000, 0);
    { uint8_t* p = (uint8_t*)NATIVE(3); p[0] = 0xE9; Rel(p + 1, B + 0x410000); InterlockedExchange(&g_gd[3].on, 0); }
    g_gd_state = GD_STARTING; GdInstall(0); CHECK(g_gd_state == GD_WORKS && g_gd_isRes);
    for (int i = 0; i < GD_N; ++i) CHECK(g_gd[i].on && *(uint8_t*)NATIVE(i) == 0xE9);
    KeepGearEnd("test"); for (int i = 0; i < GD_N; ++i) CHECK(Script(i) == 1);  // no trip: the game's own behaviour
    for (int who = 0; who < C_N; ++who) {
        CHECK(Start(who, 0x34)); CHECK(Script(4) == 1);        // a normal boss mission's own rewards are given
        CHECK(Start(who, 0x1CBC)); CHECK(Script(4) == 0);      // the dojo's world is known without the scan: its kit may come before the first strip
        for (int i = 0; i < GD_STRIPS; ++i) CHECK(Script(i) == 0);
        for (int i = GD_STRIPS; i < GD_N; ++i) CHECK(Script(i) == 0);  // ... then its kit is not given either
        CHECK(Start(who, 0x34)); CHECK(Script(4) == 1);        // the next trip starts clean
        as_kg_worlds[0xDF] = 1; CHECK(Start(who, 0x1CBC)); CHECK(Script(4) == 0); as_kg_worlds[0xDF] = 0;
    }
    { N3TripReq r = Req(0x1CBC); KeepGearEnd("test"); CHECK(!t->gear_refusal(0x1CBC, 0xDF)); t->trip_began(&r); CHECK(Script(0) == 0 && Script(3) == 0); }  // Boss Matches' own request
    // a lesson puts his things away, with no trip and also with the protection switched off
    KeepGearEnd("test"); g_reserved = 1; KeepGearTick(); CHECK(g_val == N3TRIP_KEEPGEAR_HANDS_OFF); g_reserved = 0; KeepGearTick(); CHECK(g_val == N3TRIP_KEEPGEAR_NONE);
    // the safety net: items stashed during the trip by a path the guards do not cover come back when it ends; stashed before it = not ours
    // (when and where they are given back: trips_leave_test.c)
    { uint8_t* st = (uint8_t*)(uintptr_t)StageMgr(); st[0x500] = 0xB1; st[0x889] = 5; } KeepGearEnd("test"); TICK(); g_reserved = 0; g_restoreN = 0;
#define CALM() for (int k = 0; k < 14; ++k) TICK()
    KeepGearBegin(0x34, 0xB1); TICK(); g_reserved = 1; CALM(); CHECK(g_restoreN == 0); KeepGearEnd("test"); CALM(); CHECK(g_restoreN == 1 && !g_reserved);
    g_reserved = 1; KeepGearBegin(0x34, 0xB1); TICK(); KeepGearEnd("test"); CALM(); CHECK(g_restoreN == 1); g_reserved = 0;
    KeepGearEnd("test"); memset(&g_tn, 0, sizeof g_tn); g_tp_state = TPS_IDLE; RemoveDirectoryA(g_dir); g_nrows = 1;
}
int main(void) {
    Rules();
    Rescan();
    ToolWithoutTraining();
    Guards();
    HostApi();
    FilesForOthers();
    ScrollScreen();
    printf("%s trips_keepgear_test: %d checks, %d failed\n", g_f ? "FAIL" : "PASS", g_n, g_f);
    fflush(stdout); TerminateProcess(GetCurrentProcess(), g_f != 0); return 0;
}
