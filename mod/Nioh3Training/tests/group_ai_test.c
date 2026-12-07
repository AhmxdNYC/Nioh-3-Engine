// group_ai_test.c - [GroupAI] cap + stagger + outer ring + enemy types (LeaveAlone, per-type aggression), no game. Real src/group_ai.h; every game call goes to a fake:
// Grva(rva) returns the address of a stub, B = 0, characters are byte buffers with the offsets the native code reads.
// Build: zig cc -target x86_64-windows-gnu -O0 -fms-extensions -Xclang -fasync-exceptions tests/group_ai_test.c -o group_ai_test.exe
#include <windows.h>
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#undef NDEBUG  // Zig -O2 defines it; harness assertions must execute.
#include <assert.h>

static uintptr_t B = 0;
#define N3T_API
static char g_dir[MAX_PATH] = ".";
static int g_ini_writes;
static int FakeWritePPS(const char* a, const char* k, const char* v, const char* f) { (void)a; (void)k; (void)v; (void)f; ++g_ini_writes; return 1; }
#define WritePrivateProfileStringA FakeWritePPS
// fake ini reads for GaLoadIni: g_ini_yasha / g_ini_list stand in for the [GroupAI] keys AggressionYasha / Aggression
static int g_ini_yasha = 100, g_ini_leave = 1; static const char* g_ini_list = "";
static unsigned FakeGPPI(const char* a, const char* k, int d, const char* f) {
    (void)a; (void)f; return (unsigned)(!strcmp(k, "AggressionYasha") ? g_ini_yasha : !strcmp(k, "LeaveAlone") ? g_ini_leave : !strcmp(k, "Enable") ? 1 : d);
}
static unsigned FakeGPPS(const char* a, const char* k, const char* d, char* out, unsigned n, const char* f) {
    (void)a; (void)f; snprintf(out, n, "%s", !strcmp(k, "Aggression") ? g_ini_list : d); return (unsigned)strlen(out);
}
#undef GetPrivateProfileIntA
#define GetPrivateProfileIntA FakeGPPI
#define GetPrivateProfileStringA FakeGPPS
static int g_logs;
static void Log(const char* fmt, ...) { (void)fmt; ++g_logs; }

// --- fake world ---------------------------------------------------------------------------------------------------
#define NCH 6
static uint8_t chr[NCH][0xAC00];
static uint8_t comp[NCH][0x100];
static uint64_t tgt[NCH];          // each character's target
static int attacking[NCH];         // state 0x11
static int st42[NCH], excl[NCH];
static uint64_t nodes[NCH + 1][3]; // {next, pad, character}; nodes[NCH] = list head (sentinel)
static uint64_t listbox;           // what 0x8C8C00 returns a pointer to
static uint64_t player;            // PlayerChar()
static int veto_native_calls;

static int Idx(uint64_t c) { for (int i = 0; i < NCH; ++i) if (c == (uint64_t)chr[i]) return i; return -1; }
static int CompIdx(uint64_t p) { for (int i = 0; i < NCH; ++i) if (p == (uint64_t)comp[i]) return i; return -1; }
static uint64_t f_self(uint64_t brain, int one) { assert(one == 1); return brain; }  // the test passes the character as "brain"
static uint64_t f_tgt(uint64_t c) { int i = Idx(c); return i < 0 ? 0 : tgt[i]; }
static uint64_t* f_list(void) { return &listbox; }
static uint8_t f_state(uint64_t p, int id) { int i = CompIdx(p); assert(i >= 0); return id == 0x11 ? attacking[i] : id == 0x42 ? st42[i] : 0; }
static uint8_t f_excl(uint64_t p) { int i = CompIdx(p); assert(i >= 0); return excl[i]; }
static uint8_t f_native_veto(uint64_t brain, uint8_t a) { (void)brain; ++veto_native_calls; return a ? 1 : 0; }
static float tick_dt; static int tick_calls;
static uint64_t f_native_tick(uint64_t brain, float dt) { (void)brain; tick_dt = dt; ++tick_calls; return 0; }

