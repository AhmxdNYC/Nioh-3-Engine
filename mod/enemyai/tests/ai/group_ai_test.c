// group_ai_test.c - [GroupAI] attack turns + enemy types (LeaveAlone, per-type aggression), no game. Real src/group_ai.h; every game call goes to a fake:
// Grva(rva) returns the address of a stub, B = 0, characters are byte buffers with the offsets the native code reads.
// Build: zig cc -target x86_64-windows-gnu -O0 -fms-extensions -Xclang -fasync-exceptions tests/group_ai_test.c -o group_ai_test.exe
#include <windows.h>
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#undef NDEBUG  // Zig -O2 defines it; harness assertions must execute.
#include <assert.h>

static uintptr_t B = 0;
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
static int ActorTeam(uint64_t a) { (void)a; return 1; }   // hostile
static int ActorHp(uint64_t a, uint64_t* c, uint64_t* m) { (void)a; (void)c; (void)m; return 0; }

// --- fake world ---------------------------------------------------------------------------------------------------
#define NCH 6
static uint8_t chr[NCH][0xAC00];
static uint8_t comp[NCH][0x100];
static uint64_t tgt[NCH];          // each character's target (a real object: GaDist2 reads its position)
static uint8_t elsewhere[2][0x200]; // targets that are not the player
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
#define RX_PURE_ONLY   // reactions.h: link data + exclusions only (the type-table fill GaTypeTick is game side)
// game calls go through GrFn (common/gamerva.h)
#define GrFn(rva) ((uintptr_t)B + Grva(rva))
#include "../../ai/ai_sites.h"   // the offsets the code under test reads (OFF_*), set in main as the game's code would
static int AiHookAt(void** s, uint64_t at, const uint8_t* b, int n, int h, void* d, const char* w) { (void)s; (void)at; (void)b; (void)n; (void)h; (void)d; (void)w; assert(!"no install in this test"); return 0; }
#define AI_HOOK(slot, site, stock, nhead, detour, what) AiHookAt((void**)&(slot), (uint64_t)(site), (stock), (int)sizeof(stock), (nhead), (void*)(detour), (what))
#define AI_NEED(feature, ...) 1
static int AiBossBars(uint64_t* o, int m) { (void)o; (void)m; return 0; }
#include "../../ai/group_ai.h"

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
        *(int32_t*)(chr[i] + OFF_ENEMYFLAG) = -1;
        *(uint64_t*)(chr[i] + 0x3B0) = (uint64_t)comp[i];
        tgt[i] = (uint64_t)chr[0];  // everyone targets the player
        nodes[i][2] = (uint64_t)chr[i];
        nodes[i][0] = (uint64_t)nodes[i + 1];
        Pos(i, 300.0f + 50.0f * i, 0);
    }
    nodes[NCH][0] = (uint64_t)nodes[0];  // head -> first; last -> head
    listbox = (uint64_t)nodes[NCH];
    player = (uint64_t)chr[0]; tgt[0] = (uint64_t)elsewhere[0]; Pos(0, 0, 0);  // chr 0 is the player (different target)
    g_ga_enable = 1; g_ga_lift = 0; memset(&g_ga_tab, 0, sizeof g_ga_tab); g_ga_tab.live = 5; g_fake_now += 100000;
    g_ga_n_check = g_ga_n_cap = g_ga_n_stag = g_ga_n_far = g_ga_n_allow = g_ga_n_outer = g_ga_n_pass = g_ga_n_fast = 0; veto_native_calls = 0; g_ga_leave = 1; NoTypes();
    o_ga_veto = f_native_veto; o_ga_tick = f_native_tick;
}
static uint8_t Ask(int i) { chr[i][OFF_WANT] = 1; return h_ga_veto((uint64_t)chr[i], 1); }

