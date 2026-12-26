// trips_leave_test.c - when an arena trip is over, and what that means for the player's items and gear (trips_keepgear*.h, trips_guard.h):
// the player leaves a trip without Return (a real lesson, a real mission, the title screen and another save), Return gives up, the game
// stashed the items while the guards did not work, and a switch into the dojo's world with no working guards. The whole tool on the fake
// game image and script natives of trips_keepgear_test.c. Exit 0 = PASS.
#include <windows.h>
static DWORD g_skip; static DWORD TestTicks(void) { return 0x10000000u + g_skip; }  // only the test moves it: a slow PC changes nothing
#define GetTickCount TestTicks
#define Sleep(ms) ((void)(g_skip += (DWORD)(ms)))  // nobody waits: the tool's clock jumps
#define main keepgear_main
#include "trips_keepgear_test.c"
#undef main
#define ST ((uint8_t*)(uintptr_t)*(uint64_t*)(B + 0x45B9E58))
#define GM ((uint8_t*)(uintptr_t)*(uint64_t*)(B + 0x4759910))
#define MI ((uint8_t*)(uintptr_t)((uint64_t*)(uintptr_t)*(uint64_t*)(B + 0x47514D0))[1])
#define TAB ((uint8_t*)(uintptr_t)*(uint64_t*)(B + 0x4745348))
enum { DOJO = 0xDF, HOME = 0xB1, M_HOME = 1, M_DOJO = 0x1CBC, M_ARENA = 0x34, M_LESSON = 0x2000 };
enum { RESERVE = 0, CLEAR = 3, KIT = 4, KIT_ITEM = 8, SHORTCUT = 11 };
static uint64_t g_player;
static void At(int world, uint32_t mission, int loading) { ST[0x500] = (uint8_t)world; ST[0x889] = 5; *(uint32_t*)(MI + 0x28) = mission; GM[0x58A] = GM[0x592] = (uint8_t)loading; }
static void Player(int there) { *(uint64_t*)(TAB + 0x1338) = *(uint64_t*)(TAB + 0x1360) = there ? g_player : 0; }
static int Ran(int i) { return (int)Script(i); }
static int AllRun(void) { return Ran(RESERVE) && Ran(CLEAR) && Ran(KIT) && Ran(KIT_ITEM) && Ran(SHORTCUT); }
static void For(int ms) { for (int t = 0; t < ms; t += 260) TICK(); }
static void Clean(void) {
    KeepGearEnd("test"); GdTick(1); GdTick(0); g_reserved = 0; Player(1); At(HOME, M_HOME, 0); For(3700);
    g_restoreN = 0; g_home.valid = 0; memset(&g_rh, 0, sizeof g_rh); memset(&g_tn, 0, sizeof g_tn); g_gd_state = GD_WORKS;
}
static void Case(const char* name) { printf("-- %s\n", name); Clean(); }
static void NativeTrip(uint32_t mission) { N3TripReq r = Req(mission); g_tp_api.trip_began(&r); }

