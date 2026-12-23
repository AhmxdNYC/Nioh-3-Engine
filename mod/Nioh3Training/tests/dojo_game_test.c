// dojo_game_test.c - the REAL training/dojo/dojo_game.h (DojoTick, the hit user, the menu calls) on made-up actors, a made-up Combat
// tool that runs the user like tools/combat/combat_hits.h does, and a made-up Bosses tool. Every game read is counted: off = none.
#include <windows.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "../../n3engine/src/core_api.h"
#include "../../shared/abi/combat_abi.h"
#include "../../shared/abi/bosses_abi.h"
#include "../../training/dojo/dojo_calc.h"
static int g_n, g_bad;
#define CHECK(c) do { ++g_n; if (!(c)) { ++g_bad; printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)

// ---- what training.c gives the header ----
#define N3T_SLOTS 3
#define NF_N 2
static int g_reads, g_logged; static char g_lastLog[512];
static void Log(const char* f, ...) { va_list a; va_start(a, f); vsnprintf(g_lastLog, sizeof g_lastLog, f, a); va_end(a); ++g_logged; }
static DWORD g_clock = 1000;
#define GetTickCount() (g_clock)
typedef struct { uint64_t w[0x80]; } Actor;    // +4 handle, +3A0 status
typedef struct { uint64_t w[0x20]; } Status;   // +48 dead, +50 max, +58 HP
static Actor g_act[6]; static Status g_st[6]; static int g_team[6], g_in[6], g_soul[6];
#define A(i) ((uint64_t)&g_act[i])
#define HP(i) g_st[i].w[11]
#define HPOBJ(i) ((uint64_t)&g_st[i] + 0x38)
static int Idx(uint64_t a) { for (int i = 0; i < 6; ++i) if (A(i) == a) return i; return -1; }
static uint64_t PlayerChar(void) { ++g_reads; return A(0); }
static int Actors(uint64_t* o, int max) { ++g_reads; int n = 0; for (int i = 0; i < 6 && n < max; ++i) if (g_in[i]) o[n++] = A(i); return n; }
static int ActorTeam(uint64_t a) { ++g_reads; const int i = Idx(a); return i < 0 ? -999 : g_team[i]; }
static int PstSoulActor(uint64_t a) { ++g_reads; return g_soul[Idx(a)]; }
static int Rd64(uint64_t a, uint64_t* o) { ++g_reads; *o = *(uint64_t*)a; return 1; }
static uint8_t g_gs[4]; static const uint8_t* GameState(void) { ++g_reads; return g_gs; }
static uint32_t g_mission; static int g_world = 0xDF, g_lessonCtx;
static int MsRead(uint32_t* m, uint8_t* j, uint32_t* o) { ++g_reads; *m = g_mission; *j = 0; *o = 0; return 1; }
static int CurWorld(void) { ++g_reads; return g_world; }
static int LessonNote(void) { ++g_reads; return g_lessonCtx; }
static struct { int active, practice; } g_tr;
static uint64_t g_slot_act[N3T_SLOTS]; static int SlotAlive(int s) { return g_slot_act[s] != 0; }
static BvCfg g_bv[N3T_SLOTS]; static int g_cfg_bv_delay = 2000;
static struct { uint64_t a; int win; } g_nf[NF_N]; static volatile int64_t g_nf_off[NF_N];
static int BvNfSlot(uint64_t a) { for (int i = 0; i < NF_N; ++i) if (a && g_nf[i].a == a) return i; return -1; }
static volatile uint64_t g_kill_act;
static int g_writes; static void NativeHp(uint64_t hp, uint64_t v) { ++g_writes; *(uint64_t*)(hp + 0x20) = v; }
static void* GrFn(uint32_t rva) { return rva == 0x66C188 ? (void*)NativeHp : 0; }
// Combat tool: one user, run as combat_hits.h runs ADJUST; TrHpScale's part = the caller's scaled damage
static N3CbHpFn g_user; static int g_stage, g_order, g_adds, g_removes, g_hooks;
static int HpAdd(int stage, int order, N3CbHpFn fn, void* c, volatile long* g, const char* o) { (void)c; (void)g; (void)o; g_stage = stage; g_order = order; g_user = fn; return ++g_adds; }
static void Remove(int h) { if (h == g_adds) g_user = 0; ++g_removes; }
static N3CombatApi g_cb; static const N3CombatApi* Tcb(void) { g_cb.hp_add = HpAdd; g_cb.remove = Remove; return &g_cb; }
static int g_modOn = 1, g_online; static int TrModOn(void) { return g_modOn; } static int N3OnlineRead(void) { return g_online; } static volatile long* TcbGate(void) { return 0; }
static volatile LONG g_hpdmg_hooked; static int HpDmgHookInstall(const char* w) { (void)w; ++g_hooks; g_hpdmg_hooked = 1; return 1; }
static const char kCat[] = "id\treplay_mission_id\tregion_byte\tmission_class\tlesson\nA\t0xF5E5\t0xdf\tdojo-way\t1\nB\t0x6E65\t0xdf\tdojo-way\t0\nC\t0xC1D9\t0xdf\tprologue\t0\n";
static int Cat(char* o, int cap) { ++g_reads; if (o && cap > 0) snprintf(o, (size_t)cap, "%s", kCat); return (int)sizeof kCat - 1; }
static N3BossesApi g_bs; static int g_noBosses;
static const void* FakeTool(void) { if (g_noBosses) return 0; g_bs.hdr.size = sizeof g_bs; g_bs.hdr.version = N3_BOSSES_VERSION; g_bs.catalogue = Cat; return &g_bs; }
#define N3ToolGet(name, ver, dll) FakeTool()
static char g_ini[MAX_PATH]; static void TrIniPath(char* o) { snprintf(o, MAX_PATH, "%s", g_ini); }
#include "../../training/dojo/dojo_game.h"

