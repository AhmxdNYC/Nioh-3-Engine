// combat_level_game_test.c - combat_level.h with a made-up game around it: enemies are memory of ours, the game's functions are written out below from what
// they are known to do. Shows that a level goes in once, is put back when it does not take, that the rules reach the hooks, and that no run = nothing done.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include "../../../shared/abi/n3svc.h"
#include "../combat_calc.h"
static int g_fail, g_logs;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d %s\n", __LINE__, #c); ++g_fail; } } while (0)
static void Log(const char* f, ...) { (void)f; ++g_logs; }
// ---- the made-up game: actor +4 handle, +10 team, +110 place, +3A0 status, +3B0 its parts; status +34 level, +50 / +58 health, +98 Ki
typedef struct { __declspec(align(16)) uint8_t a[0x400], st[0x1800], comp[0x60], ai[0x2000]; uint64_t base; int stuck, attack, react; } Foe;
static Foe w[6]; static int nW, g_applies, g_fills, g_hpI, g_spdI, g_pause, g_reads; static uint8_t gs[8];
#define AT(p, o, T) (*(T*)((p) + (o)))
static uint64_t RlCurve(uint32_t l) { return 880 + l * 21; }
static Foe* FoeOf(uint64_t st) { for (int i = 0; i < nW; ++i) if ((uint64_t)w[i].st == st) return &w[i]; return 0; }
static void Build(Foe* f) { AT(f->st, 0x50, uint64_t) = AT(f->st, 0x58, uint64_t) = f->base * RlCurve(f->stuck ? 10 : AT(f->st, 0x34, uint32_t)) / 1000; }
static uint64_t Add(uint32_t h, uint64_t base) {
    Foe* f = &w[nW++]; memset(f, 0, sizeof *f); f->base = base; AT(f->a, 4, uint32_t) = h; AT(f->a, 0x10, int) = 2; AT(f->a, 0x3A0, uint64_t) = (uint64_t)f->st; AT(f->a, 0x3B0, uint64_t) = (uint64_t)f->comp;
    AT(f->comp, 0x50, uint64_t) = (uint64_t)f->ai; AT(f->st, 0x34, uint32_t) = 77; Build(f); return (uint64_t)f->a;
}
static int Rd64(uint64_t a, uint64_t* o) { *o = *(uint64_t*)a; return 1; }
static int N3DlRd(void* o, uint64_t a, size_t n) { memcpy(o, (void*)a, n); return 1; }
static int Actors(uint64_t* o, int max) { (void)max; ++g_reads; for (int i = 0; i < nW; ++i) o[i] = (uint64_t)w[i].a; return nW; }
static void KiFill(uint64_t k) { (void)k; ++g_fills; }
static struct { int ok, wok, wtried; uintptr_t ki; } g_rl = {1, 1, 1, (uintptr_t)KiFill};
static int RlInit(void) { return g_rl.ok; } static int RlInitWrite(void) { return g_rl.wok; }
static int RlApply(uint64_t st, uint32_t l) { ++g_applies; *(uint32_t*)(st + 0x34) = l; Build(FoeOf(st)); return 1; }
typedef struct { uint64_t st, mx, cur; uint32_t lvl; float ki; } RlStat;
static int RlRead(uint64_t a, RlStat* o) { o->st = AT(a, 0x3A0, uint64_t); o->lvl = AT(o->st, 0x34, uint32_t); o->mx = AT(o->st, 0x50, uint64_t); o->cur = AT(o->st, 0x58, uint64_t); return 1; }
static void HpSet(uint64_t c, uint64_t v) { *(uint64_t*)(c + 0x20) = v; }
static uint32_t Grva(uint32_t r) { return r; }
static uint8_t g_code[0x80]; static uintptr_t B;  // combat_curse.h reads its two offsets out of the game's code
#define GrFn(r) ((void*)HpSet)
static uint32_t RushTimerOff(void) { return 0xFB4; }
static int RushDown(uint64_t K) { (void)K; return 0; } static int RushGamePaused(void) { return g_pause; }
typedef struct { int attack, react; } EaAct;
static int EaActRead(uint64_t a, int p, EaAct* o) { (void)p; for (int i = 0; i < nW; ++i) if ((uint64_t)w[i].a == a) { o->attack = w[i].attack; o->react = w[i].react; } return 1; }
static const uint8_t* GameState(void) { return gs; }
static uint8_t me[0x400]; static uint64_t PlayerChar(void) { return (uint64_t)me; }
static int PlayerPos(float* o) { memset(o, 0, 16); return 1; } static int ActorTeam(uint64_t a) { return AT(a, 0x10, int); }
static int ActorHp(uint64_t a, uint64_t* c, uint64_t* m) { RlStat s; RlRead(a, &s); *c = s.cur; *m = s.mx; return 1; }
static uint32_t NativeSlotActorChr(uint64_t a) { (void)a; return 4711; }
#define CB_TG_MAX 16
static struct { uint64_t a; uint32_t chr; } g_tg[CB_TG_MAX]; static volatile LONG g_ntg;
static SRWLOCK g_rush_lock = SRWLOCK_INIT; static N3RushCfg g_rush_in;
static struct { uint64_t act, spawn, home, base, realMax; uint32_t chr; int pct, comp, lvlFrom, lvlTo, real, checks, hitLogged, watchDone; DWORD at; const char* src; } g_rhp;
static volatile LONG g_cb_ready = 1, g_cb_caps, g_cb_hp_state;
typedef struct { void (*svc_acquire)(const char*, const char*); void (*svc_release)(const char*, const char*); } Core; static const Core* g_core;
#define NIOH3_CORE_HAS_V4(c) ((c) != 0)
static int CbHpInstall(const char* y) { (void)y; ++g_hpI; g_cb_hp_state = 1; return 1; } static int CbSpdInstall(const char* y) { (void)y; ++g_spdI; return 1; }
static int g_adds;
#include "../combat_level.h"
static int CbHpAdd(int s, int o, N3CbHpFn f, void* c, volatile long* g, const char* w2) { (void)s; (void)o; (void)f; (void)c; (void)w2; CHECK(g == &g_rn_on); return ++g_adds; }
static int CbSpeedAdd(int o, N3CbSpeedFn f, void* c, volatile long* g, const char* w2) { (void)o; (void)f; (void)c; (void)w2; CHECK(g == &g_rn_on); return ++g_adds; }
static void Ticks(int n) { while (n--) { Sleep(70); CbRunTick(); }  /* its gate is 50 ms, the clock goes in steps of 16 */ }
static int Hit(uint64_t vic, uint64_t atk, int player) { N3CbHpHit h; memset(&h, 0, sizeof h); h.raw = 100; h.pct = 100; h.hp = vic ? AT(vic, 0x3A0, uint64_t) + 0x38 : 0; h.attacker = atk; h.flags = player ? N3CB_HIT_ATK_PLAYER : N3CB_HIT_VIC_PLAYER; RnHit(0, &h); return h.pct; }
static uint32_t Lvl(int i) { return AT(w[i].st, 0x34, uint32_t); }
static uint64_t Hp(int i) { return AT(w[i].st, 0x58, uint64_t); }
static N3RunFoeInfo Info(uint32_t h) { N3RunFoeInfo v; memset(&v, 0, sizeof v); v.size = sizeof v; CbRunFoe(h, &v); return v; }

