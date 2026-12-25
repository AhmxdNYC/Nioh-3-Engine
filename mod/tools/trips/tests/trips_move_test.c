// trips_move_test.c - a run goes on in another arena (trips_run_move.h) on the made-up game of trips_ahead_test.c: dark until
// everything around him is there, with a loading screen when it takes longer; another world = the game's switch with the loading screen; no floor, a map that never loads, the end of the run. Exit 0 = PASS.
#define N3_AHEAD_GAME_ONLY
#include "trips_ahead_test.c"

static int g_switches, g_switchTo, g_never; static uint32_t g_switchAt; static uint32_t g_startAsked;
static void FakeSwitch(uint8_t world, uint8_t journey, uint32_t start, uint32_t mode, void* prm) { (void)journey; (void)mode; CHECK(((uint8_t*)prm)[0xE] == 1); ++g_switches; g_switchTo = world; g_startAsked = start; g_switchAt = GetTickCount() | 1; g_game[0x58A] = 1; }
static void LoadMap(void) { if (g_switchAt && GetTickCount() - g_switchAt > 80 && g_switchTo != g_never) { g_stage[0x500] = (uint8_t)g_switchTo; g_game[0x58A] = 0; g_switchAt = 0; PL[0] = PL[2] = 9; } }
static int g_faded;
static int Go2(uint32_t ms) {  // frames until the change is over
    const uint32_t t0 = GetTickCount(); g_faded = 0;
    while (GetTickCount() - t0 < ms && g_rm_state == N3MOVE_GOING) { LoadMap(); World(); XwTick(); PwTick(1); RmTick(1); g_faded |= g_fd_want; Sleep(5); }
    return (int)g_rm_state;
}
static N3ArenaPlace At2(int world, float x, float z) { N3ArenaPlace p; memset(&p, 0, sizeof p); p.size = sizeof p; p.world = world; p.pos[0] = x; p.pos[1] = 100; p.pos[2] = z; p.pos[3] = 45; strcpy(p.name, "Next"); return p; }
static void Fresh3(void) { Fresh2(); memset(&g_rm, 0, sizeof g_rm); memset(&g_ra, 0, sizeof g_ra); memset(&g_xw, 0, sizeof g_xw); memset(&g_xr, 0, sizeof g_xr); g_rm_state = 0; RmForget(); g_stage[0x500] = 0xB1; g_game[0x58A] = 0; g_switches = 0; g_switchAt = 0; g_never = -1; g_home.valid = 0; }
static void Ticks(int n) { for (int i = 0; i < n; ++i) { World(); RmTick(1); Sleep(5); } }
static void Moves(void) {
    char why[120]; const char* const me = "Roguelike"; N3ArenaPlace a = At2(0xB1, 51000, 2000), far1 = At2(0x96, 7000, 8000);
    Jump(B + 0x1BF7D68, (void*)FakeNop); Jump(B + 0x3B28FC, (void*)FakeNop); Jump(B + 0x22399B8, (void*)FakeSwitch);
    static uint8_t mm[0x40], ms[0x40]; *(uint64_t*)(B + 0x47514D0) = (uint64_t)(uintptr_t)mm; *(uint64_t*)(mm + 8) = (uint64_t)(uintptr_t)ms;
    g_rows[0].start = 11; g_rows[1].start = 22; g_nrows = 2;
    // only the owner of a run that is on
    Fresh3(); g_rn_st = RN_OFF; CHECK(!RmMove(me, &a) && !g_rm_state);
    strcpy(g_rn.owner, me); g_rn_st = RN_IN; g_rn_hold.on = g_rn_files.on = 1; g_rn_over = 0;
    CHECK(!RmMove("Other", &a) && !RmMove(me, 0)); { N3ArenaPlace z = a; z.pos[0] = z.pos[2] = 0; CHECK(!RmMove(me, &z)); }
    // ahead: only on this map; it is in once the cells are; it ends by itself and when it is let go
    CHECK(!RmAhead(me, &far1) && RmAheadState() == N3AHEAD_NONE && RmAhead(me, &a) && RmAheadState() == N3AHEAD_LOADING); Ticks(1); CHECK(g_ah.on && g_ah.p[0] == 51000);
    Ticks(80); CHECK(RmAheadState() == N3AHEAD_LOADING); g_ah.asked = 3; Ticks(90); CHECK(RmAheadState() == N3AHEAD_IN);
    CHECK(RmAhead(me, &a) && RmAheadState() == N3AHEAD_IN);
    g_ra.tSaid -= RM_LEASE_MS + 100; Ticks(1); CHECK(!g_ah.on && RmAheadState() == N3AHEAD_NONE);
    CHECK(RmAhead(me, &a)); Ticks(1); CHECK(g_ah.on && RmAhead(me, 0)); Ticks(1); CHECK(!g_ah.on);
    // loaded: dark for a moment only
    CHECK(RmAhead(me, &a)); Ticks(1); g_ah.asked = 3; Ticks(90); CHECK(RmAheadState() == N3AHEAD_IN && RmMove(me, &a) && !RmMove(me, &a));
    { const uint32_t t0 = GetTickCount(); CHECK(Go2(3000) == N3MOVE_THERE && GetTickCount() - t0 < 900 && g_rm.in && g_rm.ahead > 300); } CHECK(g_faded && PL[0] == 51000 && g_puts == 1 && !g_ah.on && !g_switches && RmMoved() && !RmAway() && !g_rm.cover);
    // not loaded: a fade
    Fresh3(); CHECK(RmMove(me, &a) && Go2(3000) == N3MOVE_THERE && g_faded && !g_fd_want && PL[0] == 51000);
    // not everything is there: dark, then the loading screen, held; the caller keeps its enemies back (GOING)
    Fresh3(); Cells(9, 2); CHECK(RmMove(me, &a)); Go2(1200); CHECK(g_rm_state == N3MOVE_GOING && g_fd_want && g_pw.floor && !g_rm.cover); Go2(900); CHECK(g_rm.cover && g_el_held && g_rm_state == N3MOVE_GOING); Cells(9, 0); CHECK(Go2(3000) == N3MOVE_THERE && !g_fd_want && !g_el_held);
    // the rest never comes: in the end he is there all the same
    Fresh3(); Cells(9, 2); CHECK(RmMove(me, &a) && Go2(6000) == N3MOVE_THERE && g_pw.how == AR_STUCK && !g_fd_want && PL[0] == 51000); Cells(9, 0);
    // thought to be in, but no floor at first
    Fresh3(); CHECK(RmAhead(me, &a)); Ticks(1); g_ah.asked = 3; Ticks(90); g_ground = 0; Cells(9, 3); CHECK(RmMove(me, &a)); Go2(1000); CHECK(g_rm_state == N3MOVE_GOING && g_faded); g_ground = 1; Cells(9, 0); CHECK(Go2(3000) == N3MOVE_THERE && !g_fd_want);
    // never a floor: he stands where he was
    Fresh3(); g_ground = 2; CHECK(RmMove(me, &a)); Go2(600); g_pw.tPh -= PW_LAND_MAX; Go2(20); g_ground = 1; CHECK(Go2(3000) == N3MOVE_STAYED && PL[0] == 1000 && RmMoveState(why, sizeof why) == N3MOVE_STAYED && strstr(why, "floor") && !g_fd_want);
    // another map
    Fresh3(); CHECK(RmMove(me, &far1) && Go2(6000) == N3MOVE_THERE && g_switches == 1 && g_switchTo == 0x96 && g_startAsked == 22 && CurWorld() == 0x96 && PL[0] == 7000 && g_faded && !g_fd_want && RmAway() && !g_home.valid && !g_xw.active);
    // that map has no start point we know: nothing happens
    Fresh3(); { N3ArenaPlace q = At2(0x39, 1, 1); CHECK(RmMove(me, &q) && Go2(3000) == N3MOVE_STAYED && !g_switches && !g_fd_want && PL[0] == 1000); }
    // the map is there, its floor is not: back to the old one
    Fresh3(); CHECK(RmMove(me, &far1)); { const uint32_t t0 = GetTickCount(); while (g_rm.st != RM_LAND && GetTickCount() - t0 < 5000) Go2(5); } CHECK(g_rm.st == RM_LAND); g_ground = 2; Go2(100); g_pw.tPh -= PW_LAND_MAX; Go2(20);
    CHECK(g_switches == 2 && g_switchTo == 0xB1); g_ground = 1; CHECK(Go2(6000) == N3MOVE_STAYED && CurWorld() == 0xB1 && PL[0] == 1000 && !g_fd_want);
    // the switch never comes: given up, the old map is still there
    Fresh3(); g_never = 0x96; CHECK(RmMove(me, &far1)); Go2(300); CHECK(g_switches == 1 && g_rm.st == RM_SWITCH); g_rm.tPh -= RM_SWITCH_MAX; CHECK(Go2(100) == N3MOVE_STAYED && !g_xw.active && !g_fd_want); g_game[0x58A] = 0;
    // no moment for it, and the run ends in the middle
    Fresh3(); g_game[0x58A] = 1; CHECK(RmMove(me, &a)); Go2(50); g_rm.t0 -= RM_ASK_MAX; CHECK(Go2(50) == N3MOVE_STAYED); g_game[0x58A] = 0;
    Fresh3(); g_fd_alpha = 0; CHECK(RmMove(me, &a)); Go2(30); CHECK(g_fd_want); PwTick(0); RmTick(0); CHECK(g_rm_state == N3MOVE_LOST && !g_fd_want && !g_pw.st); g_fd_alpha = 255;
}
int main(void) {
    InitializeCriticalSection(&g_logcs); snprintf(g_dir, sizeof g_dir, "%s", getenv("N3_RUN_TEST_LOG") ? getenv("N3_RUN_TEST_LOG") : "C:\\none");
    B = (uintptr_t)VirtualAlloc(0, 0x4800000, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE); CHECK(B != 0); if (!B) return 1;
    g_gr_known = 1; FakeScripts(); MakeGame(); Hook(); Swaps(); Moves();
    printf("%s trips_move_test: %d checks, %d failed\n", g_f ? "FAIL" : "PASS", g_n, g_f);
    fflush(stdout); TerminateProcess(GetCurrentProcess(), g_f != 0); return 0;
}
