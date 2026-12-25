// trips_boss_test.c - a trip to a boss by his character (trips_boss.h) and the start into the Battlefield of Carnage (trips_carnage.h): the rules, then the
// whole tool on the made-up game of trips_scroll_test.c. Exit 0 = PASS.
#include "../../../common/dlc_read.h"
static int g_own[16];
#define N3OwnsDlcBit(b) g_own[b]
#define N3_SAVES_GAME_ONLY
#include "trips_saves_test.c"
static uint32_t g_next = 100; static uint32_t Next(void) { return g_next++; }
static int g_tplCalls; static int Tpl(uint32_t seed, int floor) { (void)floor; ++g_tplCalls; return (int)(seed % 20) + 1; }
static int Tpl4(uint32_t s, int f) { (void)s; (void)f; return 4; } static int TplBad(uint32_t s, int f) { (void)s; (void)f; return -1; }
static void CarnageRules(void) {
    CHECK(!N3CarnageDlcWhy(1, 1, 1) && !N3CarnageDlcWhy(100, 1, 1) && !N3CarnageDlcWhy(4, 0, 1) && !N3CarnageDlcWhy(4, -1, 1));
    CHECK(N3CarnageDlcWhy(1, 1, 0) && N3CarnageDlcWhy(20, 1, 0) && N3CarnageDlcWhy(1, 1, -1) && N3CarnageDlcWhy(5, 0, 1) && N3CarnageDlcWhy(5, -1, 1));
    CHECK(TcaPickOk(1, 0, 0) && TcaPickOk(100, 20, 6) && !TcaPickOk(0, 0, 0) && !TcaPickOk(101, 0, 0) && !TcaPickOk(5, 0, 7) && !TcaPickOk(5, 21, 0));
    uint8_t b[16]; uint32_t s; memset(b, 0xCC, sizeof b); TcaBlock(b, 0x0ABCDEF1u, 30, 3, 40); memcpy(&s, b, 4);
    CHECK(s == 0x0ABCDEF1u && b[4] == 30 && b[5] == 2 && b[6] == 3 && b[7] == 0 && b[8] == 1 && b[15] == 0);
    TcaBlock(b, 1, 5, 0, 4); CHECK(b[5] == 1 && !b[6] && !b[8]); TcaBlock(b, 1, 5, 6, -1); CHECK(b[5] == 3 && !b[6] && !b[8]);
    { uint64_t st = 0; int ok = 1; uint32_t last = 0; for (uint64_t t = 0; t < 20000; ++t) { const uint32_t v = TcaSeed(&st, t * 977); ok = ok && v <= 0x0FFFFFFFu && (v & 0xFFFF) && v != last; last = v; } CHECK(ok); }
    TcaSeedPick r = TcaPickSeed(7, 5, Next, Tpl, 4000); CHECK(r.tpl == 7 && r.found && !r.fault && !g_tplCalls);
    r = TcaPickSeed(55, 0, Next, Tpl, 4000); CHECK(r.found && r.tries == 1 && g_tplCalls == 1);
    r = TcaPickSeed(55, 13, Next, Tpl, 4000); CHECK(r.found && r.tpl == 13 && r.seed % 20 + 1 == 13);
    r = TcaPickSeed(55, 13, Next, Tpl4, 50); CHECK(!r.found && !r.fault && r.tries == 50);
    r = TcaPickSeed(55, 13, Next, TplBad, 50); CHECK(r.fault && !r.found);
}
// ---- the trip
enum { YASHA = 560912, GOEMON = 334318 };
static uint32_t g_entry; static ArenaRow* g_picked;
static int HEntry2(uint32_t m) { ++g_entries; g_entry = m; return g_entryOk; }
static void HPick(ArenaRow* r) { g_picked = r; }
static void Attach2(void) { Attach(); g_th.FightNowEntry = HEntry2; g_th.SetPick = HPick; }
static N3TripReq One(uint32_t arena) { N3TripReq r = Rq(0, 0, N3TRIP_BOSS_MATCH); r.boss_mission = 0; r.arena_mission = arena; snprintf(r.owner, sizeof r.owner, "BossMatches"); return r; }
static void BossTrip(void) {
    Attach2(); Reset(); Stale(); int a = g_autos, e = g_entries;
    { ArenaRow* y = &g_rows[2]; memset(y, 0, sizeof *y); y->mission = BOSS; y->chr = YASHA; y->placement = 77; y->world = 0xB5; snprintf(y->id, sizeof y->id, "S%d", YASHA); snprintf(y->name, sizeof y->name, "Yasha"); snprintf(y->kind, sizeof y->kind, "field"); g_nrows = 3; }
    N3TripReq r = One(0);
    CHECK(!T->boss_trip(&r, 0) && !T->boss_trip(&r, GOEMON) && strstr(Why(), "no place in the world") && g_autos == a && g_entries == e);
    // another world, and the way there does not work on this version
    *(int*)&g_cfg_xworld = 0; g_th.FightNowEntry = 0; Where(HOME, W_HOME, 0); CHECK(!T->boss_trip(&r, YASHA) && strstr(Why(), "another world")); g_th.FightNowEntry = HEntry2;
    // saved first, then his own place, under a number no mission has; the row of the mission he shares is another
    CHECK(T->boss_trip(&r, YASHA) == 1 && g_entries == e && (T->state() & N3TRIPS_ST_PENDING)); CHECK(!T->boss_trip(&r, YASHA) && strstr(Why(), "already running"));
    const int f = T->counter(N3TRIPS_CN_FIGHTS);
    Pass(3000); CHECK(g_entries == e + 1 && g_entry == TP_BOSS && T->saves_state() == N3SAVES_ST_HELD && T->counter(N3TRIPS_CN_FIGHTS) == f + 1);
    CHECK(g_picked == &g_tb.row && FindRow(TP_BOSS) == &g_tb.row && g_tb.row.chr == YASHA && g_tb.row.placement == 77 && g_rf.travel == TP_BOSS && g_rf.travelBoss == TP_BOSS && FindRow(BOSS) == &g_rows[0]);
    CHECK(g_tl_own.mode == N3TRIP_BOSS_MATCH && !strcmp(g_tl_own.boss, "Yasha") && KgRowWorld(TP_BOSS) == 0xB5 && g_svs.h.run && g_svs.h.world == 0xB5 && g_rf.suppressPl == 77);
    // there, for an hour; over; home: the one save
    g_rf.travel = 0; g_tp_state = TPS_ARRIVED; g_session = 1; g_home.valid = 1; Where(0, 0xB5, 0); Pass(60000); CHECK(Lock());
    CHECK(T->boss_trip(&r, YASHA) == 1 && g_entries == e + 2 && g_autos == a + 1);  // again, from inside: at once
    g_rf.travel = 0; g_tp_state = TPS_ARRIVED; g_session = 0; T->flow_end("Cleared"); CHECK(!g_svs.h.run && !g_rf.suppressPl); Pass(120000); CHECK(Lock());  // he stands in the other world still
    KeepGearReturned(1, "back"); Where(HOME, W_HOME, 0); Pass(8000); Free(a + 2);
    // no place of his own: in the arena that was named; the arena stays that mission's
    Reset(); Stale(); r = One(BOSS2); CHECK(T->boss_trip(&r, GOEMON) == 1); Pass(3000);
    CHECK(g_entry == BOSS2 && g_picked == &g_rows[1] && g_rf.travel == BOSS2 && g_rf.travelBoss == TP_BOSS && g_tb.row.chr == GOEMON && !g_tb.row.placement && !strcmp(g_tb.row.name, "Boss 334318") && g_svs.h.run && g_tb.mission == 0);
    r = One(0x999); g_rf.travel = 0; g_tp_state = 0; CHECK(!T->boss_trip(&r, GOEMON) && strstr(Why(), "not in the table"));
    // called off while the game still saves; not started; a dead way
    Reset(); Stale(); r = One(0); e = g_entries; CHECK(T->boss_trip(&r, YASHA) == 1); Pass(500); T->flow_end("Ended"); Pass(9000); CHECK(g_entries == e && !(T->state() & N3TRIPS_ST_PENDING) && T->saves_state() == N3SAVES_ST_NONE);
    Reset(); Stale(); g_entryOk = 0; CHECK(T->boss_trip(&r, YASHA) == 1); Pass(3000); CHECK((T->state() & N3TRIPS_ST_REFUSED) && T->saves_state() == N3SAVES_ST_NONE && SaveNow() == 1); g_entryOk = 1;
    Reset(); Where(HOME, W_HOME, 1); CHECK(!T->boss_trip(&r, YASHA) && strstr(Why(), "no player")); Where(HOME, W_HOME, 0);
    // his DLC: asked with the mission his place belongs to
    Reset(); g_th.DlcBlock = 0; TpAttach(0); CHECK(TrDlcBlockMission(BOSS) == 0 && TbMission(TP_BOSS) == BOSS && TbMission(5) == 5); g_tb.on = 0; CHECK(TbMission(TP_BOSS) == 0 && !FindRow(TP_BOSS));
}
static int DlcNo(uint32_t m) { return m == BOSS ? N3_BLOCK_NOT_OWNED : 0; }
static void Dlc(void) {
    Attach2(); Reset(); Stale(); g_th.DlcBlock = DlcNo; const int a = g_autos; N3TripReq r = One(0);
    CHECK(!T->boss_trip(&r, YASHA) && (T->state() & N3TRIPS_ST_REFUSED)); Pass(3000); CHECK(g_autos == a);
    r = One(BOSS); CHECK(!T->boss_trip(&r, GOEMON)); r = One(BOSS2); CHECK(T->boss_trip(&r, GOEMON) == 1); Reset();
}
// ---- Carnage
static int g_cwN, g_cwMode; static uint8_t g_cwB[16];
static uint8_t FakeTpl(uint32_t seed, uint8_t floor, uint8_t z) { (void)floor; (void)z; return (uint8_t)(seed % 20 + 1); }
static void FakeReq(uint8_t* blk, uint8_t slot, uint32_t start, const uint32_t* p) {
    GAME_ALIGNED(p, 16); (void)slot; (void)start; ++g_cwN; memcpy(g_cwB, blk, 16); if (g_cwMode) return;
    const uint32_t m = 0x7B58; memcpy((uint8_t*)(B + 0x45BC420) + 4, &m, 4);
}
static void Carnage(void) {
    Attach2(); Reset(); N3CarnageReq r; memset(&r, 0, sizeof r); r.size = sizeof r; r.floor = 1; r.target = 6; snprintf(r.owner, sizeof r.owner, "BossMatches");
    g_own[8] = g_own[9] = 1; g_tca_req = g_tca_tpl = 0; CHECK(!TcaReady() && !T->carnage_start(&r) && strstr(Why(), "not in this game version"));
    g_tca_req = (uintptr_t)FakeReq; g_tca_tpl = (uintptr_t)FakeTpl; CHECK(TcaReady());
    g_own[9] = -1; CHECK(!T->carnage_start(&r)); g_own[9] = 0; CHECK(!T->carnage_start(&r) && strstr(Why(), "DLC2")); g_own[9] = 1;
    g_own[8] = 0; r.floor = 6; CHECK(!T->carnage_start(&r) && strstr(Why(), "both DLCs")); r.floor = 0; CHECK(!T->carnage_start(&r)); r.floor = 1;
    g_pmo[0x34] = 1; CHECK(!T->carnage_start(&r) && strstr(Why(), "online")); g_pmo[0x34] = 0;
    Where(HOME, W_HOME, 1); CHECK(!T->carnage_start(&r) && strstr(Why(), "no player")); Where(HOME, W_HOME, 0); CHECK(!g_cwN);
    const int a = g_autos;
    CHECK(T->carnage_start(&r) == 1 && g_cwN == 1 && r.shown == 1 && r.seed && g_cwB[4] == 1 && g_cwB[5] == 3 && !memcmp(g_cwB, &r.seed, 4) && T->saves_state() == N3SAVES_ST_NONE && g_autos == a);
    Taken(); g_own[8] = 1; r.floor = 60; r.layout = 12; CHECK(T->carnage_start(&r) == 1 && r.shown == 12 && r.seed % 20 + 1 == 12);
    Taken(); g_cwMode = 1; CHECK(!T->carnage_start(&r) && strstr(Why(), "did not queue")); g_cwMode = 0;
    for (int i = 0; i < 3; ++i) *(uint32_t*)(B + 0x45BC420 + (size_t)i * (TrIsDlc2() ? 0x68 : 0x58) + 4) = 5;
    CHECK(!T->carnage_start(&r) && strstr(Why(), "other missions waiting")); Taken();
    r.size = 8; CHECK(!T->carnage_start(&r) && !T->carnage_start(0));
}
int main(void) {
    CarnageRules();
    InitializeCriticalSection(&g_logcs);
    B = (uintptr_t)VirtualAlloc(0, 0x4800000, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE); CHECK(B != 0); if (!B) return 1;
    FakeScripts(); MakeGame(); g_gd_table = 0; g_core = 0; g_sg_thread = 1; g_sg_seedFor = -1; BmHooks();
    Jump(B + 0x2239600, (void*)FakeById); Jump(B + 0x702B64, (void*)FakeBeaten); *(uint64_t*)(B + 0x4751848) = 0x77;
    static uint8_t stage[0x1000]; *(uint64_t*)(B + 0x45B9E58) = (uint64_t)(uintptr_t)stage;
    for (int i = 0; i < 2; ++i) { g_rows[i].mission = BOSS + (uint32_t)i; g_rows[i].world = W_TRIP; g_rows[i].start = 5; snprintf(g_rows[i].id, sizeof g_rows[i].id, "R%X", BOSS + i); } g_nrows = 2; g_tp_table_once = 1; g_tp_api.caps = 0; as_kg_known = 1;
    BossTrip(); Dlc(); Carnage();
    printf("%s trips_boss_test: %d checks, %d failed\n", g_f ? "FAIL" : "PASS", g_n, g_f);
    fflush(stdout); TerminateProcess(GetCurrentProcess(), g_f != 0); return 0;
}