int main(void) {
    const uint64_t a = Add(101, 1000), b = Add(102, 5000), c = Add(103, 17000);
    B = (uintptr_t)g_code - 0x5A4BED; *(uint32_t*)(g_code + 13) = 0x1400; *(uint32_t*)(g_code + 0x35 + 9) = 0x1300;
    static uint8_t was[sizeof w]; memcpy(was, w, sizeof w);
    // ---- no run: nothing read, nothing written, nobody entered
    Ticks(3); CHECK(!g_reads && !g_applies && !g_adds && !g_logs && !memcmp(was, w, sizeof w) && !g_hpI && !g_spdI && RnSpeed(0, a, 0) == 100 && Hit(a, (uint64_t)me, 1) == 100);
    // ---- a room of three: everyone gets the level once
    N3RunRoom r; memset(&r, 0, sizeof r); r.size = sizeof r; r.level = 10; r.speedPct = 106; r.dmgPct = 124; r.n = 3;
    r.foe[0] = (N3RunFoe){101, 1, N3RK_NORMAL, 0, 0}; r.foe[1] = (N3RunFoe){102, 2, N3RK_ELITE, N3ER_LEADER | N3ER_SECOND | N3ER_TWICE, 0}; r.foe[2] = (N3RunFoe){103, 3, N3RK_BOSS, 31, 0};
    CHECK(CbRunSet("Run", &r) == 1 && CbRunSet("Other", &r) == 0);
    Ticks(1); CHECK(!g_applies && Info(101).state == N3RS_WAIT && RnSpeed(0, a, 0) == 100);  // one look is not enough
    Ticks(3); CHECK(g_applies == 3 && Lvl(0) == 10 && Lvl(1) == 10 && Lvl(2) == 10 && Hp(0) == 1090 && Hp(2) == 18530 && Info(103).state == N3RS_SET && Info(103).rules == 0);
    CHECK(g_adds == 2 && g_hpI == 1 && g_spdI && RnSpeed(0, a, 0) == 106 * N3EL_LED / 100 && RnSpeed(0, b, 0) == 106 && RnSpeed(0, c, 0) == 100 && RnSpeed(0, a, 1) == 100);
    CHECK(Hit(0, a, 0) == 124 && Hit(a, (uint64_t)me, 1) == 100 && Hit(a, b, 0) == 124 && Hit(0, 12345, 0) == 100);
    // ---- the boss: Boss Rush finds him done, and gets him back when it was first
    CHECK(g_rhp.act == c && g_rhp.chr == 3 && g_rhp.comp == 100 && g_rhp.real == 0 && g_rhp.src == kRnSrc);
    g_rhp.src = "real level"; g_rhp.comp = 300; AT(w[2].st, 0x34, uint32_t) = 1; Build(&w[2]); Ticks(1); CHECK(Lvl(2) == 10 && g_rhp.comp == 100 && g_rhp.src == kRnSrc);
    // ---- twice: the pause after an attack is over; second wind: Ki full once; a pause of the game holds everything
    AT(w[1].ai, 0xFB4, int) = 400; w[1].attack = 1; Ticks(1); w[1].attack = 0; Ticks(1); CHECK(AT(w[1].ai, 0xFB4, int) == 1);
    AT(w[1].st, 0x58, uint64_t) = Hp(1) * 4 / 10; g_pause = 1; Ticks(2); CHECK(!g_fills); g_pause = 0; Ticks(3); CHECK(g_fills == 1 && RnSpeed(0, b, 0) == 106 * N3EL_FAST / 100 && (Info(102).now & N3ER_SECOND));
    // ---- the leader falls: the others are slow
    AT(w[1].st, 0x58, uint64_t) = 0; Ticks(1); CHECK(Info(102).state == N3RS_DEAD && RnSpeed(0, a, 0) == 106 * N3EL_SHAKEN / 100 && RnSpeed(0, b, 0) == 100);
    { N3RunInfo i; memset(&i, 0, sizeof i); i.size = sizeof i; CHECK(CbRunInfo(&i) == 1 && i.kills[N3RK_ELITE] == 1 && i.avgMs[N3RK_ELITE] >= 100 && i.foes == 3 && i.set == 2); }
    // ---- one whose level does not take is put back and left alone; a hurt one keeps its share; a big normal one takes more
    { Add(104, 1000); w[3].stuck = 1; Build(&w[3]); Add(105, 3000); AT(w[4].st, 0x58, uint64_t) = AT(w[4].st, 0x50, uint64_t) / 2; w[3].stuck = 2;
      r.foe[3] = (N3RunFoe){104, 4, N3RK_NORMAL, 0, 0}; r.foe[4] = (N3RunFoe){105, 5, N3RK_NORMAL, 0, 0}; r.n = 5; r.level = 30; CHECK(CbRunSet("Run", &r)); g_applies = 0; Ticks(5);
      CHECK(Info(104).state == N3RS_REFUSED && Lvl(3) == 77 && Lvl(4) == 30 && Lvl(0) == 30 && Hp(4) >= 2264 && Hp(4) <= 2266 && Hit((uint64_t)w[4].a, (uint64_t)me, 1) == 150);
      const int n = g_applies; Ticks(3); CHECK(g_applies == n); }
    // ---- a load ends it, the old handles are forgotten; over = stock at once
    gs[2] = 1; Ticks(1); CHECK(!g_rn_on && RnSpeed(0, a, 0) == 100 && Hit(a, (uint64_t)me, 1) == 100 && !g_rhp.act); gs[2] = 0; { const int n = g_applies; Ticks(3); CHECK(!g_rn_on && g_applies == n); }
    CHECK(CbRunSet("Other", &r) == 1); Ticks(1); CHECK(g_rn_on); CHECK(CbRunSet("Run", 0) == 0 && CbRunSet("Other", 0) == 1); Ticks(1); CHECK(!g_rn_on && g_adds == 2);
    { const int n = g_reads; Ticks(3); CHECK(g_reads == n); }
    // ---- the lease; and a game version without the functions
    CHECK(CbRunSet("Run", &r)); Ticks(1); InterlockedExchange64(&g_rn_lease, (LONG64)GetTickCount64() - N3RUN_LEASE_MS); Ticks(1); CHECK(!g_rn_on);
    g_rl.ok = 0; CHECK(!CbRunSet("Run", &r) && CbRunSet("Run", 0));
    g_rl.ok = 1;
    // ---- rises again: low for 5 seconds of play, then full health and Ki, faster, harder, cursed; the others are not
    { AT(w[1].st, 0x50, uint64_t) = AT(w[1].st, 0x58, uint64_t) = 5000; r.n = 2; r.level = 10; r.foe[1].rules = N3ER_RISES; CHECK(CbRunSet("Run", &r)); Ticks(4); const int k = g_fills; const uint64_t full = AT(w[1].st, 0x50, uint64_t);
      AT(w[1].st, 0x58, uint64_t) = full / 5; AT(w[1].st, 0x1300, uint32_t) = 0xC001; AT(w[0].st, 0x58, uint64_t) = 1; Ticks(10); CHECK(Hp(1) == full / 5 && g_fills == k && !AT(w[1].st, 0x1424, float));
      for (int i = 0; i < 12 && Hp(1) != full; ++i) { CHECK(CbRunSet("Run", &r)); Ticks(8); }
      CHECK(Hp(1) == full && g_fills == k + 1 && (Info(102).now & N3ER_RISES) && RnSpeed(0, b, 0) > RnSpeed(0, a, 0) && Hit(0, b, 0) == 155 && AT(w[1].st, 0x1424, float) == 1.25f && AT(w[1].st, 0x144C, uint32_t) == 0x8000 && AT(w[1].st, 0x1300, uint32_t) == 1);
      CHECK(Hp(0) == 1 && !AT(w[0].st, 0x1424, float)); CbRunSet("Run", 0); Ticks(1); CHECK(!g_rn_on); r.n = 5; AT(w[1].st, 0x58, uint64_t) = 0; }
    // ---- how many attack at the same time: two of three normal ones, the third waits; not while he is being hit, but no longer than N3TN_HIT_MS; a boss never waits
    { r.n = 5; r.foe[1].rules = 0; r.foe[1].kind = N3RK_NORMAL; for (int i = 0; i < 5; ++i) { AT(w[i].st, 0x58, uint64_t) = AT(w[i].st, 0x50, uint64_t); w[i].attack = w[i].react = 0; } CHECK(CbRunSet("Run", &r)); Ticks(1);
      const uint64_t ai0 = (uint64_t)w[0].ai, ai1 = (uint64_t)w[1].ai, ai4 = (uint64_t)w[4].ai, boss = (uint64_t)w[2].ai; uint64_t t = GetTickCount64() + 100000;
      CHECK(TnAnswer(1, ai0, t) == 1 && TnAnswer(0, ai0, t) == 0 && !g_tn[0].ai);  // off: the answer from before
      g_tn_cap = 2; Ticks(2); CHECK(g_tn[0].ai == ai0 && g_tn[2].boss && TnAnswer(1, 12345, t) == 1 && TnAnswer(0, 12345, t) == 0);
      CHECK(!TnAnswer(1, ai0, t) && TnAnswer(0, ai1, t + 100) == 1 && !TnAnswer(1, ai1, t + N3TN_GAP_MS) && TnAnswer(0, ai4, t + 700) == 1 && !TnAnswer(1, boss, t + 700));  // two are on their way
      CHECK(!TnAnswer(1, ai4, t + N3TN_WAY_MS)); w[0].attack = w[1].attack = 1; Ticks(2); CHECK(TnAnswer(0, ai4, t + 9000) == 1); w[0].attack = 0; Ticks(2); CHECK(!TnAnswer(1, ai4, t + 9000));  // the first one's way is over; both attack; one is done
      w[1].attack = 0; Ticks(2); g_tn_hit = 1; g_tn_hitFrom = t + 20000; CHECK(TnAnswer(0, ai0, t + 20100) == 1 && !TnAnswer(1, ai0, t + 20000 + N3TN_HIT_MS));
      CbRunSet("Run", 0); Ticks(1); CHECK(!g_rn_on && !g_tn_cap && !g_tn[0].ai); r.foe[1].kind = N3RK_ELITE; AT(w[1].st, 0x58, uint64_t) = 0; }
    // ---- the test switch
    { g_rt[1] = 1; g_rt[3] = 7; g_rt[4] = 1; g_rt[5] = N3ER_PARTNER; g_rt[6] = 20; g_rt[7] = 30; g_rt[0] = 1; Ticks(6); CHECK(g_rn_on && Lvl(0) == 20 && Info(101).rules == N3ER_PARTNER && Info(103).rules == N3ER_PARTNER && Info(104).rules == 0);
      g_rt[0] = 0; Ticks(2); CHECK(!g_rn_on); }
    printf("combat_level_game_test: %s\n", g_fail ? "FAILED" : "ok");
    return g_fail != 0;
}