static uintptr_t Grva(uintptr_t rva) {
    switch (rva) {
        case 0x2081D8: return (uintptr_t)f_self;
        case 0xA8520: return (uintptr_t)f_tgt;
        case 0x8C8C00: return (uintptr_t)f_list;
        case 0x4893B8: return (uintptr_t)f_state;
        case 0xA6BB0: return (uintptr_t)f_excl;
        case 0x4745348: return 1;
        case 0xA83D4: case 0x2757A8: return 0;  // install is not exercised here
    }
    assert(!"unexpected rva"); return 0;
}
static uint64_t PlayerChar(void) { return player; }
static uint64_t g_fake_now = 1000000;
#define GetTickCount64() g_fake_now
#define HOOK_SET(slot, rva, ncopy, detour) assert(!"no install in this test")
#define RX_PURE_ONLY   // reactions.h: link data + exclusions only (the type-table fill GaTypeTick is game side)
#include "../src/group_ai.h"

// put a character (the test passes characters as brains too) into the type table
static void Type(int slot, int i, int file, int cls, int bar) {
    const uint16_t info = GaInfo(file, cls, bar);
    g_ga_tb[slot] = GaPack((uint64_t)chr[i], info); g_ga_tc[slot] = GaPack((uint64_t)chr[i], info);
}
static void NoTypes(void) { memset((void*)g_ga_tb, 0, sizeof g_ga_tb); memset((void*)g_ga_tc, 0, sizeof g_ga_tc); }

static void Pos(int i, float x, float z) { float* p = (float*)(chr[i] + 0x110); p[0] = x; p[1] = 0; p[2] = z; }
static void World(void) {
    memset(chr, 0, sizeof chr); memset(comp, 0, sizeof comp); memset(attacking, 0, sizeof attacking);
    memset(st42, 0, sizeof st42); memset(excl, 0, sizeof excl);
    for (int i = 0; i < NCH; ++i) {
        *(int32_t*)(chr[i] + 0xAB84) = -1;
        *(uint64_t*)(chr[i] + 0x3B0) = (uint64_t)comp[i];
        tgt[i] = 0x7777;  // everyone targets the player
        nodes[i][2] = (uint64_t)chr[i];
        nodes[i][0] = (uint64_t)nodes[i + 1];
        Pos(i, 300.0f + 50.0f * i, 0);
    }
    nodes[NCH][0] = (uint64_t)nodes[0];  // head -> first; last -> head
    listbox = (uint64_t)nodes[NCH];
    player = (uint64_t)chr[0]; tgt[0] = 0x1111; Pos(0, 0, 0);  // chr 0 is the player (different target)
    g_ga_enable = 1; g_ga_max = 2; g_ga_ring = 700; g_ga_outer = 800; g_ga_stag_ms = 400; g_ga_lift = 0;
    g_ga_last_t = 0; g_ga_last_chr = 0; veto_native_calls = 0; g_ga_leave = 1; NoTypes();
    o_ga_veto = f_native_veto; o_ga_tick = f_native_tick;
}
static uint8_t Ask(int i) { return h_ga_veto((uint64_t)chr[i], 1); }

