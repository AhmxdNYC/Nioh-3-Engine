// arts_gauge_test.c - the REAL common/arts_gauge.h on a made-up AP object and made-up game code: a small copy of the game's AP tick (drain,
// countdown, end) runs between the calls, so "always full" and "never ends" are shown against what the game does. build.bat runs it.
#include <windows.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
static uint32_t g_from; static int g_n, g_bad; static uintptr_t B; static int g_sets, g_ap, g_codeOk = 1, g_lost; static float g_len = 50.f;
#define CHECK(c) do { ++g_n; if (!(c)) { ++g_bad; printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)
static void Log(const char* f, ...) { (void)f; }
static uint8_t g_full[16] = {0xF3, 0x0F, 0x10, 0x80, 0x18, 0x39, 0, 0, 0x0F, 0x2F, 0x80, 0x1C, 0x39, 0, 0};
static uint8_t g_drain[32] = {0xF3, 0x0F, 0x10, 0x43, 0x38, 0x0F, 0x2F, 0x43, 0x78, 0x72, 0x12, 0xF3, 0x0F, 0x10, 0x4B, 0x14};
static uint8_t g_start[16] = {0xC6, 0x07, 0x01, 0xE8, 0, 0, 0, 0, 0xF3, 0x0F, 0x11, 0x43, 0x40};
static uint8_t g_early[64], g_end[16] = {0xBA, 0xEE, 0, 0, 0}, g_charge[24], g_row[32];  // start with the EE test before it, the end, the charge, a row's condition
static uint8_t g_ee[40] = {0xBA, 0xEE, 0, 0, 0, 0xE8}; static int g_engaged;
static void Set(float* g, float v, uint8_t quiet) { ++g_sets; CHECK(quiet == 1); g[0] = v > g[1] ? g[1] : v; }
static float Length(uint8_t* o) { (void)o; return g_len; }
static uint32_t Off(const void* p) { return (uint32_t)((uintptr_t)p - B); }
static uint32_t Grva(uint32_t r) { return r == 0x23AA5A1 ? Off(g_full) : r == g_lost ? 0 : r == 0x358D67 ? Off(g_drain) : r == 0x601FC8 ? Off((void*)Set) : r == 0x1A5F3C7 ? (g_from ? g_from : Off(g_start)) : r == 0x358EC2 ? Off(g_ee) : r == 0x968A5F ? Off(g_end) : r == 0x1A59B60 ? Off(g_charge) : r == 0xA41FF ? Off(g_row) : 0; }
static uint8_t Test(uint64_t c, uint32_t id) { (void)c; CHECK(id == 0xEE); return (uint8_t)g_engaged; }
static DWORD g_clock = 0xFFFFFF00u; static DWORD Clock(void) { return g_clock; }
#define GetTickCount Clock
static uint8_t g_holds; static uint8_t Cond(uint64_t s, uint32_t c, int32_t a, int32_t b) { (void)s; (void)c; CHECK(a == 5 && b == 6); return g_holds; }
static void Call(uint8_t* p, void* fn) { const int32_t rel = (int32_t)((intptr_t)fn - (intptr_t)(p + 5)); p[0] = 0xE8; memcpy(p + 1, &rel, 4); }
static uint32_t g_have; static uint64_t Has(uint64_t c, uint32_t id) { (void)c; return g_have && (id == g_have || g_have == 1); }
static uint64_t Look(uint64_t c, uint32_t id) { (void)c; CHECK(id == 0x36D8); return g_ap; }
#define GrFn(r) ((r) == 0x357818 ? (uintptr_t)Look : 0)
static int ApCodeOk(void) { return g_codeOk; }
#define N3_ARTS_GAUGE_KEEP
#include "../../common/arts_gauge.h"
static uint8_t me[0x400], st[0x4000], *o = st + 0x3908;
#define F(x) (*(float*)(o + (x)))
static void Tick(float dt) {  // the game's own (18B918)
    if (!g_ap) { if (F(0x38) >= F(0x78)) { F(0x10) -= F(0x14) / F(0x7C) * dt; if (F(0x10) < 0) F(0x10) = 0; } F(0x38) += dt; if (F(0x38) > F(0x78)) F(0x38) = F(0x78); }
    else { F(0x40) -= dt; if (F(0x40) < 0) { g_ap = 0; F(0x10) = 0; } }
}
static void Run(float sec, int full, int hold) { for (float t = 0; t < sec; t += .05f) { ApgKeep((uint64_t)me, full, hold); Tick(.05f); } }
static void Fresh(void) { memset(&g_apg, 0, sizeof g_apg); g_sets = 0; g_ap = 0; F(0x10) = 200; F(0x14) = 1000; F(0x38) = 9; F(0x40) = 50; F(0x78) = 10; F(0x7C) = 20; }
int main(void) {
    B = (uintptr_t)GetModuleHandleA(0);
    const int32_t rel = (int32_t)((intptr_t)Length - (intptr_t)(g_start + 8)); memcpy(g_start + 4, &rel, 4);
    *(uint64_t*)(me + 0x3A0) = (uint64_t)st; *(uint64_t*)(o + 0x28) = (uint64_t)me;
    Fresh(); CHECK(ApgGauge() == 0x3918);
    CHECK(ApgKeep((uint64_t)me, 0, 0) == 0 && F(0x10) == 200 && F(0x38) == 9 && F(0x40) == 50 && !g_sets);  // both off: nothing written
    CHECK(ApgKeep((uint64_t)me, 1, 0) == (APG_FILLED | APG_WAITING) && F(0x10) == 1000 && g_sets == 1);
    Run(60, 1, 0); CHECK(F(0x10) == 1000 && g_sets == 1);                       // a minute without a hit: full, never set again
    Run(60, 0, 0); CHECK(F(0x10) == 0);                                         // off: the game drains it again
    // always full only: AP runs its normal time, then the gauge is full again at once
    Fresh(); g_ap = 1; F(0x10) = 1000; Run(40, 1, 0); CHECK(g_ap && F(0x40) < 11); Run(15, 1, 0); CHECK(!g_ap && F(0x10) == 1000);
    // never ends: two minutes later still on; switched off it ends after its normal time
    Fresh(); g_ap = 1; F(0x10) = 1000; Run(120, 0, 1); CHECK(g_ap && F(0x40) > 49); Run(40, 0, 0); CHECK(g_ap); Run(15, 0, 0); CHECK(!g_ap && F(0x10) == 0);
    // AP is not on: its time is left alone; so it is when the status lookup is other code
    Fresh(); F(0x40) = 7; CHECK(ApgKeep((uint64_t)me, 0, 1) == 0 && F(0x40) == 7); g_ap = 1; g_codeOk = 0; CHECK(ApgKeep((uint64_t)me, 0, 1) == 0 && F(0x40) == 7); g_codeOk = 1;
    g_len = 0; CHECK(ApgKeep((uint64_t)me, 0, 1) == 0 && F(0x40) == 7); g_len = 50; F(0x40) = -1; CHECK(ApgKeep((uint64_t)me, 0, 1) == 0 && F(0x40) == -1);  // ending: let it
    // nobody there, another character's object, no maximum: nothing
    Fresh(); CHECK(ApgKeep(0, 1, 1) == 0); *(uint64_t*)(o + 0x28) = 1; CHECK(ApgKeep((uint64_t)me, 1, 1) == 0); *(uint64_t*)(o + 0x28) = (uint64_t)me;
    F(0x14) = 0; CHECK(ApgKeep((uint64_t)me, 1, 1) == 0 && F(0x38) == 9 && !g_sets);
    // a place that is missing or has other code: refused, nothing written
    const int lost[3] = {0x358D67, 0x601FC8, 0x1A5F3C7};
    for (int i = 0; i < 3; ++i) { Fresh(); g_lost = lost[i]; CHECK(ApgKeep((uint64_t)me, 1, 1) == -1 && F(0x10) == 200 && F(0x38) == 9 && !g_sets); }
    g_lost = 0; Fresh(); g_drain[15] = 0x18; CHECK(ApgKeep((uint64_t)me, 1, 1) == -1 && !g_sets); g_drain[15] = 0x14;
    Fresh(); CHECK(ApgKeep(8, 1, 1) == -1 && ApgKeep((uint64_t)me, 1, 1) == -1 && !g_sets);  // a fault: never again
    // the glow's "is an enemy engaged": yes for the player while it is kept up, the game's own answer for everybody else and as soon as it is not
    { const int32_t a = (int32_t)((intptr_t)Test - (intptr_t)(g_ee + 10)), b = (int32_t)((intptr_t)Has - (intptr_t)(g_ee + 32)); memcpy(g_ee + 6, &a, 4); g_ee[27] = 0xE8; memcpy(g_ee + 28, &b, 4); }
    static uint8_t ctrl[16]; float a = 0, b = 0; Fresh(); CHECK(ApgWatch((uint64_t)me, &a, &b) == -1); *(uint64_t*)(me + 0x3B0) = (uint64_t)ctrl;
    CHECK(ApgWatch((uint64_t)me, &a, &b) == 0 && a == 200 && b == 1000 && g_apg_test == Test && !g_sets);
    g_have = 0x480D; CHECK(ApgWatch((uint64_t)me, &a, &b) == APG_S_480D); g_have = 0x3F78; CHECK(ApgWatch((uint64_t)me, &a, &b) == APG_S_READY);
    g_have = 1; g_engaged = 1; o[0x44] = 1; CHECK(ApgWatch((uint64_t)me, &a, &b) == 31 && ApgWatch(0, &a, &b) == -1); g_engaged = 0; o[0x44] = 0;
    CHECK(ApgGlowSiteOk()); g_lost = 0x358EC2; CHECK(!ApgGlowSiteOk()); g_lost = 0;
    CHECK(!ApgGlowTest(77, 0xEE) && !ApgGlowTest(0, 0xEE)); g_apg_ctrl = 77; g_apg_at = (LONG)g_clock;
    CHECK(ApgGlowTest(77, 0xEE) == 1 && !ApgGlowTest(78, 0xEE) && !ApgGlowTest(0, 0xEE)); g_clock += 499; CHECK(ApgGlowTest(77, 0xEE) == 1);  // across the clock's wrap
    g_clock += 1; CHECK(!ApgGlowTest(77, 0xEE)); g_engaged = 1; CHECK(ApgGlowTest(77, 0xEE) == 1 && ApgGlowTest(78, 0xEE) == 1);
    CHECK(!ApgGlowing((uint64_t)me)); o[0x44] = 1; CHECK(ApgGlowing((uint64_t)me) && !ApgGlowing(0) && !ApgGlowing(8));
    // the other places: each is taken only when it calls the same test; the start's call is 20h (3.00) or 24h (2.02) before the known spot
    uint8_t* at[APG_AT_N]; g_engaged = 0; ApgSites(at); CHECK(!at[0] && !at[1] && !at[2] && !at[3]);
    Call(g_end + 5, (void*)Test); Call(g_charge + 12, (void*)Test); Call(g_row + 18, (void*)Cond); ApgSites(at);
    CHECK(!at[APG_AT_START] && at[APG_AT_END] == g_end + 5 && at[APG_AT_CHARGE] == g_charge + 12 && at[APG_AT_COND] == g_row + 18);
    Call(g_end + 5, (void*)Has); ApgSites(at); CHECK(!at[APG_AT_END] && at[APG_AT_CHARGE]);  // somebody else's hook: left alone
    for (int d = 0x20; d <= 0x24; d += 4) {
        memset(g_early, 0, sizeof g_early); Call(g_early + 0x30 - d, (void*)Test); Call(g_early + 0x30 - 0x15, (void*)Has); g_from = Off(g_early + 0x30); ApgSites(at);
        CHECK(at[APG_AT_START] == g_early + 0x30 - d);
    }
    // AP does not end for want of an enemy: with the gauge kept full, or with AP kept on alone; then the game's answer again
    g_clock += 5000; CHECK(!ApgEndTest(77, 0xEE)); g_apg_holdAt = (LONG)g_clock; CHECK(ApgEndTest(77, 0xEE) == 1 && !ApgEndTest(78, 0xEE) && !ApgGlowTest(77, 0xEE));
    g_clock += 500; CHECK(!ApgEndTest(77, 0xEE)); g_apg_at = (LONG)g_clock; CHECK(ApgEndTest(77, 0xEE) == 1);
    // the condition of a status row: only the player's 480D, only "in a fight" (or hanging on another status), only while the gauge is kept full
    static uint8_t row[0x40]; uint64_t s = (uint64_t)row; g_apg_cond = Cond; *(uint64_t*)(row + 8) = (uint64_t)me; *(uint32_t*)(row + 0x1C) = 0x480D;
    CHECK(!ApgCond(s, 0x328, 5, 6)); g_apg_me = (uint64_t)me; CHECK(ApgCond(s, 0x328, 5, 6) == 1 && ApgCond(s, 0x1E96, 5, 6) == 1 && !ApgCond(s, 0x596, 5, 6) && !ApgCond(0, 0x328, 5, 6));
    CHECK(g_apg_seen[0].seen == 2 && g_apg_seen[0].cond == 0x328 && g_apg_seen[0].a == 5 && g_apg_seen[0].b == 6 && !g_apg_seen[2].seen);
    *(uint32_t*)(row + 0x1C) = 0x36D8; CHECK(!ApgCond(s, 0x328, 5, 6) && g_apg_seen[2].seen == 2); g_holds = 1; CHECK(ApgCond(s, 0x328, 5, 6) == 1); g_holds = 0;
    *(uint32_t*)(row + 0x1C) = 0x480D; *(uint64_t*)(row + 8) = 1; CHECK(!ApgCond(s, 0x328, 5, 6)); *(uint64_t*)(row + 8) = (uint64_t)me;
    g_clock += 500; CHECK(!ApgCond(s, 0x328, 5, 6)); g_holds = 1; CHECK(ApgCond(s, 0x596, 5, 6) == 1);
    // switched off or practice left: no 500 ms wait, every question gets the game's answer from the very next one, and AP ends as the game ends it
    #define ALL(c) (ApgGlowTest(c, 0xEE) | ApgEndTest(c, 0xEE) << 1 | ApgCond(s, 0x328, 5, 6) << 2)
    g_holds = 0; g_engaged = 0; ApgAnswer((uint64_t)me, 77, 1, 1); CHECK(ALL(77) == 7 && !ApgGlowTest(78, 0xEE) && !ApgEndTest(78, 0xEE));
    ApgAnswer(0, 0, 0, 0); CHECK(ALL(77) == 0 && ALL(0) == 0); ApgAnswer((uint64_t)me, 77, 1, 0); CHECK(ALL(77) == 7);
    ApgAnswer((uint64_t)me, 77, 0, 1); CHECK(ALL(77) == 2);  // only "never ends": the glow and the start keep the game's rule
    ApgAnswer((uint64_t)me, 77, 0, 0); CHECK(ALL(77) == 0); ApgAnswer((uint64_t)me, 0, 1, 1); CHECK(ALL(77) == 0);
    ApgAnswer((uint64_t)me, 77, 1, 1); g_clock += 500; CHECK(ALL(77) == 0);  // Training itself stopped (a loading screen): after half a second
    g_engaged = g_holds = 1; CHECK(ALL(77) == 7); g_engaged = g_holds = 0;  // a real fight: the game says yes by itself
    g_from = 0; Fresh(); g_ap = 1; F(0x10) = 1000; ApgAnswer((uint64_t)me, 77, 1, 1); Run(120, 1, 1); CHECK(g_ap && ApgEndTest(77, 0xEE) == 1);  // two minutes in AP, then off:
    ApgAnswer(0, 0, 0, 0); CHECK(!ApgEndTest(77, 0xEE)); Run(51, 0, 0); CHECK(!g_ap && F(0x10) == 0);  // the next action may end it, its own time does
    printf(g_bad ? "arts_gauge_test: %d of %d FAILED\n" : "arts_gauge_test: %d of %d ok\n", g_bad ? g_bad : g_n, g_n);
    return g_bad != 0;
}