static void Offsets(void) { OFF_ENEMYFLAG = 0xAB94; OFF_ROLE = 0x1AE4; OFF_TIMER = 0xFB4; OFF_WANT = 0x3BA; OFF_WANT2 = 0x515; }   // game 3.0.1; any values would do
int main(void) {
    Offsets();
    // 1. attack turns (slots.h holds the rules, tests/ai/slots_test.c): the first may go, the next 300 ms later, three at once, the fourth waits
    World(); assert(Ask(1) == 0 && SlFind(&g_ga_tab, (uint64_t)chr[1])->grantT == g_fake_now);
    g_fake_now += 100; assert(Ask(2) == 1 && g_ga_n_stag == 1);
    g_fake_now += 300; assert(Ask(2) == 0); g_fake_now += 300; assert(Ask(3) == 0); g_fake_now += 300; assert(Ask(4) == 1 && g_ga_n_cap == 1);
    // 2. a turn that is not used comes back; a shot from range is never held back and takes no turn
    g_fake_now += 5000; assert(Ask(4) == 0);
    { int f = -1; for (int i = 0; i < RX_NFILES && f < 0; ++i) if (kSqFlags[i] & SQF_NOCAP) f = i; assert(f >= 0 && GaShoots(f, 900) && !GaShoots(f, 300) && !GaShoots(-1, 900));
      World(); Type(0, 5, f, GA_C_REG, 0); Pos(5, 900, 0); for (int i = 1; i <= 3; ++i) { assert(Ask(i) == 0); g_fake_now += 300; } assert(Ask(5) == 0 && Ask(4) == 1 && SlTaken(&g_ga_tab, &g_ga_sl, g_fake_now, 0) == 3); }
    // 3. beyond RangeCm: free to come, takes no turn
    World(); Pos(4, 1600, 0); assert(Ask(4) == 0 && SlTaken(&g_ga_tab, &g_ga_sl, g_fake_now, 0) == 0);
    // 4. an enemy who fights your companion: counted at his target, not in your turns
    World(); tgt[1] = tgt[2] = tgt[3] = tgt[4] = (uint64_t)elsewhere[1]; attacking[1] = attacking[2] = attacking[3] = 1; assert(Ask(4) == 1); attacking[1] = 0; assert(Ask(4) == 0 && SlTaken(&g_ga_tab, &g_ga_sl, g_fake_now, 0) == 0);
    st42[2] = 1; assert(GaCountOthers((uint64_t)chr[4], tgt[4]) == 1); excl[3] = 1; assert(GaCountOthers((uint64_t)chr[4], tgt[4]) == 0);
    // 5. a wish without a turn (his ran out, or he comes from far): taken back, and only then
    { World(); g_ga_ready = 1; const int spear0 = RxFileByKey(0xEEB022BCu); for (int i = 1; i <= 5; ++i) Type(i - 1, i, spear0, GA_C_REG, 0);
      for (int i = 1; i <= 3; ++i) { assert(Ask(i) == 0); g_fake_now += 300; }
      for (int i = 1; i <= 5; ++i) { SlMeasure(&g_ga_tab, (uint64_t)chr[i], SL_ST_FREE, 0, 300, 0, g_fake_now); SlFind(&g_ga_tab, (uint64_t)chr[i])->aware = 1; chr[i][OFF_WANT] = 1; }
      h_ga_tick((uint64_t)chr[1], 1.0f); assert(chr[1][OFF_WANT] == 1); h_ga_tick((uint64_t)chr[4], 1.0f); assert(chr[4][OFF_WANT] == 0 && chr[4][OFF_WANT2] == 1 && g_ga_n_late == 1);
      g_ga_enable = 0; h_ga_tick((uint64_t)chr[5], 1.0f); assert(chr[5][OFF_WANT] == 1); g_ga_enable = 1;
      g_fake_now += 200; h_ga_tick((uint64_t)chr[5], 1.0f); assert(chr[5][OFF_WANT] == 1); }   // not measured lately: hands off
    // 6. the enemy whose turn it is: his countdown is 0 in this very frame
    World(); { static int called; Type(0, 1, RxFileByKey(0xEEB022BCu), GA_C_REG, 0); *(int32_t*)(chr[1] + OFF_TIMER) = 777; g_ga_call_c = (LONG64)chr[1]; g_ga_call_t = (LONG64)g_fake_now; h_ga_tick((uint64_t)chr[1], 1.0f); assert(*(int32_t*)(chr[1] + OFF_TIMER) == 0);
      *(int32_t*)(chr[1] + OFF_TIMER) = 777; g_fake_now += 300; h_ga_tick((uint64_t)chr[1], 1.0f); assert(*(int32_t*)(chr[1] + OFF_TIMER) == 777); g_ga_call_c = 0; (void)called; }
    // 9. bool 0 and Enable 0 go to the native function
    World(); assert(h_ga_veto((uint64_t)chr[1], 0) == 0 && veto_native_calls == 1);
    g_ga_enable = 0; assert(Ask(1) == 1 && veto_native_calls == 2);
    // 10. no own character -> native answer
    World(); assert(h_ga_veto(0, 1) == 1 && veto_native_calls == 1);
    // 11. role lift: 2/3 -> 1, 0 and 1 untouched, only with LiftRoles
    { static uint8_t brain[0x2000]; int32_t* role = (int32_t*)(brain + OFF_ROLE);
      World(); *role = 3; h_ga_tick((uint64_t)brain, 1.0f); assert(*role == 3);
      g_ga_lift = 1; h_ga_tick((uint64_t)brain, 1.0f); assert(*role == 1);
      *role = 0; h_ga_tick((uint64_t)brain, 1.0f); assert(*role == 0); }
    // general attack rate (2026-12-04): all x class x type / 10^4, clamped 25..500; live get / set of the three settings
    assert(GaEffPct(100, 100, 100) == 100 && GaEffPct(150, 100, 100) == 150 && GaEffPct(150, 120, 100) == 180 && GaEffPct(150, 100, 200) == 300);
    assert(GaEffPct(500, 500, 500) == GA_PCT_HI && GaEffPct(25, 25, 25) == GA_PCT_LO && GaEffPct(100, 100, 10) == GA_PCT_LO);
    g_ga_all = 130; assert(GaAnyClassPct()); g_ga_all = 100; assert(!GaAnyClassPct());

    // ---- enemy types (2026-12-03) ----
    const int yasha = RxFileByKey(0x30B3D498u), yasha2 = RxFileByKey(0x284A4AFDu), spear = RxFileByKey(0xEEB022BCu);
    const int scampuss = RxFileByKey(0x67E2408Au), gozuki = RxFileByKey(0x0DF39322u);
    assert(yasha >= 0 && yasha2 >= 0 && spear >= 0 && scampuss >= 0 && gozuki >= 0);
    assert(RxExclInit() == 72);   // every listed never-touch / boss key except Saoirse 7880FF77, whose file is not in this link data
    // 13. class / info / pack / lookup
    g_ga_leave = 0; assert(GaLeftAlone(GaInfo(-1, GA_C_ALLY, 0)) && !GaLeftAlone(GaInfo(-1, GA_C_NEVER, 0))); g_ga_leave = 1; assert(GaLeftAlone(GaInfo(-1, GA_C_ALLY, 0)) && !GaLeftAlone(-1));   // a companion: native whatever LeaveAlone says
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
    // 14. LeaveAlone: a never-touch yokai and a yokai boss in his own fight are answered by the game; LeaveAlone 0 = our turns; a boss-bar Yasha always gets our turns
    World(); Type(0, 3, scampuss, GA_C_NEVER, 0); assert(Ask(3) == 1 && veto_native_calls == 1 && g_ga_n_pass == 1);
    g_ga_leave = 0; assert(Ask(3) == 0 && veto_native_calls == 1); World(); Type(0, 3, gozuki, GA_C_BOSSFIGHT, 1); assert(Ask(3) == 1 && veto_native_calls == 1);
    World(); Type(0, 3, yasha, GA_C_REG, 1); assert(Ask(3) == 0 && veto_native_calls == 0);
    // 15. a mage: his own countdown decides
    { const int mage = RxFileByKey(0xA2356ED4u); World(); Type(0, 3, mage, GA_C_NEVER, 0); for (int i = 1; i <= 2; ++i) { Ask(i); g_fake_now += 300; } assert(Ask(3) == 0 && veto_native_calls == 0 && g_ga_n_cast >= 1); }
    // 17. per-type aggression: parse, Yasha key, counting, clamps
    memset(g_ga_pct, 0, sizeof g_ga_pct); g_ga_nboost = 0;
    assert(GaParseAggr(" EEB022BC:150, DEADBEEF:300,30B3D498:50 ,junk,") == 2 && g_ga_nboost == 2);   // unknown key skipped
    assert(GaPctOfFile(spear) == 150 && GaPctOfFile(yasha) == 50 && GaPctOfFile(yasha2) == 100 && GaPctOfFile(-1) == 100);
    GaSetYasha(200); assert(GaPctOfFile(yasha) == 200 && GaPctOfFile(yasha2) == 200 && g_ga_nboost == 3);
    GaSetYasha(9999); assert(g_ga_yasha == GA_PCT_HI && GaPctOfFile(yasha) == GA_PCT_HI);
    GaSetYasha(100); assert(GaPctOfFile(yasha) == 100 && g_ga_nboost == 1);
    GaSetPct(spear, 100); assert(g_ga_nboost == 0);
    GaSetYasha(250); assert(g_ga_yboss == 300); g_ga_yboss = 100;   // as shipped; stock for the next part
    // 18. countdown hook: Yasha counts down 2.5x, an unknown / unlisted enemy at stock speed, a yokai boss fight untouched
    World(); { static uint8_t brain[0x2000]; int32_t* role = (int32_t*)(brain + OFF_ROLE);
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
    // 19. a yokai boss in his own fight: AggressionYokaiBoss in whole steps, as the game counts them (cvttss2si). sum = what his countdown really loses
    { World(); g_ga_leave = 1; g_ga_enable = 1; const int pcts[] = {100, 130, 150, 200, 75, 25, 500}; const float dts[] = {1.0f, 2.0f, 5.0f, 1.18f, 1.9f};   // 60 fps (and 120: every 2nd frame), 30 fps, far away, 51 fps, 32 fps
      for (int p = 0; p < 7; ++p) for (int d = 0; d < 5; ++d) { World(); g_ga_yboss = pcts[p]; memset(g_ga_cy, 0, sizeof g_ga_cy); Type(0, 1, -1, GA_C_BOSSFIGHT, 1); long got = 0, hi = 0; const long stock = (long)dts[d] * 1000;
          for (int i = 0; i < 1000; ++i) { g_fake_now += 16; h_ga_tick((uint64_t)chr[1], dts[d]); assert(tick_dt >= 0); got += (int)tick_dt; if ((int)tick_dt > hi) hi = (int)tick_dt; const long due = (long)dts[d] * (i + 1) * pcts[p] / 100; assert(got <= due && got >= due - 1); }
          assert(got == stock * pcts[p] / 100); assert(hi <= ((int)dts[d] * pcts[p] + 99) / 100); }
      // the main turn at 60 fps: 120..300 at 10 a unit = 0.2..0.5 s; 130 % = 0.15..0.38 s
      g_ga_yboss = 130; const int wait[2][2] = {{120, 10}, {300, 24}}; for (int w = 0; w < 2; ++w) { memset(g_ga_cy, 0, sizeof g_ga_cy); World(); Type(0, 1, -1, GA_C_BOSSFIGHT, 1); int left = wait[w][0], n = 0; while (left > 0) { g_fake_now += 16; h_ga_tick((uint64_t)chr[1], 1.0f); left -= 10 * (int)tick_dt; ++n; } assert(n == wait[w][1]); }
      // two bosses keep their own rest; a pause, another character at the address and another percent begin at zero; a step under 1 stays as it is
      memset(g_ga_cy, 0, sizeof g_ga_cy); uint64_t t = 100000; for (int i = 0; i < 3; ++i) { assert(GaCarryDt(11, 1, 1.0f, 130, t) == 1.0f); t += 16; } assert(GaCarryDt(22, 2, 1.0f, 130, t) == 1.0f && GaCarryDt(11, 1, 1.0f, 130, t) == 2.0f);
      memset(g_ga_cy, 0, sizeof g_ga_cy); for (int i = 0; i < 3; ++i) GaCarryDt(11, 1, 1.0f, 130, t); assert(GaCarryDt(11, 1, 1.0f, 130, t + 1001) == 1.0f && g_ga_cy[0].acc == 30); for (int i = 0; i < 2; ++i) GaCarryDt(11, 1, 1.0f, 130, t + 1001); assert(GaCarryDt(11, 9, 1.0f, 130, t + 1001) == 1.0f && g_ga_cy[0].acc == 30);
      for (int i = 0; i < 2; ++i) GaCarryDt(11, 9, 1.0f, 130, t + 1001); assert(GaCarryDt(11, 9, 1.0f, 120, t + 1001) == 1.0f && g_ga_cy[0].acc == 20); assert(GaCarryDt(11, 9, 0.6f, 120, t + 1001) == 0.6f && GaCarryDt(11, 9, 0.0f, 120, t + 1001) == 0.0f && g_ga_cy[0].acc == 20);
      // a full table gives the game's own step, and a slot nobody used for a second is taken again
      memset(g_ga_cy, 0, sizeof g_ga_cy); for (uint64_t b = 1; b <= GA_CY_N; ++b) GaCarryDt(b, b, 5.0f, 130, t); assert(GaCarryDt(99, 99, 5.0f, 130, t) == 5.0f && GaCarryDt(99, 99, 5.0f, 130, t + 1001) == 6.0f);
      // the shortcut in the middle of a fight: off = the game's own step in the very next frame and nothing written, on = the setting again, from zero
      World(); g_ga_leave = 1; g_ga_yboss = 130; memset(g_ga_cy, 0, sizeof g_ga_cy); Type(0, 1, -1, GA_C_BOSSFIGHT, 1); for (int i = 0; i < 3; ++i) { h_ga_tick((uint64_t)chr[1], 1.0f); assert(tick_dt == 1.0f); } assert(g_ga_cy[0].acc == 90);
      { static uint8_t keep[sizeof chr[1]]; memcpy(keep, chr[1], sizeof keep); g_ga_enable = 0; ++g_ga_cy_era; for (int i = 0; i < 20; ++i) { h_ga_tick((uint64_t)chr[1], 1.0f); assert(tick_dt == 1.0f); } assert(g_ga_cy[0].acc == 90 && !memcmp(keep, chr[1], sizeof keep)); }
      g_ga_enable = 1; ++g_ga_cy_era; h_ga_tick((uint64_t)chr[1], 1.0f); assert(tick_dt == 1.0f && g_ga_cy[0].acc == 30); g_ga_yboss = 300; for (int i = 0; i < 5; ++i) { h_ga_tick((uint64_t)chr[1], 1.0f); assert(tick_dt == 3.0f); }
      g_ga_enable = 0; h_ga_tick((uint64_t)chr[1], 1.0f); assert(tick_dt == 1.0f); Type(0, 1, spear, GA_C_REG, 1); g_ga_hum = 200; h_ga_tick((uint64_t)chr[1], 1.0f); assert(tick_dt == 1.0f); g_ga_hum = 100; g_ga_enable = 1;
      // nobody else: a human boss and an ordinary yokai keep the old way (the percent on the step, the fraction is the game's to cut)
      World(); g_ga_hum = 200; g_ga_yok = 170; g_ga_hboss = 180; Type(0, 1, spear, GA_C_REG, 1); Type(1, 2, yasha, GA_C_REG, 0); GaSetYasha(100); h_ga_tick((uint64_t)chr[1], 1.0f); assert(tick_dt == 3.6f); h_ga_tick((uint64_t)chr[2], 1.0f); assert(tick_dt > 1.69f && tick_dt < 1.71f);
      g_ga_hum = g_ga_yok = 100; g_ga_yboss = 100; }
    // 20. ini: list first, then AggressionYasha wins for Yasha's files; LeaveAlone read
    g_ini_list = "30B3D498:300,EEB022BC:125"; g_ini_yasha = 175; g_ini_leave = 0;
    GaLoadIni("x.ini");
    assert(g_ga_ready == 1 && g_ga_leave == 0 && g_ga_yasha == 175 && GaPctOfFile(yasha) == 175 && GaPctOfFile(yasha2) == 175);
    assert(GaPctOfFile(spear) == 125 && g_ga_nboost == 3);
    g_ini_list = ""; g_ini_yasha = 100; g_ini_leave = 1; GaLoadIni("x.ini");
    assert(g_ga_nboost == 0 && g_ga_leave == 1 && GaPctOfFile(spear) == 100);

    printf("group_ai_test: ALL OK\n");
    return 0;
}
