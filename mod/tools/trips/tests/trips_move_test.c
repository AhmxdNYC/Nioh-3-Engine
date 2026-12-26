// trips_move_test.c - a run goes on in another arena (trips_run_move.h) on the made-up game of trips_ahead_test.c: dark until
// everything around him is there, with a loading screen when it takes longer; another world = the game's switch with the loading screen; no floor, a map that never loads, the end of the run. Exit 0 = PASS.
#define N3_AHEAD_GAME_ONLY
#include "trips_ahead_test.c"

static uint8_t g_mst[0x40];  // the game's mission state
#define MS_MISSION (*(uint32_t*)(g_mst + 0x28))
static int g_switches, g_switchTo, g_never; static uint32_t g_switchAt; static uint32_t g_startAsked;
static void FakeSwitch(uint8_t world, uint8_t journey, uint32_t start, uint32_t mode, void* prm) { (void)journey; (void)mode; CHECK(((uint8_t*)prm)[0xE] == 1); ++g_switches; g_switchTo = world; g_startAsked = start; g_switchAt = GetTickCount() | 1; g_game[0x58A] = 1; }
static void LoadMap(void) { if (g_switchAt && GetTickCount() - g_switchAt > 80 && g_switchTo != g_never) { g_stage[0x500] = (uint8_t)g_switchTo; g_game[0x58A] = 0; g_switchAt = 0; PL[0] = PL[2] = 9; } if (g_switchAt) MS_MISSION = 0; }  // the request names mission 0
static int g_inRun;  // the run's own ticks look on too, as in the game
static void RunTicks(void) { g_rn.tLook = GetTickCount(); RnTick(); SgTick(); }  // tLook: the guards of the saves are trips_run_test.c's
static float g_liftCam;  // how far away the camera was when the cover began to go
static int g_faded, g_said;  // g_said: how dark it was when it was last looked before the answer
static int Go2(uint32_t ms) {  // frames until the change is over
    const uint32_t t0 = GetTickCount(); g_faded = 0; g_liftCam = -1;
    while (GetTickCount() - t0 < ms && g_rm_state == N3MOVE_GOING) { LoadMap(); World(); if (g_inRun) RunTicks(); XwTick(); { const int in = !g_inRun || g_rn_st == RN_IN; PwTick(in); RmTick(in); } g_faded |= g_fd_want; if (g_rm.st == RM_LIFT) { if (g_liftCam < 0) g_liftCam = PcFar(); CHECK(!g_fd_want && !g_rm.cover); g_fd_alpha -= g_fd_alpha > 0 ? 15 : 0; g_said = (int)g_fd_alpha; } else if (g_fd_want) g_fd_alpha = 255; Sleep(5); }
    return (int)g_rm_state;
}
static N3ArenaPlace At2(int world, float x, float z) { N3ArenaPlace p; memset(&p, 0, sizeof p); p.size = sizeof p; p.world = world; p.pos[0] = x; p.pos[1] = 100; p.pos[2] = z; p.pos[3] = 45; strcpy(p.name, "Next"); return p; }
static void Fresh3(void) { Fresh2(); memset(&g_rm, 0, sizeof g_rm); memset(&g_ra, 0, sizeof g_ra); memset(&g_xw, 0, sizeof g_xw); memset(&g_xr, 0, sizeof g_xr); g_rm_state = 0; RmForget(); g_stage[0x500] = 0xB1; g_game[0x58A] = 0; g_switches = 0; g_switchAt = 0; g_never = -1; g_home.valid = 0; }
static void Ticks(int n) { for (int i = 0; i < n; ++i) { World(); RmTick(1); Sleep(5); } }
static void Moves(void) {
    char why[120]; const char* const me = "Roguelike"; N3ArenaPlace a = At2(0xB1, 51000, 2000), far1 = At2(0x96, 7000, 8000);
    Jump(B + 0x1BF7D68, (void*)FakeNop); Jump(B + 0x3B28FC, (void*)FakeNop); Jump(B + 0x22399B8, (void*)FakeSwitch);
    static uint8_t mm[0x40]; *(uint64_t*)(B + 0x47514D0) = (uint64_t)(uintptr_t)mm; *(uint64_t*)(mm + 8) = (uint64_t)(uintptr_t)g_mst;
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
    { const uint32_t t0 = GetTickCount(); CHECK(Go2(3000) == N3MOVE_THERE && GetTickCount() - t0 < 1300 && g_rm.in && g_rm.ahead > 300); } CHECK(g_faded && PL[0] == 51000 && g_puts == 1 && !g_ah.on && !g_switches && RmMoved() && !RmAway() && !g_rm.cover);
    // not loaded: a fade
    Fresh3(); CHECK(RmMove(me, &a) && Go2(3000) == N3MOVE_THERE && g_faded && !g_fd_want && PL[0] == 51000);
    // not everything is there: dark, then the loading screen, held; the caller keeps its enemies back (GOING)
    Fresh3(); Cells(9, 2); CHECK(RmMove(me, &a)); Go2(1200); CHECK(g_rm_state == N3MOVE_GOING && g_fd_want && g_pw.floor && !g_rm.cover); Go2(900); CHECK(g_rm.cover && g_el_held && g_rm_state == N3MOVE_GOING); Cells(9, 0); CHECK(Go2(3000) == N3MOVE_THERE && !g_fd_want && !g_el_held);
    // the rest never comes: in the end he is there all the same
    Fresh3(); Cells(9, 2); CHECK(RmMove(me, &a) && Go2(9000) == N3MOVE_THERE && g_pw.how == AR_STUCK && !g_fd_want && PL[0] == 51000); Cells(9, 0);
    // thought to be in, but no floor at first
    Fresh3(); CHECK(RmAhead(me, &a)); Ticks(1); g_ah.asked = 3; Ticks(90); g_ground = 0; Cells(9, 3); CHECK(RmMove(me, &a)); Go2(1000); CHECK(g_rm_state == N3MOVE_GOING && g_faded); g_ground = 1; Cells(9, 0); CHECK(Go2(3000) == N3MOVE_THERE && !g_fd_want);
    // never a floor: he stands where he was
    Fresh3(); g_ground = 2; CHECK(RmMove(me, &a)); Go2(600); g_pw.tPh -= PW_LAND_MAX; Go2(20); g_ground = 1; CHECK(Go2(3000) == N3MOVE_STAYED && PL[0] == 1000 && RmMoveState(why, sizeof why) == N3MOVE_STAYED && strstr(why, "floor") && !g_fd_want);
    // the answer comes when the cover is gone, not when it begins to go; and not for ever later
    Fresh3(); g_said = -1; CHECK(RmMove(me, &a) && Go2(5000) == N3MOVE_THERE && g_said == 0);
    // 12-25, 22:55:47: nothing is on its way, because the game has not listed the pieces yet; then they are there and not loaded, then loaded
    Fresh3(); g_noGround = 1; Cells(9, 0); CHECK(RmMove(me, &a)); Go2(3500); CHECK(g_rm_state == N3MOVE_GOING && g_pw.floor && g_fd_want && g_rm.cover);
    g_noGround = 0; g_wide.state = 0; Cells(9, 0); Go2(1000); CHECK(g_rm_state == N3MOVE_GOING && g_fd_want && g_pw.ar.last.known == 1 && !g_pw.ar.last.loaded); g_wide.state = 3; *(int32_t*)(g_cobj[8] + 0x1EC) = 1; Go2(1000); CHECK(g_rm_state == N3MOVE_GOING && g_fd_want);
    g_wide.state = 5; *(int32_t*)(g_cobj[8] + 0x1EC) = 0; CHECK(Go2(3000) == N3MOVE_THERE && g_pw.how == AR_READY && !g_fd_want);
    // 12-26, 00:06:52 and 01:28:41: 1000 m away and loaded ahead, the cover went after 1.6 s and the camera was still 950 m behind. It is with him when the cover goes
    { N3ArenaPlace k = At2(0xB1, 101000, 2000); Fresh3(); CHECK(RmMove(me, &k) && Go2(3000) == N3MOVE_THERE && PL[0] == 101000 && g_liftCam >= 0 && g_liftCam < PC_NEAR && g_camResets == 1);
      // the first reset does nothing: the next one does, still dark
      Fresh3(); g_camDeaf = 1; CHECK(RmMove(me, &k) && Go2(4000) == N3MOVE_THERE && g_liftCam < PC_NEAR && g_camResets == 2);
      // no reset works: the enemies wait (GOING), but not for ever
      Fresh3(); g_camDeaf = 99; CHECK(RmMove(me, &k)); Go2(2500); CHECK(g_rm_state == N3MOVE_GOING && g_fd_want && g_pw.floor); { const uint32_t t0 = GetTickCount(); CHECK(Go2(6000) == N3MOVE_THERE && GetTickCount() - t0 < 3000 && g_liftCam > PC_NEAR && !g_fd_want); }
      // the camera cannot be found on this game version: nobody waits for it
      Fresh3(); *(uint64_t*)(B + 0x4751490) = 0; g_camDeaf = 99; CHECK(PcFar() < 0); *(uint8_t*)(B + 0x3B3B1C) = 0; { const uint32_t t0 = GetTickCount(); CHECK(RmMove(me, &k) && Go2(4000) == N3MOVE_THERE && GetTickCount() - t0 < 2500 && g_pc.res == -1); } CamHook(); }
    // a place without any piece: not for ever
    Fresh3(); g_noGround = 1; Cells(9, 0); CHECK(RmMove(me, &a)); Go2(1500); g_pw.ar.t0 -= AR_BARE_MS; CHECK(Go2(2000) == N3MOVE_THERE && g_pw.how == AR_BARE); g_noGround = 0; Cells(9, 0);
    // another map, its pieces not listed yet either
    Fresh3(); CHECK(RmMove(me, &far1)); { const uint32_t t0 = GetTickCount(); while (g_rm.st != RM_LAND && GetTickCount() - t0 < 5000) Go2(5); } g_noGround = 1; Cells(9, 0); Go2(2500); CHECK(g_rm_state == N3MOVE_GOING && g_fd_want); g_noGround = 0; Cells(9, 0); CHECK(Go2(3000) == N3MOVE_THERE && !g_fd_want);
    // another map
    Fresh3(); CHECK(RmMove(me, &far1) && Go2(6000) == N3MOVE_THERE && g_switches == 1 && g_switchTo == 0x96 && g_startAsked == 22 && CurWorld() == 0x96 && g_liftCam >= 0 && g_liftCam < PC_NEAR && PL[0] == 7000 && g_faded && !g_fd_want && RmAway() && !g_home.valid && !g_xw.active);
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
// The run looks on while the game changes maps (12-25, 20:18: New run after a death, Mibu 0x96 -> 0xE0, thrown out to the title in the first moment without a load):
// the mission reads 0 from the switch on. First map to second (New run), second to third (act 2), and a switch that did not work and leads back
static void RunLooksOn(void) {
    const char* const me = "Roguelike"; N3ArenaPlace to[2] = {At2(0x96, 7000, 8000), At2(0xB1, 51000, 2000)};
    Fresh3(); strcpy(g_rn.owner, me); g_rn_st = RN_IN; g_rn_hold.on = g_rn_files.on = 1; g_rn_over = 0; g_inRun = 1;
    g_sa_mission = 0xCC96; g_sa_st = SA_IN; SaBegin(&g_sa, SA_IN, GetTickCount()); MS_MISSION = 0xCC96;
    for (int k = 0; k < 2; ++k) {
        CHECK(RmMove(me, &to[k]) && Go2(6000) == N3MOVE_THERE && CurWorld() == to[k].world && MS_MISSION == 0 && g_rn_st == RN_IN && g_sa_st == SA_IN && RmAway());
        for (const uint32_t t0 = GetTickCount(); GetTickCount() - t0 < 800;) { RunTicks(); Sleep(5); }  // the trip's own rule waits half a second
        CHECK(g_rn_st == RN_IN && g_sa_st == SA_IN && g_sa_mission == 0xCC96 && RnReady(me));
    }
    CHECK(RmMove(me, &to[0])); { const uint32_t t0 = GetTickCount(); while (g_rm.st != RM_LAND && g_rm_state == N3MOVE_GOING && GetTickCount() - t0 < 5000) Go2(5); }
    g_ground = 2; Go2(100); g_pw.tPh -= PW_LAND_MAX; Go2(20); g_ground = 1; CHECK(Go2(6000) == N3MOVE_STAYED && CurWorld() == 0xB1 && g_rn_st == RN_IN && g_sa_st == SA_IN);
    MS_MISSION = 0x1CBC; RunTicks(); CHECK(g_rn_st != RN_IN);  // a real mission is still the end of it
    g_inRun = 0; g_rn_st = RN_IN; g_sa.st = SA_OFF; g_sa_st = SA_OFF; g_sa_mission = 0;
}
int main(void) {
    InitializeCriticalSection(&g_logcs); snprintf(g_dir, sizeof g_dir, "%s", getenv("N3_RUN_TEST_LOG") ? getenv("N3_RUN_TEST_LOG") : "C:\\none");
    B = (uintptr_t)VirtualAlloc(0, 0x4800000, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE); CHECK(B != 0); if (!B) return 1;
    g_gr_known = 1; FakeScripts(); MakeGame(); Hook(); Swaps(); Moves(); RunLooksOn();
    printf("%s trips_move_test: %d checks, %d failed\n", g_f ? "FAIL" : "PASS", g_n, g_f);
    fflush(stdout); TerminateProcess(GetCurrentProcess(), g_f != 0); return 0;
}