static void RealLesson(void) {
    Case("an arena trip in place, no Return; then a real lesson");
    KeepGearBegin(M_ARENA, HOME); For(520); CHECK(g_val == N3TRIP_KEEPGEAR_TRIP);
    At(HOME, M_LESSON, 0); At(DOJO, M_LESSON, 1); CHECK(AllRun());  // its script already calls while it loads
    At(DOJO, M_LESSON, 0); CHECK(AllRun());                          // and before the tool's next tick
    TICK(); CHECK(AllRun() && g_val == N3TRIP_KEEPGEAR_NONE); For(3600); CHECK(!g_kg.cur.mission);
    Case("in the arena of a lesson in place; then that very lesson for real");
    At(DOJO, 0, 0); KeepGearBegin(M_DOJO, DOJO); TICK(); CHECK(!Ran(RESERVE) && !Ran(KIT));
    At(DOJO, M_DOJO, 1); TICK(); At(DOJO, M_DOJO, 0); CHECK(AllRun());
    Case("a trip taken inside a real lesson; then the lesson again");
    At(DOJO, M_LESSON, 0); KeepGearBegin(M_DOJO, DOJO); TICK(); CHECK(!Ran(RESERVE));
    At(DOJO, M_LESSON, 1); TICK(); At(DOJO, M_LESSON, 0); CHECK(AllRun());
    Case("a lesson reached with Fight now; then another, real one");
    NativeTrip(M_DOJO); At(DOJO, M_DOJO, 1); CHECK(!Ran(RESERVE)); TICK(); At(DOJO, M_DOJO, 0); TICK(); CHECK(!Ran(CLEAR) && !Ran(KIT));
    At(DOJO, M_LESSON, 1); TICK(); At(DOJO, M_LESSON, 0); CHECK(AllRun());
}
static void StillProtected(void) {  // what must not count as leaving
    Case("a retry of the trip's own lesson");
    NativeTrip(M_DOJO); At(DOJO, M_DOJO, 1); TICK(); At(DOJO, M_DOJO, 0); TICK();
    At(DOJO, M_HOME, 0); TICK(); At(DOJO, 0, 1); TICK(); CHECK(!Ran(RESERVE)); At(DOJO, M_HOME, 0); CHECK(!Ran(RESERVE) && !Ran(KIT)); TICK();
    At(DOJO, M_DOJO, 0); CHECK(!Ran(RESERVE) && !Ran(CLEAR) && !Ran(KIT)); For(3600); CHECK(!Ran(RESERVE) && g_kg.cur.mission == M_DOJO);
    Case("a load in the home mission during a trip in place (death, shrine travel)");
    KeepGearBegin(M_ARENA, HOME); TICK(); At(HOME, M_HOME, 1); TICK(); At(HOME, M_HOME, 0); For(3600); CHECK(g_val == N3TRIP_KEEPGEAR_TRIP);
}
static void RealMission(void) {
    Case("a trip in place; then a real mission in the same world");
    KeepGearBegin(M_ARENA, HOME); For(520);
    At(HOME, 0x300, 1); TICK(); At(HOME, 0x300, 0); CHECK(AllRun()); For(4000); CHECK(!g_kg.cur.mission && g_val == N3TRIP_KEEPGEAR_NONE && AllRun());
}
static void OtherSave(void) {
    Case("a trip in place; then the title screen and a save in the same world and mission");
    KeepGearBegin(M_ARENA, HOME); For(520);
    At(HOME, M_HOME, 1); Player(0); TICK(); At(HOME, M_HOME, 0); For(2600); At(HOME, M_HOME, 1); TICK(); Player(1); At(HOME, M_HOME, 0); TICK();
    CHECK(!g_kg.cur.mission && g_val == N3TRIP_KEEPGEAR_NONE && AllRun());
    Case("a lesson reached with Fight now; then the title screen");
    NativeTrip(M_DOJO); Player(0); For(5200); CHECK(!Ran(RESERVE));  // a slow start of it is not the title screen
    At(DOJO, M_DOJO, 1); TICK(); At(DOJO, M_DOJO, 0); For(5200); CHECK(!Ran(RESERVE) && !Ran(KIT)); Player(1); TICK();
    At(HOME, 0, 1); Player(0); TICK(); At(DOJO, 0, 0); For(2600); CHECK(!g_kg.cur.mission);
    Case("a moment without a player is not the title screen");
    KeepGearBegin(M_ARENA, HOME); For(520); Player(0); For(1000); Player(1); For(2600); CHECK(g_kg.cur.mission == M_ARENA);
}
static void SafetyNet(void) {
    Case("the guards do not work: a real lesson keeps its own stash");
    g_gd_state = GD_FAILED; KeepGearBegin(M_ARENA, HOME); TICK();
    At(DOJO, M_LESSON, 1); g_reserved = 1; TICK(); At(DOJO, M_LESSON, 0); For(4200); CHECK(g_restoreN == 0 && g_reserved);  // never in the lesson
    g_reserved = 0; At(HOME, M_HOME, 1); TICK(); At(HOME, M_HOME, 0); For(4200); CHECK(g_restoreN == 0);  // the lesson gave everything back itself
    Case("the items were stashed during the trip: given back, but not in a lesson that follows");
    g_gd_state = GD_FAILED; KeepGearBegin(M_ARENA, HOME); TICK(); g_reserved = 1; TICK(); KeepGearEnd("test");
    At(HOME, M_LESSON, 0); TICK(); At(DOJO, M_LESSON, 1); TICK(); At(DOJO, M_LESSON, 0); For(4200); CHECK(g_restoreN == 0);
    At(HOME, M_HOME, 1); TICK(); At(HOME, M_HOME, 0); For(4200); CHECK(g_restoreN == 1 && !g_reserved);
    Case("stashed before the tool's first tick of the trip");
    NativeTrip(M_DOJO); g_reserved = 1; TICK(); At(DOJO, M_DOJO, 1); TICK(); At(DOJO, M_DOJO, 0); TICK(); At(HOME, M_HOME, 0); For(4200); CHECK(g_restoreN == 1);
}
static void Return(uint32_t homeMission, int ms) { g_home.valid = 1; g_home.world = HOME; g_home.mission = homeMission; CHECK(TpReturnHome() == 1); RhTick(); Sleep((DWORD)ms); RhTick(); RhTick(); }
static void ReturnGivesUp(void) {
    Case("Return gives up in the dojo: protected until the player has left");
    NativeTrip(M_DOJO); At(DOJO, M_DOJO, 1); TICK(); At(DOJO, M_DOJO, 0); TICK();
    Return(M_HOME, 1200); CHECK(!g_rh.active); TICK();
    At(DOJO, M_DOJO, 1); TICK(); At(DOJO, M_DOJO, 0); CHECK(!Ran(RESERVE) && !Ran(CLEAR) && !Ran(KIT));  // a retry
    At(HOME, M_HOME, 1); TICK(); At(HOME, M_HOME, 0); TICK(); CHECK(!g_kg.cur.mission && g_val == N3TRIP_KEEPGEAR_NONE);
    Case("the same when it runs out of time");
    NativeTrip(M_DOJO); At(DOJO, M_DOJO, 1); TICK(); At(DOJO, M_DOJO, 0); TICK();
    g_home.valid = 1; g_home.world = HOME; g_home.mission = M_HOME; TpReturnHome(); RhTick(); g_rh.t0 = GetTickCount() - 100000; RhTick(); CHECK(!g_rh.active); TICK(); CHECK(!Ran(RESERVE));
    Case("with nothing at stake it ends the trip as before");
    KeepGearBegin(M_ARENA, HOME); TICK(); Return(0x77, 1200); CHECK(!g_rh.active && !g_kg.cur.mission);
}
static void NoRow(void) {
    Case("a lesson the tool's table does not have: its kit before its first strip call");
    const int rows = g_nrows; g_nrows = 0; NativeTrip(M_DOJO); At(DOJO, M_DOJO, 1); CHECK(!Ran(KIT)); TICK(); At(DOJO, M_DOJO, 0); CHECK(!Ran(KIT) && !Ran(RESERVE)); g_nrows = rows;
    Case("the game's data was not scanned: the dojo's world is known anyway");
    as_kg_worlds[DOJO] = 0; NativeTrip(M_DOJO); CHECK(!Ran(KIT) && g_val == N3TRIP_KEEPGEAR_SANDBOX); as_kg_worlds[DOJO] = 1;
}
// a switch into another world with no mission: the world's own script may take the gear
static int g_warps; static void FakeWarp(uint8_t w, uint8_t j, uint32_t s, uint32_t m, void* p) { GAME_ALIGNED(p, 16); (void)w; (void)j; (void)s; (void)m; ++g_warps; }
static void FakeNop(void) {}
static int Switch(uint32_t mission) { memset(&g_xw, 0, sizeof g_xw); g_warps = 0; ArenaRow* r = FindRow(mission); const int ok = r && g_dr_api.Start(r, 1); CHECK(ok == g_warps); memset(&g_xw, 0, sizeof g_xw); return ok; }
static void OtherWorld(void) {
    Case("a switch into the dojo's world with no working guards");
    Jump(B + 0x1BF7D68, (void*)FakeNop); Jump(B + 0x3B28FC, (void*)FakeNop); Jump(B + 0x22399B8, (void*)FakeWarp); g_cfg_xforce = 0; g_cfg_xpre = 0;
    const int bad[] = {GD_FAILED, GD_STARTING};
    for (int i = 0; i < 2; ++i) { g_gd_state = bad[i]; At(HOME, M_HOME, 0); CHECK(!Switch(M_DOJO)); At(0xA0, M_HOME, 0); CHECK(Switch(M_ARENA)); At(HOME, M_HOME, 0); }
    g_gd_state = GD_WORKS; CHECK(Switch(M_DOJO)); g_gd_state = GD_OFF; CHECK(Switch(M_DOJO));  // working, or the player's own choice
    g_gd_state = GD_WORKS;
}
#ifndef TRIPS_FAKE_GAME_ONLY  // trips_gate_test.c uses the game above
int main(void) {
    ToolWithoutTraining(); Guards();
    as_kg_worlds[DOJO] = 1; as_kg_known = 1; g_player = *(uint64_t*)(TAB + 0x1338);
    g_rows[0].mission = M_DOJO; g_rows[0].world = DOJO; g_rows[1].mission = M_ARENA; g_rows[1].world = HOME; g_nrows = 2;
    RealLesson(); StillProtected(); RealMission(); OtherSave(); SafetyNet(); ReturnGivesUp(); NoRow(); OtherWorld();
    printf("%s trips_leave_test: %d checks, %d failed\n", g_f ? "FAIL" : "PASS", g_n, g_f);
    fflush(stdout); TerminateProcess(GetCurrentProcess(), g_f != 0); return 0;
}
#endif