static void Tick(int n) { while (n--) { g_clock += 50; DojoTick(); } }
static int Hit(int victim, int dmg) {
    N3CbHpHit h; memset(&h, 0, sizeof h);
    h.size = sizeof h; h.stage = N3CB_ADJUST; h.hp = HPOBJ(victim); h.raw = h.scaled = h.dmg = dmg; h.pct = 100; h.player = A(0); if (!victim) h.flags = N3CB_HIT_VIC_PLAYER;
    if (g_user) g_user(0, &h);
    HP(victim) = (uint64_t)h.dmg >= HP(victim) ? 0 : HP(victim) - (uint64_t)h.dmg;
    if (!HP(victim)) *(int32_t*)((uint8_t*)&g_st[victim] + 0x48) = 1;
    return h.dmg;
}
static void Spawn(int i, uint32_t handle, int team) {
    memset(&g_st[i], 0, sizeof g_st[i]); g_st[i].w[10] = 1000; HP(i) = 1000;
    ((uint32_t*)&g_act[i])[1] = handle; g_act[i].w[0x3A0 / 8] = (uint64_t)&g_st[i]; g_team[i] = team; g_in[i] = 1; g_soul[i] = 0;
}
// 0 the player, 1 an ally, 2 an enemy, 3 a boss with a Training letter, 4 a soul core yokai that is not on the player's team
static void Fresh(int on, int hp, int start, int nodie) {
    DjStop("test"); memset(g_slot_act, 0, sizeof g_slot_act); memset(g_nf, 0, sizeof g_nf); g_nf_off[0] = g_nf_off[1] = 0; g_kill_act = 0; memset(g_in, 0, sizeof g_in); memset(g_gs, 0, sizeof g_gs);
    for (int s = 0; s < N3T_SLOTS; ++s) BvDefaults(&g_bv[s]);
    Spawn(0, 1, 0); Spawn(1, 2, 0); Spawn(2, 3, 1); Spawn(3, 4, 1); Spawn(4, 5, 1); g_soul[4] = 1; g_slot_act[0] = A(3);
    g_mission = 0x6E65; g_world = 0xDF; g_lessonCtx = 0; g_tr.active = g_tr.practice = 0;
    g_dj.v[DJ_ON] = on; g_dj.v[DJ_HP] = hp; g_dj.v[DJ_START] = start; g_dj.v[DJ_NODIE] = nodie;
    g_reads = g_logged = g_adds = g_removes = g_hooks = g_writes = 0; g_user = 0; g_hpdmg_hooked = 0;
}
static int Others(void) { return HP(0) == 1000 && HP(1) == 1000 && HP(4) == 1000; }

