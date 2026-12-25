// ct_show_test.cpp - "Show me": a trial laid out in time again. Built and run by ../build.bat.
#include <stdio.h>
#include <initializer_list>
#include "../ct_show_calc.h"
static int g_fail, g_checks;
#define CHECK(c) do { ++g_checks; if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); ++g_fail; } } while (0)
static CtTrial t; static CtPlan s;
static CtStep& Step(int id, int wait, int hold, int with = -1, int dir = 0) {
    CtStep& k = t.s[t.n++]; k.stance = -1; k.weapon = 1; k.wait = wait; k.hold = hold; k.delay = 17; k.act = 0x6000u + (uint32_t)t.n;
    if (id >= 0) { k.press.nin = 1; k.press.in[0] = (uint8_t)id; } if (with >= 0) { k.press.nheld = 1; k.press.held[0] = (uint8_t)with; } k.press.dir = dir; return k;
}
static bool Down(double at, int id, double last = -1e9) { uint64_t h[4]; CtShowAt(&s, last == -1e9 ? at : last, at, h); return CtBit(h, id) != 0; }
static int Stick(double at) { uint64_t h[4]; const int d = CtShowAt(&s, at, at, h); return d ? s.d[d - 1].dir : 0; }
static void Clear() { memset(&t, 0, sizeof t); t.weapon = 1; }
// performs it at a frame length and plays it with the real judge: the made-up game answers each press after its delay
static int Perform(double frame, int strict, int* missed) {
    CtPlay p; CtAct a; uint64_t prev[4] = {}; int presses = 0; double due[CT_STEPS]; int is[CT_STEPS], n = 0, done = 0;
    memset(&a, 0, sizeof a); CtPlayStart(&p, &t, strict, -1000);
    double last = -1e9; *missed = 0;
    for (double at = CtShowStart(&s) - 3; at < s.end; last = at, at += frame) {
        uint64_t h[4], neu[4]; CtShowAt(&s, last, at, h);
        for (int i = 0; i < 4; ++i) { neu[i] = h[i] & ~prev[i]; prev[i] = h[i]; }
        CtPress q; CtPlayTime(&p, at);
        if (CtActStep(&a, h, neu, at, p.last, 1, nullptr, &q)) {
            if (q.nin == 1 && q.in[0] == 64) { CtPlayPress(&p, &q); continue; }  // what is held with a button goes down first, as in a hand: the judge gets it, and takes it as no mistake
            const int k = presses;
            ++presses; CtPlayPress(&p, &q);
            for (int i = 0, c = 0; i < t.n; ++i) if (t.s[i].press.nin && c++ == k) { is[n] = i; due[n++] = at + t.s[i].delay; CHECK(q.nin == t.s[i].press.nin && !memcmp(q.in, t.s[i].press.in, (size_t)q.nin)); }
        }
        while (done < n && at >= due[done]) { CtMove m; memset(&m, 0, sizeof m); m.act = t.s[is[done]].act; m.t0 = at; m.stance = -1; m.weapon = 1; m.name = "Mid Quick 1"; m.kind = AO_L_BASIC; m.row = (int)m.act; CtPlayMove(&p, &m); ++done; }
        CtPlayTime(&p, at);
        if (p.phase == CTP_FAIL) { *missed = p.step + 1; return presses; }
        if (p.phase == CTP_DONE) return presses;
    }
    *missed = -1;
    return presses;
}
int main() {
    // one button, a hold not known, one too short to be seen, one held long
    Clear(); Step(1, 0, 0); Step(2, 700, 10); Step(1, 500, 900); CHECK(CtShowMake(&s, &t) && s.presses == 3);
    CHECK(!Down(-1, 1) && Down(0, 1) && Down(CT_SHOW_HOLD - 1, 1) && !Down(CT_SHOW_HOLD, 1));
    CHECK(Down(700, 2) && Down(749, 2) && !Down(750, 2) && Down(1200, 1) && Down(2099, 1) && !Down(2100, 1));
    CHECK(s.end == 2100 + CT_SHOW_TAIL && !Down(s.end, 1) && !Down(1e9, 1) && CtShowStart(&s) == 0);
    // the same button again: it goes up in between, also when it was recorded as held right up to the next press
    Clear(); Step(1, 0, 400); Step(1, 300, 60); CHECK(CtShowMake(&s, &t)); CHECK(Down(259, 1) && !Down(260, 1) && !Down(299, 1) && Down(300, 1));
    Clear(); Step(1, 0, 400); Step(1, 20, 60); CHECK(CtShowMake(&s, &t)); CHECK(Down(0, 1) && !Down(1, 1) && Down(20, 1));
    // held with it: before the button, and down through the next one
    Clear(); Step(1, 0, 60, 64); Step(4, 300, 60, 64); Step(2, 900, 60, 64); CHECK(CtShowMake(&s, &t));
    CHECK(!Down(-41, 64) && Down(-40, 64) && !Down(-40, 1) && Down(200, 64) && Down(359, 64) && !Down(360, 64) && !Down(1159, 64) && Down(1160, 64) && CtShowStart(&s) == -CT_SHOW_WITH);
    // the stick's own inputs are never pressed: they come from the stick
    Clear(); Step(0x20, 0, 60, 0x6A, CT_DIR_FWD); CHECK(CtShowMake(&s, &t) && !Down(10, 0x20) && !Down(10, 0x6A) && Stick(10) == CT_DIR_FWD);
    // the stick: before the button, never two at once
    Clear(); Step(1, 0, 60, -1, CT_DIR_BACK); Step(1, 100, 60, -1, CT_DIR_LEFT); CHECK(CtShowMake(&s, &t));
    CHECK(!Stick(-51) && Stick(-50) == CT_DIR_BACK && Stick(49) == CT_DIR_BACK && Stick(50) == CT_DIR_LEFT && Stick(209) == CT_DIR_LEFT && !Stick(210));
    // a move that came by itself: nothing is pressed, its time counts
    Clear(); Step(1, 0, 60); Step(-1, 400, 0); Step(2, 500, 60); CHECK(CtShowMake(&s, &t) && s.presses == 2 && !Down(400, 1) && !Down(400, 2) && Down(900, 2));
    Clear(); Step(-1, 0, 0); CHECK(!CtShowMake(&s, &t));
    Clear(); for (int i = 0; i < 5; ++i) Step(1, 60000, 60); CHECK(!CtShowMake(&s, &t));
    // a frame longer than the press: not lost
    Clear(); Step(1, 0, 60); CHECK(CtShowMake(&s, &t) && Down(120, 1, -10) && !Down(120, 1, 10));
    // a full trial fits
    Clear(); for (int i = 0; i < CT_STEPS; ++i) { CtStep& k = Step(0, 500, 60); k.press.nin = k.press.nheld = CT_IDS; for (int a = 0; a < CT_IDS; ++a) { k.press.in[a] = (uint8_t)(i * 3 + a); k.press.held[a] = (uint8_t)(i * 3 + 90 + a); } } CHECK(CtShowMake(&s, &t) && s.n <= CT_SHOW_N);
    // performed and judged, at 30, 60, 120 and 240 frames, easy and normal
    Clear(); Step(1, 0, 70); Step(1, 420, 0); Step(2, 333, 45, 64); Step(4, 610, 300, 64, CT_DIR_FWD); Step(1, 250, 60, -1, CT_DIR_BACK); CHECK(CtShowMake(&s, &t));
    for (double f : {33.34, 16.67, 8.34, 4.17}) for (int k : {CT_EASY, CT_NORMAL}) { int miss; CHECK(Perform(f, k, &miss) == 5); CHECK(miss == 0); if (miss) printf("  %.1f ms, %d: missed %d\n", f, k, miss); }
    // the stick: through the game's own sum it points where it should, for any camera; and CtDirOf sees the recorded direction
    for (int turn : {1, -1}) for (int d = 1; d < CT_DIR_N; ++d) for (double front = -3; front < 3; front += .37) for (double cam = -3; cam < 3; cam += .41) {
        const double a = CtShowAngle(d, front, turn); uint32_t x, y; CtShowRaw(a, cam, &x, &y);
        const double got = CtWrap(atan2((double)x - 127, (double)y - 127) + cam);
        if (x > 254 || y > 254 || fabs(CtWrap(got - a)) > .02 || CtDirOf(got, front, turn) != d) { CHECK(!"stick"); break; }
    }
    for (int i = 1; i < CSE_N; ++i) CHECK(k_ct_show_end[i] && *k_ct_show_end[i]);
    for (int i = 1; i < CSW_N; ++i) CHECK(k_ct_show_wait[i] && *k_ct_show_wait[i]);
    printf("ct_show_test: %d checks, %d failed\n", g_checks, g_fail);
    return g_fail != 0;
}
