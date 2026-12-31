// boss_reset_test.c - 'Boss instant reset' (training/boss_reset.h, player/boss_reset_hit.h, boss_reset_calc.h) in a stand-in world: one boss or two, the
// refill service, the clock. No game.
// Build: py -m ziglang cc -target x86_64-windows-gnu tests/boss_reset_test.c -o build/boss_reset_test.exe
#include <windows.h>
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <math.h>
#include "../../n3engine/src/core_api.h"
#include "../../shared/abi/n3svc.h"
#include "../../shared/abi/combat_abi.h"
#include "../../shared/abi/trips_abi.h"
#include "../../practice/practice_stats.h"
#define __try if (1)
#define __except(x) else
#define N3T_SLOTS 4
#define BV_REFILL 4
static DWORD g_now = 100000;
#define GetTickCount() g_now
static char g_ini[8][64]; static int g_inis;
#define WritePrivateProfileStringA(s, k, v, f) (void)snprintf(g_ini[g_inis++ & 7], 64, "%s.%s=%s", s, k, v)
#define GetPrivateProfileIntA(s, k, d, f) (d)
#define GetModuleHandleW(n) ((HMODULE)1)
static void Log(const char* f, ...) { (void)f; }
static void PSkip_Off(const char* a, const char* b, const char* c) { (void)a; (void)b; (void)c; }
static void TrIniPath(char* p) { *p = 0; }
// ---- the world
typedef struct { uint8_t pad[0x110]; float at[4]; uint64_t hp, top; int ai, seen, dark, act, gone; } Actor;
static Actor A[2], P;
static uint32_t g_slot_native[N3T_SLOTS], g_slot_chr[N3T_SLOTS]; static uint8_t g_slot_norec[N3T_SLOTS]; static uint64_t g_slot_act[N3T_SLOTS];
static uint8_t g_gs[4]; static int g_mod = 1, g_phmode, g_session, g_online, g_hazard, g_warps, g_places, g_refills, g_recovers, g_entered, g_dead;
static struct { int session; } g_rf;
static struct { int active; } g_tr; static int g_retries; static void TrainRetry(const char* w) { (void)w; ++g_retries; }
static char g_said[160];
static PstCfg g_pst;
static int64_t g_round;
static Actor* Act(uint64_t a) { return (Actor*)a; }
static const uint8_t* GameState(void) { return g_gs; }
static uint64_t PlayerChar(void) { return (uint64_t)&P; }
static int TrModOn(void) { return g_mod; }
static int PhMode(void) { return g_phmode; }
static int PhSession(void) { return g_session; }
static int CdOnlineRead(void) { return g_online; }
static int NativeSlotAlive(int s) { return g_slot_act[s] && Act(g_slot_act[s])->hp > 0 && !g_gs[2]; }
static int ActorInTable(uint64_t a) { return !Act(a)->gone; }
static int ActorHp(uint64_t a, uint64_t* c, uint64_t* m) { *c = Act(a)->hp; *m = Act(a)->top; return 1; }
static uint64_t ActorCtrl(uint64_t a) { return a; }
static uint32_t IhReadAction(uint64_t a) { return (uint32_t)Act(a)->act; }
static void DrForceNative(uint64_t a, uint32_t id) { Act(a)->act = (int)id; ++g_entered; }
static void IhNativeAi(uint64_t a, int on) { Act(a)->ai = on; }
static int BhAiOn(uint64_t a) { return Act(a)->ai; }
static int ByFade(uint64_t a, float t) { Act(a)->seen = t > 0; return 1; }
static int DrIsOn(uint64_t a) { return Act(a)->dark; }
static void DrSet(uint64_t a, int on) { Act(a)->dark = on; }
static void MstFresh(uint64_t a) { (void)a; }  // moves/move_states_game.h
static int BvSetEx(int s, int what, int v, int keep) { (void)what; (void)v; (void)keep; Actor* a = Act(g_slot_act[s]); a->hp = a->top; return 1; }
static int BossPlace(uint64_t a, const float* p, float y, const char* w) { (void)y; (void)w; memcpy(Act(a)->at, p, 12); ++g_places; return 1; }
static int PlayerPos(float o[4]) { memcpy(o, P.at, 16); return 1; }
static float CamYawDeg(void) { return 90.0f; }
static int PlayerRecoveryWarp(const float* p) { memcpy(P.at, p, 12); ++g_warps; return 1; }
static void PlayerRecoverFull(void) { ++g_recovers; }
static void BhkSay(const char* f, ...) { va_list a; va_start(a, f); vsnprintf(g_said, sizeof g_said, f, a); va_end(a); }
static int PhDamageEntryInstall(void) { return 1; }
static uint32_t g_caps = N3CB_CAP_HP | N3CB_CAP_ATTACKER | N3CB_CAP_JUDGE;
static uint32_t TcbWant(uint32_t c, const char* w) { (void)w; return c & g_caps; }
static int Rd64(uint64_t p, uint64_t* v) { *v = *(uint64_t*)p; return 1; }
static int PlayerNativeHazard(uint64_t a) { (void)a; return g_hazard; }
// ---- the services
static int g_beginSays = 1, g_run; static char g_trial[32];
static int TBegin(const char* o) { if (g_beginSays == 1) snprintf(g_trial, sizeof g_trial, "%s", o); return g_beginSays; }
static int TAgain(const char* o) { if (strcmp(o, g_trial)) return 0; ++g_refills; return 1; }
static void TEnd(const char* o) { if (!strcmp(o, g_trial)) g_trial[0] = 0; }
static int TRun(char* w, int n) { (void)w; (void)n; return g_run; }
static N3TripsApi g_trips; static N3CombatApi g_cbt;
static int CRound(const char* o, const char* w) { (void)o; (void)w; return (int)++g_round; }
static const N3CombatApi* Tcb(void) { return &g_cbt; }
#define N3ToolGet(s, v, d) ((const void*)&g_trips)
#include "../../training/player/player_hp.h"
static volatile LONG g_brs_live;
static int PhSurviveApply(uint64_t hp, int dmg) {  // as player_hp_entry.h: writes the health first when the plan says so
    if (g_dead) return -1;
    uint64_t pre = 0; const int d = PhSurviveHit(*(uint64_t*)(hp + 0x20), P.top, dmg, &pre);
    if (pre) *(uint64_t*)(hp + 0x20) = pre;
    return d;
}
#include "../../training/player/death_mode.h"
#include "../../training/player/boss_reset_hit.h"
#include "../../training/boss_reset.h"
static int g_n, g_bad;
#define CHECK(c) do { ++g_n; if (!(c)) { ++g_bad; printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)
static struct { uint8_t pad[0x20]; uint64_t cur; } g_hp;
static void Go(int ms) { for (; ms > 0; ms -= 10) { g_now += 10; BrsTick(); } }
static int Hit(int dmg) { const int d = BrsHit(PlayerChar(), (uint64_t)&g_hp, dmg, dmg, "test"); g_hp.cur = (uint64_t)d >= g_hp.cur ? 0 : g_hp.cur - (uint64_t)d; return d; }
static void Fresh(int bosses) {  // nobody there, then `bosses` bosses rise 400 units away
    memset(g_slot_act, 0, sizeof g_slot_act); Go(20);
    memset(A, 0, sizeof A); memset(&P, 0, sizeof P); P.top = 1000; g_hp.cur = 1000; g_hazard = g_dead = 0;
    g_warps = g_places = g_refills = g_recovers = g_entered = 0;
    for (int i = 0; i < bosses; ++i) { A[i].at[0] = 400.0f; A[i].at[2] = 50.0f * i; A[i].hp = A[i].top = 5000; A[i].ai = 1; A[i].seen = 1; A[i].act = i ? 5 : 0x4E53; g_slot_act[i] = (uint64_t)&A[i]; g_slot_native[i] = 7; g_slot_chr[i] = 1; }
    Go(50); for (int i = 0; i < bosses; ++i) A[i].act = 5;
}
int main(void) {
    g_trips.hdr.size = sizeof g_trips; g_trips.hdr.version = N3_TRIPS_VERSION; g_trips.try_begin = TBegin; g_trips.try_again = TAgain; g_trips.try_end = TEnd; g_trips.run_state = TRun;
    g_cbt.hdr.size = sizeof g_cbt; g_cbt.hdr.version = N3_COMBAT_VERSION; g_cbt.fight_round = CRound;
    // off: nothing is asked for, a deadly hit is the game's
    Fresh(1); CHECK(!g_brs_live && !g_trial[0] && !g_brs_can && Hit(5000) == 5000 && g_hp.cur == 0);
    g_brs.online = 0; CHECK(BrsSet(1) == 1 && !strcmp(g_ini[0], "Summon.BossInstantReset=1"));
    // a fight: ordinary hits are the game's, a deadly one starts it again
    Fresh(1); CHECK(g_brs_live && !strcmp(g_trial, BRS_OWNER) && g_brs.b[0].entrance == 0x4E53);
    CHECK(Hit(300) == 300 && g_hp.cur == 700 && Hit(600) == 600 && g_hp.cur == 100); Go(500); CHECK(!g_refills);
    P.at[0] = 390; A[0].at[0] = 380; A[0].hp = 60; A[0].dark = 1;
    { const int64_t r = g_round; const int d = Hit(5000); CHECK(d < 5000 && g_hp.cur >= 350 && !g_refills); Go(300);
      CHECK(g_refills == 1 && !g_recovers && g_warps == 1 && P.at[0] == 0 && g_places == 1 && A[0].at[0] == 400 && A[0].hp == 5000 && !A[0].dark && g_round == r + 1); }
    // he waits unseen; the game switching his AI on does not wake him; the player's own start does not either
    CHECK(!A[0].ai && !A[0].seen && g_brs.waits); A[0].ai = 1; Go(200); CHECK(!A[0].ai);
    { const int64_t r = g_round; const int e = g_entered; P.at[0] = 150; Go(30); CHECK(A[0].ai == 1 && A[0].seen && g_entered == e + 1 && g_round == r + 1 && !g_brs.waits); }
    // the same again, this time he is hit from afar
    P.at[0] = 0; Hit(9999); Go(300); CHECK(g_refills == 2 && !A[0].ai); A[0].hp -= 10; Go(30); CHECK(A[0].ai == 1);
    // killed: over, the trial ends
    A[0].hp = 0; Go(30); CHECK(g_brs.slot < 0 && !g_trial[0] && !g_brs_live && Hit(9999) == 9999);
    // two bosses: both wait, one wakes both; the second has no entrance and stays in sight. One that fell stays down, the fight goes on
    Fresh(2); Hit(9999); Go(300); CHECK(!A[0].ai && !A[1].ai && !A[0].seen && A[1].seen && g_places == 2); P.at[0] = 200; Go(30); CHECK(A[0].ai && A[1].ai);
    A[0].hp = 0; A[0].gone = 1; Go(30); CHECK(g_brs_live && !strcmp(g_trial, BRS_OWNER)); g_hp.cur = 10; Hit(50); Go(300); CHECK(A[0].hp == 0 && !A[1].ai);
    BrsSet(0); Go(30); CHECK(A[1].ai && !g_brs_live); BrsSet(1);  // switched off while he waits: he is let go
    // no reset: Infinite health, a session of ours, a run, online, a load, the mod off, a fall, a boss without a record, a refused refill
    Fresh(1); g_phmode = 1; Go(30); CHECK(!g_brs_live); g_phmode = 0; g_session = 1; Go(30); CHECK(!g_brs_live); g_session = 0; g_run = N3RUN_IN; Go(30); CHECK(!g_brs_live); g_run = 0;
    g_mod = 0; Go(30); CHECK(!g_brs_live); g_mod = 1; Go(30); CHECK(g_brs_live); g_online = 1; Go(1100); CHECK(!g_brs_live); g_online = -1; Go(1100); CHECK(!g_brs_live); g_online = 0; Go(1100); CHECK(g_brs_live);
    g_hazard = 1; CHECK(Hit(9999) == 9999); g_hazard = 0; g_hp.cur = 500; g_dead = 1; CHECK(Hit(9999) == 9999); g_dead = 0;
    g_gs[2] = 1; Go(30); CHECK(!g_brs_live); g_gs[2] = 0;
    Fresh(0); g_slot_norec[0] = 1; g_slot_act[0] = (uint64_t)&A[0]; A[0].hp = A[0].top = 9; Go(100); CHECK(!g_brs_live && g_brs.slot < 0); g_slot_norec[0] = 0;
    g_beginSays = -1; Fresh(1); Go(3500); CHECK(!g_brs_live && g_brs.begun == -1); g_beginSays = 1; Go(500); CHECK(!g_brs_live);
    // online while he waits: let go
    Fresh(1); Hit(9999); Go(300); CHECK(!A[0].ai); g_online = 1; Go(1100); CHECK(A[0].ai && A[0].seen); g_online = 0;
    // another mod took the trial: at least the health
    Fresh(1); Go(1100); snprintf(g_trial, sizeof g_trial, "ComboTrials"); Hit(9999); Go(300); CHECK(!g_refills && g_recovers == 1); Fresh(0); CHECK(!strcmp(g_trial, "ComboTrials"));
    // Shift + P: a round of ours, a run, this fight, once more while he waits, with Infinite health, no fight (the switch)
    Fresh(1); g_tr.active = 1; BrsKey(); CHECK(g_retries == 1 && !g_refills); g_rf.session = 1; BrsKey(); CHECK(g_retries == 1 && !g_refills && strstr(g_said, "run")); g_tr.active = g_rf.session = 0;
    Go(1100); CHECK(g_brs_live); BrsKey(); CHECK(g_refills == 1 && !A[0].ai && g_cfg_brs); BrsKey(); CHECK(g_refills == 1); P.at[0] = 200; Go(30); CHECK(A[0].ai);
    g_phmode = 1; Go(30); BrsKey(); CHECK(g_refills == 1 && g_cfg_brs && strstr(g_said, "Infinite")); g_phmode = 0;
    Fresh(0); BrsKey(); CHECK(!g_cfg_brs && strstr(g_said, "OFF")); BrsKey(); CHECK(g_cfg_brs && strstr(g_said, "ON"));
    // Normal death: a deadly hit is the game's, the key still starts the fight again
    CHECK(DmSet(1) == 1); Fresh(1); CHECK(g_brs_live && Hit(9999) == 9999); Go(300); CHECK(!g_refills); g_hp.cur = 1000; BrsKey(); CHECK(g_refills == 1 && !A[0].ai); DmSet(0); BrsWake("test", 0);
    // the calculations
    CHECK(BrsWakeRadius(0) == 400 && BrsWakeRadius(400) == 300 && BrsWakeRadius(9000) == 1200 && !BrsLethal(0, 5) && BrsLethal(5, 5) && !BrsLethal(6, 5) && !BrsLethal(5, -5));
    // a version without the lethal decision: off, and said once
    g_brs_can = 0; g_caps = N3CB_CAP_HP | N3CB_CAP_ATTACKER; Fresh(1); Go(100); CHECK(g_brs_can == -1 && !g_brs_live && Hit(9999) == 9999);
    printf("boss_reset_test: %d checks, %d failed\n", g_n, g_bad);
    return g_bad != 0;
}