int main(void) {
    char tmp[MAX_PATH]; GetTempPathA(sizeof tmp, tmp); snprintf(g_ini, sizeof g_ini, "%sdojo_game_test_%lu.ini", tmp, GetCurrentProcessId()); DeleteFileA(g_ini);
    // off: nothing at all, whatever the other keys say
    Fresh(0, 200, 50, 1); Tick(100);
    CHECK(!g_reads && !g_logged && !g_adds && !g_hooks && !g_writes && !g_dj.tries && HP(2) == 1000);
    DjLoadIni(g_ini); CHECK(!g_logged && !g_dj.v[DJ_ON] && g_dj.v[DJ_HP] == 100 && g_dj.v[DJ_START] == 100 && !g_dj.v[DJ_NODIE]);
    // on, everything at its default: runs, but no hit user and no write
    Fresh(1, 100, 100, 0); Tick(20); CHECK(g_dj.live && !g_adds && !g_hooks && !g_writes);
    // enemy health: every enemy, with and without a letter; nobody else; small hits stay hits
    Fresh(1, 200, 100, 0); Tick(3); CHECK(g_adds == 1 && g_hooks == 1 && g_stage == N3CB_ADJUST && g_order < 100);
    CHECK(Hit(2, 100) == 50 && Hit(3, 100) == 50 && Hit(0, 100) == 100 && Hit(1, 100) == 100 && Hit(4, 100) == 100 && Hit(2, 1) == 1 && g_st[2].w[10] == 1000);
    CHECK(Hit(2, 100000) == 50000 && !HP(2)); Tick(100); CHECK(!HP(2) && !g_writes);  // they still die, and nothing revives them
    // switched off while it runs: the user goes, enemies stay as they are, then silence
    Fresh(1, 200, 50, 1); Tick(10); CHECK(HP(2) == 500 && HP(3) == 500 && Others()); TrPagesDojoSet(DJ_ON, 0); CHECK(Hit(2, 100) == 100);
    Tick(1); CHECK(g_removes == 1 && !g_user && HP(2) == 400 && !g_dj.place); g_reads = g_logged = 0; Tick(100); CHECK(!g_reads && !g_logged && HP(2) == 400);
    // Training switched off on the Mods page while it runs: no refill and no start health any more; back on = it runs again
    Fresh(1, 200, 50, 1); Tick(10); CHECK(g_dj.live && HP(2) == 500); g_modOn = 0; Tick(1); CHECK(!g_dj.live && !g_dj.place && !g_user);
    HP(2) = 100; Spawn(3, 78, 1); g_reads = g_writes = 0; Tick(100); CHECK(HP(2) == 100 && HP(3) == 1000 && !g_reads && !g_writes);
    g_modOn = 1; Tick(10); CHECK(g_dj.live && g_user && HP(3) == 500);
    // co-op begins, or the game does not say: the same, the refill row refuses, the page knows why; offline again = it runs again
    for (int o = 1; o >= -1; o -= 2) {
        Fresh(1, 200, 50, 1); Tick(10); CHECK(g_dj.live && HP(2) == 500 && TrPagesDojoGet(DJ_N) == DJ_DOJO);
        g_online = o; CHECK(!TrPagesDojoSet(DJ_N, 1)); Tick(1); CHECK(!g_dj.live && !g_user && TrPagesDojoGet(DJ_N) == (o > 0 ? DJ_ONLINE : DJ_UNSURE));
        HP(2) = 100; Spawn(3, 79, 1); g_writes = 0; Tick(100); CHECK(HP(2) == 100 && HP(3) == 1000 && !g_writes && Hit(3, 100) == 100);
        g_online = 0; Tick(10); CHECK(g_dj.live && g_user && TrPagesDojoGet(DJ_N) == DJ_DOJO);
    }
    // start health: once per enemy; a new enemy on the same address gets it again (another handle; or the same after a death)
    Fresh(1, 100, 50, 0); Tick(10); CHECK(HP(2) == 500 && g_writes == 2 && !g_adds && Others()); HP(2) = 900; Tick(50); CHECK(HP(2) == 900);
    Spawn(2, 77, 1); Tick(10); CHECK(HP(2) == 500);
    Hit(2, 9999); Tick(2); Spawn(2, 77, 1); Tick(10); CHECK(HP(2) == 500 && Others());
    // an enemy that changes to the player's side is left alone
    Fresh(1, 200, 100, 1); Tick(3); g_team[2] = 0; Tick(1); CHECK(Hit(2, 100) == 100);
    // enemies don't die: never lethal, refilled to the start health after the delay without a hit
    Fresh(1, 100, 80, 1); Tick(10); CHECK(Hit(2, 5000) == 799 && HP(2) == 1); Tick(38); CHECK(HP(2) == 1); Hit(2, 5); Tick(5); CHECK(HP(2) == 800 && Others());
    Fresh(1, 100, 100, 1); Tick(10); g_kill_act = A(2); CHECK(Hit(2, 5000) == 5000);  // our own force kill still kills
    // lessons: the health settings work, enemies die
    Fresh(1, 200, 100, 1); g_mission = 0xF5E5; Tick(3); CHECK((g_dj.place & DJ_LESSON) && Hit(2, 5000) == 2500 && !HP(2)); HP(3) = 300; Tick(100); CHECK(HP(3) == 300);
    Fresh(1, 100, 100, 1); g_lessonCtx = 1; Tick(3); CHECK(Hit(2, 5000) == 5000);
    // a boss's own Health and Ki page wins
    Fresh(1, 100, 50, 1); g_bv[0].infHp = 1; Tick(10); CHECK(HP(3) == 1000 && HP(2) == 500); HP(3) = 100; Tick(100); CHECK(HP(3) == 100 && Hit(3, 5000) == 5000);
    Fresh(1, 100, 50, 1); g_bv[0].hpPct = 30; HP(3) = 900; Tick(10); CHECK(HP(3) == 900); HP(3) = 100; Tick(100); CHECK(HP(3) == 300);
    // KiBreakNoFinisher: its HP-0 window owns the HP; its hidden reserve stays under the shown HP
    Fresh(1, 100, 50, 1); g_nf[0].a = A(3); g_nf_off[0] = 200; HP(3) = 700; Tick(3); CHECK(Hit(3, 5000) == 499 && HP(3) == 201);
    g_nf[0].win = 1; CHECK(Hit(3, 50) == 50); HP(3) = 120; Tick(100); CHECK(HP(3) == 120 && g_nf_off[0] == 200);
    Fresh(1, 100, 50, 1); g_nf[0].a = A(3); g_nf_off[0] = 200; Tick(10); CHECK(HP(3) == 700 && g_nf_off[0] == 200);  // shown 500
    // refill all: once, every enemy, never the dead; refused when it does not run
    Fresh(1, 100, 50, 0); Tick(10); CHECK(TrPagesDojoSet(DJ_N, 1) == 1); Tick(1); CHECK(HP(2) == 1000 && HP(3) == 1000 && Others()); HP(2) = 10; Tick(100); CHECK(HP(2) == 10);
    Hit(2, 99); TrPagesDojoSet(DJ_N, 1); Tick(3); CHECK(!HP(2));
    g_dj.v[DJ_ON] = 0; CHECK(!TrPagesDojoSet(DJ_N, 1));
    // only there: another mission in the Dojo's world, a Dojo id in another world, no mission; leaving stops it
    Fresh(1, 200, 50, 1); g_mission = 0xC1D9; Tick(20); CHECK(!g_dj.live && !g_adds && !g_writes && !TrPagesDojoSet(DJ_N, 1) && !TrPagesDojoGet(DJ_N));
    Fresh(1, 200, 50, 1); g_world = 0x10; Tick(20); CHECK(!g_dj.live && !g_adds && !g_writes);
    Fresh(1, 200, 50, 1); Tick(10); g_mission = 0; Tick(1); CHECK(g_removes == 1 && !g_dj.live && Hit(2, 100) == 100 && strstr(g_lastLog, "left the Dojo"));
    // Training Practice anywhere; a Boss Match is not Practice
    Fresh(1, 200, 100, 0); g_mission = 0; g_world = 5; g_tr.active = 1; Tick(3); CHECK(!g_adds); g_tr.practice = 1; Tick(3); CHECK(g_dj.place == DJ_PRACTICE && Hit(2, 100) == 50);
    // a load: nothing is touched, every enemy after it is new
    Fresh(1, 100, 50, 0); Tick(10); HP(2) = 1000; g_gs[2] = 1; Tick(5); CHECK(HP(2) == 1000); g_gs[2] = 0; Tick(10); CHECK(HP(2) == 500);
    // no Bosses tool: Dojo missions unknown, Practice works
    Fresh(1, 200, 100, 0); g_dj.nMissions = g_dj.tries = 0; g_noBosses = 1; Tick(400); CHECK(!g_dj.live && g_dj.tries == 5); g_tr.active = g_tr.practice = 1; Tick(1); CHECK(g_dj.live);
    // the menu saves one key and the next start reads it; a fault switches it off for this session
    DeleteFileA(g_ini); CHECK(TrPagesDojoSet(DJ_HP, 5000) == 1000 && TrPagesDojoSet(DJ_ON, 1) == 1 && TrPagesDojoSet(9, 1) == -1);
    g_dj.v[DJ_HP] = 100; g_dj.v[DJ_ON] = 0; DjLoadIni(g_ini); CHECK(g_dj.v[DJ_HP] == 1000 && g_dj.v[DJ_ON] == 1 && GetPrivateProfileIntA("Dojo", "StartHealthPct", -7, g_ini) == -7);
    DojoFault(); CHECK(!g_dj.v[DJ_ON] && !g_dj.live && GetPrivateProfileIntA("Dojo", "Enabled", 0, g_ini) == 1);
    DeleteFileA(g_ini);
    printf("dojo_game_test: %d checks, %d failed\n", g_n, g_bad);
    return g_bad != 0;
}