int main(void) {
    // pure verdict
    assert(GaVerdict(0, 2, 5000, 0, 1, 0, 400) == GA_ALLOW);
    assert(GaVerdict(2, 2, 5000, 0, 1, 0, 400) == GA_VETO_CAP);
    assert(GaVerdict(1, 1, 5000, 0, 1, 0, 400) == GA_VETO_CAP);            // cap 1 = stock
    assert(GaVerdict(1, 2, 5000, 4800, 1, 2, 400) == GA_VETO_STAGGER);     // other enemy started 200 ms ago
    assert(GaVerdict(1, 2, 5000, 4800, 1, 1, 400) == GA_ALLOW);            // same enemy asking again
    assert(GaVerdict(1, 2, 5000, 4500, 1, 2, 400) == GA_ALLOW);            // 500 ms ago: window over
    assert(GaVerdict(1, 2, 5000, 4900, 1, 2, 0) == GA_ALLOW);              // stagger off

    // 1. nobody attacking: allowed, stamped
    World();
    assert(Ask(1) == 0 && (uint64_t)g_ga_last_chr == (uint64_t)chr[1]);
    // 2. another enemy asks 100 ms later: stagger veto, even with nobody mid-attack yet (same-frame race)
    g_fake_now += 100; assert(Ask(2) == 1);
    // 3. 500 ms later, enemy 1 is attacking: 1 other < cap 2 -> allowed
    g_fake_now += 500; attacking[1] = 1; assert(Ask(2) == 0);
    // 4. 500 ms later, enemies 1 and 2 attacking: cap full for enemy 3
    g_fake_now += 500; attacking[2] = 1; assert(Ask(3) == 1);
    // 5. state 0x42 or the exclusion test take an attacker out of the count (same as native)
    st42[2] = 1; assert(Ask(3) == 0); st42[2] = 0;
    g_fake_now += 500; excl[1] = 1; assert(Ask(4) == 0); excl[1] = 0;
    // 6. an attacker outside the melee ring does not count
    g_fake_now += 500; World(); attacking[1] = attacking[2] = 1; Pos(2, 900, 0); assert(Ask(3) == 0);
    // 7. the asking enemy is beyond the outer ring: never vetoed, not stamped
    g_fake_now += 500; World(); attacking[1] = attacking[2] = 1; Pos(4, 1000, 0); assert(Ask(4) == 0 && g_ga_last_chr == 0);
    // 8. a different target does not count
    g_fake_now += 500; World(); attacking[1] = attacking[2] = 1; tgt[2] = 0x9999; assert(Ask(3) == 0);
    // 9. bool 0 and Enable 0 go to the native function
    World(); assert(h_ga_veto((uint64_t)chr[1], 0) == 0 && veto_native_calls == 1);
    g_ga_enable = 0; assert(Ask(1) == 1 && veto_native_calls == 2);
    // 10. no own character -> native answer
    World(); assert(h_ga_veto(0, 1) == 1 && veto_native_calls == 1);
    // 11. role lift: 2/3 -> 1, 0 and 1 untouched, only with LiftRoles
    { static uint8_t brain[0x2000]; int32_t* role = (int32_t*)(brain + 0x1AA4);
      World(); *role = 3; h_ga_tick((uint64_t)brain, 1.0f); assert(*role == 3);
      g_ga_lift = 1; h_ga_tick((uint64_t)brain, 1.0f); assert(*role == 1);
      *role = 0; h_ga_tick((uint64_t)brain, 1.0f); assert(*role == 0); }
    // 12. menu ABI: get / set / flip / clamp / persist / counters reset; no hook before GaLoadIni
    World(); g_ga_enable = 0; g_ga_ready = 0;
    assert(Nioh3Training_GroupAiSet(GA_W_ENABLE, -1, 0) == 1 && g_ga_enable == 1 && g_ga_hooked == 0);  // not ready: no install
    assert(Nioh3Training_GroupAiSet(GA_W_MAX, 99, 0) == 8 && Nioh3Training_GroupAiGet(GA_W_MAX) == 8);
    assert(Nioh3Training_GroupAiSet(GA_W_RING, 50, 1) == 100 && g_ga_ring == 100.0f && g_ini_writes == 1);
    assert(Nioh3Training_GroupAiSet(GA_W_STAGGER, 250, 0) == 250 && g_ga_stag_ms == 250);
    assert(Nioh3Training_GroupAiSet(GA_W_LOG, -1, 0) == 1 && Nioh3Training_GroupAiSet(GA_W_LOG, -1, 0) == 0);
    assert(Nioh3Training_GroupAiSet(99, 1, 0) == -1 && Nioh3Training_GroupAiGet(99) == -1);
    // general attack rate (2026-12-04): all x class x type / 10^4, clamped 25..500; live get / set of the three settings
    assert(GaEffPct(100, 100, 100) == 100 && GaEffPct(150, 100, 100) == 150 && GaEffPct(150, 120, 100) == 180 && GaEffPct(150, 100, 200) == 300);
    assert(GaEffPct(500, 500, 500) == GA_PCT_HI && GaEffPct(25, 25, 25) == GA_PCT_LO && GaEffPct(100, 100, 10) == GA_PCT_LO);
    assert(Nioh3Training_GroupAiSet(GA_W_AGGALL, 130, 0) == 130 && Nioh3Training_GroupAiGet(GA_W_AGGALL) == 130 && g_ga_all == 130 && GaAnyClassPct());
    assert(Nioh3Training_GroupAiSet(GA_W_AGGHUM, 9999, 0) == GA_PCT_HI && Nioh3Training_GroupAiSet(GA_W_AGGYOK, 1, 0) == GA_PCT_LO);
    assert(Nioh3Training_GroupAiSet(GA_W_AGGHUM, 100, 0) == 100 && Nioh3Training_GroupAiSet(GA_W_AGGYOK, 100, 0) == 100 && Nioh3Training_GroupAiSet(GA_W_AGGALL, 100, 0) == 100 && !GaAnyClassPct());
    g_ga_n_cap = 5; assert(Nioh3Training_GroupAiGet(23) == 5 && Nioh3Training_GroupAiSet(21, 0, 0) == 0 && g_ga_n_cap == 0);

    // ---- enemy types (2026-12-03) ----
    const int yasha = RxFileByKey(0x30B3D498u), yasha2 = RxFileByKey(0x284A4AFDu), spear = RxFileByKey(0xEEB022BCu);
    const int scampuss = RxFileByKey(0x67E2408Au), gozuki = RxFileByKey(0x0DF39322u);
    assert(yasha >= 0 && yasha2 >= 0 && spear >= 0 && scampuss >= 0 && gozuki >= 0);
    assert(RxExclInit() == 53);   // every listed exclusion key is in the link data (10 never-touch + 43 boss keys)
    // 13. class / info / pack / lookup
    assert(GaClassFor(RX_EX_NEVER, 0) == GA_C_NEVER && GaClassFor(RX_EX_NEVER, 1) == GA_C_NEVER);
    assert(GaClassFor(RX_EX_BOSS, 1) == GA_C_BOSSFIGHT && GaClassFor(RX_EX_BOSS, 0) == GA_C_REG);   // regular Gozuki placement
    assert(GaClassFor(RX_EX_NONE, 1) == GA_C_REG);                                                 // boss-bar Yasha / Yoki stays in
    assert(RxExcl(scampuss) == RX_EX_NEVER && RxExcl(gozuki) == RX_EX_BOSS && RxExcl(yasha) == RX_EX_NONE);
    { const uint16_t in = GaInfo(RX_NFILES - 1, GA_C_BOSSFIGHT, 1);
      assert(GaInfoFile(in) == RX_NFILES - 1 && GaInfoClass(in) == GA_C_BOSSFIGHT && (in & GA_I_BAR));
      assert(GaInfoFile(GaInfo(-1, GA_C_REG, 0)) == -1 && GaInfoFile(-1) == -1 && GaInfoClass(-1) == GA_C_REG);
      assert(GaPack(0x1000000000000ull, in) == 0);                                                 // not a user-mode pointer
      World(); Type(0, 3, spear, GA_C_REG, 0); Type(1, 4, scampuss, GA_C_NEVER, 0);
      assert(GaInfoFile(GaLookup(g_ga_tb, (uint64_t)chr[4])) == scampuss && GaLookup(g_ga_tb, (uint64_t)chr[2]) == -1);
      g_ga_tb[0] = 0; assert(GaLookup(g_ga_tb, (uint64_t)chr[4]) == -1); }                       // first empty slot ends the list
    // 14. LeaveAlone: a never-touch yokai asking is answered by the game; LeaveAlone 0 = our rule again
    World(); attacking[1] = attacking[2] = 1; Type(0, 3, scampuss, GA_C_NEVER, 0);
    assert(Ask(3) == 1 && veto_native_calls == 1 && g_ga_n_pass == 1);
    g_ga_leave = 0; assert(Ask(3) == 1 && veto_native_calls == 1 && g_ga_n_cap > 0);            // cap 2 full: our veto
    // 15. a never-touch yokai mid-"attack" does not count toward the cap
    g_fake_now += 500; World(); attacking[1] = attacking[2] = 1; Type(0, 2, scampuss, GA_C_NEVER, 0);
    assert(Ask(3) == 0 && veto_native_calls == 0);
    g_fake_now += 500; World(); attacking[1] = attacking[2] = 1; Type(0, 2, gozuki, GA_C_BOSSFIGHT, 1);
    assert(Ask(3) == 1);                                                                         // a fighting yokai boss counts
    // 16. a yokai boss in its boss fight -> native; a boss-bar Yasha (dual type) -> our rule
    g_fake_now += 500; World(); Type(0, 3, gozuki, GA_C_BOSSFIGHT, 1); assert(Ask(3) == 1 && veto_native_calls == 1);
    g_fake_now += 500; World(); Type(0, 3, yasha, GA_C_REG, 1); assert(Ask(3) == 0 && veto_native_calls == 0);
    // 17. per-type aggression: parse, Yasha key, counting, clamps
    memset(g_ga_pct, 0, sizeof g_ga_pct); g_ga_nboost = 0;
    assert(GaParseAggr(" EEB022BC:150, DEADBEEF:300,30B3D498:50 ,junk,") == 2 && g_ga_nboost == 2);   // unknown key skipped
    assert(GaPctOfFile(spear) == 150 && GaPctOfFile(yasha) == 50 && GaPctOfFile(yasha2) == 100 && GaPctOfFile(-1) == 100);
    GaSetYasha(200); assert(GaPctOfFile(yasha) == 200 && GaPctOfFile(yasha2) == 200 && g_ga_nboost == 3);
    GaSetYasha(9999); assert(g_ga_yasha == GA_PCT_HI && GaPctOfFile(yasha) == GA_PCT_HI);
    GaSetYasha(100); assert(GaPctOfFile(yasha) == 100 && g_ga_nboost == 1);
    GaSetPct(spear, 100); assert(g_ga_nboost == 0 && !GaNeedTick());
    GaSetYasha(250); assert(GaNeedTick());
    // 18. countdown hook: Yasha counts down 2.5x, an unknown / unlisted enemy at stock speed, a yokai boss fight untouched
    World(); { static uint8_t brain[0x2000]; int32_t* role = (int32_t*)(brain + 0x1AA4);
      Type(0, 1, yasha, GA_C_REG, 0);
      h_ga_tick((uint64_t)chr[1], 2.0f); assert(tick_dt == 5.0f && g_ga_n_fast == 1);
      h_ga_tick((uint64_t)chr[2], 2.0f); assert(tick_dt == 2.0f && g_ga_n_fast == 1);           // not in the table
      Type(1, 2, spear, GA_C_REG, 0); h_ga_tick((uint64_t)chr[2], 2.0f); assert(tick_dt == 2.0f);
      Type(1, 1, yasha, GA_C_REG, 1); Type(0, 2, spear, GA_C_REG, 0);                              // boss-bar Yasha: still sped up
      h_ga_tick((uint64_t)chr[1], 1.0f); assert(tick_dt == 2.5f);
      g_ga_lift = 1; *role = 3; World(); g_ga_lift = 1;
      g_ga_tb[0] = GaPack((uint64_t)brain, GaInfo(gozuki, GA_C_BOSSFIGHT, 1));
      h_ga_tick((uint64_t)brain, 1.0f); assert(*role == 3 && tick_dt == 1.0f);                   // left alone: no lift, no speed-up
      g_ga_leave = 0; h_ga_tick((uint64_t)brain, 1.0f); assert(*role == 1);
      g_ga_enable = 0; g_ga_tb[0] = GaPack((uint64_t)chr[1], GaInfo(yasha, GA_C_REG, 0)); h_ga_tick((uint64_t)chr[1], 1.0f); assert(tick_dt == 1.0f); }
    // 19. menu ABI: LeaveAlone / AggressionYasha, read-only 28..32, reset
    World(); g_ga_ready = 0; g_ini_writes = 0;
    assert(Nioh3Training_GroupAiSet(GA_W_LEAVE, -1, 0) == 0 && g_ga_leave == 0 && Nioh3Training_GroupAiGet(GA_W_LEAVE) == 0);
    assert(Nioh3Training_GroupAiSet(GA_W_YASHA, 999, 1) == GA_PCT_HI && Nioh3Training_GroupAiGet(GA_W_YASHA) == GA_PCT_HI && g_ini_writes == 1);
    assert(Nioh3Training_GroupAiSet(GA_W_YASHA, 10, 0) == GA_PCT_LO && GaPctOfFile(yasha2) == GA_PCT_LO);
    assert(Nioh3Training_GroupAiSet(GA_W_YASHA, 100, 0) == 100 && GaPctOfFile(yasha) == 100);
    assert(Nioh3Training_GroupAiGet(31) == g_ga_nboost && Nioh3Training_GroupAiGet(32) == 0 && Nioh3Training_GroupAiGet(30) == 0);
    g_ga_n_pass = 3; g_ga_n_fast = 4; assert(Nioh3Training_GroupAiGet(28) == 3 && Nioh3Training_GroupAiGet(29) == 4);
    assert(Nioh3Training_GroupAiSet(21, 0, 0) == 0 && g_ga_n_pass == 0 && g_ga_n_fast == 0);
    assert(Nioh3Training_GroupAiSet(GA_W_N, 1, 0) == -1);
    // 20. ini: list first, then AggressionYasha wins for Yasha's files; LeaveAlone read
    g_ini_list = "30B3D498:300,EEB022BC:125"; g_ini_yasha = 175; g_ini_leave = 0;
    GaLoadIni("x.ini");
    assert(g_ga_ready == 1 && g_ga_leave == 0 && g_ga_yasha == 175 && GaPctOfFile(yasha) == 175 && GaPctOfFile(yasha2) == 175);
    assert(GaPctOfFile(spear) == 125 && g_ga_nboost == 3 && GaNeedTick());
    g_ini_list = ""; g_ini_yasha = 100; g_ini_leave = 1; GaLoadIni("x.ini");
    assert(g_ga_nboost == 0 && g_ga_leave == 1 && GaPctOfFile(spear) == 100);

    // human cap
    assert(GaCapFor(1, 2, 0) == 2 && GaCapFor(1, 2, 4) == 4 && GaCapFor(0, 2, 4) == 2 && GaCapFor(1, 3, 2) == 3);
    printf("group_ai_test: ALL OK\n");
        // lanes: swarmer pairs share one cap slot, at most 2 swarmers attack at once
    assert(GaSwarmOthers(0, 0, 0) == 0 && GaSwarmOthers(2, 0, 0) == 2);
    assert(GaSwarmOthers(1, 1, 0) == 1 && GaSwarmOthers(2, 2, 0) == 1 && GaSwarmOthers(3, 3, 0) == 2);
    assert(GaSwarmOthers(1, 1, 1) == 0);                 // second swarmer joins the first one's slot
    assert(GaSwarmOthers(2, 2, 1) == -1);                // a third swarmer waits
    assert(GaSwarmOthers(3, 1, 1) == 2);                 // 2 melee + 1 swarmer: the second swarmer joins that slot (2 slots used)
    assert(GaSwarmOthers(1, 0, 1) == 1);                 // swarmer behind a non-swarmer: normal slot count
    return 0;
}
