// ct_one_test.cpp - "One by one" without a game: which presses it gets, when it stands still, what the hand's button means then. Built and run by ../build.bat.
#include <windows.h>
#include <math.h>
#include <initializer_list>
#include "../ct_one_calc.h"
static int g_fail, g_checks;
#define CHECK(c) do { ++g_checks; if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); ++g_fail; } } while (0)
enum { X = 0, Y = 1, B = 4, LB = 5, WALK = 0x20, CAMERA = 0x60, RB1 = 3, RB2 = 23 };
static CtTrial g_t;
static CtStep& Add(int in, int wait, int delay, uint32_t act) { CtStep& s = g_t.s[g_t.n++]; s = CtStep(); s.wait = wait; s.delay = delay; s.act = act; s.weapon = 1; s.stance = CT_ST_MID; snprintf(s.name, sizeof s.name, "Mid Quick %d", g_t.n); if (in >= 0) { s.press.nin = 1; s.press.in[0] = (uint8_t)in; } return s; }
struct Game {
    CtPlay p; CtOne o; double now = 5000; uint64_t real[4] = {}, out[4] = {}; int told = 0; bool stood = false;
    Game(int strict = CT_NORMAL) { memset(&o, 0, sizeof o); o.step = -1; CtPlayStart(&p, &g_t, strict, now); }
    bool Has(int id) { return CtBit(out, id) != 0; }
    void Look() { told += CtOneFilter(&o, &p, real, now, out); }
    void Set(int id, bool d) { const uint64_t b = 1ull << (id & 63); if (d) real[id >> 6] |= b; else real[id >> 6] &= ~b; }
    bool Frames(double ms) { for (const double e = now + ms; now < e && !stood;) { now = now + 8 < e ? now + 8 : e; Look(); if (CtOneTime(&o, &p, now)) { stood = true; o.heldAt = 77; } else CtPlayTime(&p, now); } return stood; }
    bool Press(int id) { Set(id, true); Look(); if (Has(id)) { CtPress q = {}; q.nin = 1; q.in[0] = (uint8_t)id; q.t = now; CtPlayPress(&p, &q); } return Has(id); }
    void Up(int id) { Set(id, false); Look(); }
    void Move(uint32_t act) { CtMove m = {}; m.act = act; m.row = (int)act; m.weapon = 1; m.stance = CT_ST_MID; m.kind = AO_L_BASIC; m.name = "Mid Quick 1"; m.t0 = now; CtPlayMove(&p, &m); }
    void One() { Look(); Press(X); Frames(8); Move(0x61CC); Up(X); }
};
static void Run() {
    CHECK(CT_ONE_MS == 10000);
    for (int strict : {CT_EASY, CT_NORMAL, CT_STRICT}) {
        { Game g(strict); CHECK(g.Press(Y) && !g.told); g.Up(Y); CHECK(!g.Frames(20000) && g.p.phase == CTP_READY); }  // before step 1 everything goes through and nothing stands still
        { Game g(strict); g.One(); const double t = g.p.last; g.Frames(330); CHECK(g.Press(Y)); g.Frames(60); g.Move(0x61CD); CHECK(g.p.step == 2 && !g.told && !g.o.helped); (void)t; }
        { Game g(strict); g.One(); const double t = g.p.last; CHECK(g.Frames(5000) && g.p.phase == CTP_RUN && g.o.verdict == CTV_LATE); CHECK(g.now - t >= 330 && g.now - t <= 363); }  // the recorded time and a little
    }
    { Game g; g.One(); g.Frames(100); CHECK(!g.Press(B) && g.told == 1 && g.o.state == CTO1_WRONG); CHECK(g.Frames(2000) && g.now - g.p.last >= 330 && g.now - g.p.last < 340);  // stands still when the step is due
      CHECK(!g.Press(Y) && g.told == 1);  // should the game look at its buttons now: nothing gets through while time stands still
      CtMap m = {}; m.code[Y] = CTB_Y; m.votes[Y] = 3; m.code[B] = CTB_B; m.votes[B] = 3; auto up = [](uint16_t) { return false; };
      CHECK(CtOneHand(&g.p, &m, CTB_Y, up) == 1 && CtOneHand(&g.p, &m, CTB_B, up) == 0 && CtOneHand(&g.p, &m, CTB_A, up) == -1);
      CtOneGo(&g.o, &g.p, &m, CTB_Y); g.stood = false; g.Look(); CHECK(g.Has(Y) && !g.Has(B) && g.o.given && g.o.state == CTO1_FREE); g.Up(B); CHECK(!g.Has(B)); CHECK(g.Has(Y)); }
    { Game g; g.One(); CHECK(g.Frames(2000)); CtMap m = {}; m.code[Y] = CTB_Y; m.votes[Y] = 3; CtOneGo(&g.o, &g.p, &m, CTB_Y); g.stood = false; g.Look(); CHECK(g.Has(Y)); g.Frames(40); CHECK(g.Has(Y)); g.Frames(20); CHECK(!g.Has(Y)); }  // let go before time ran: a short press, and it ends
    { Game g; g.One(); CHECK(g.Frames(2000)); g.Set(B, true); CtMap m = {}; CtOneGo(&g.o, &g.p, &m, CTB_B); g.stood = false; const uint64_t at = g.o.heldAt; g.Look(); CHECK(!g.Has(B) && g.told == 1 && !g.o.given); CHECK(g.Frames(20) && g.o.heldAt == at); }  // unknown and wrong: again, and the time goes on counting
    // the stick, the camera and what is held since before are never touched; a kept press stays away until it is let go, also when the trial is over
    { Game g; g.Set(LB, true); g.One(); CHECK(g.Has(LB)); g.Frames(60); g.Set(WALK, true); g.Set(CAMERA, true); g.Look(); CHECK(g.Has(WALK) && g.Has(CAMERA) && !g.told); g.Press(B); CHECK(g.Has(WALK)); CtPlayAgain(&g.p, g.now, 1); g.Look(); CHECK(!g.Has(B)); g.Up(B); CHECK(g.Press(B)); }
    { Game g; g.One(); g.Frames(20); CHECK(g.p.last > 0 && !g.Press(X) && g.told == 0); g.Up(X); }  // step 1's button once more, right away: kept back without a word
    // wrong first, then right in time: no standstill
    { Game g; g.One(); g.Frames(100); g.Press(B); g.Up(B); g.Frames(200); CHECK(g.Press(Y)); g.Frames(60); g.Move(0x61CD); CHECK(g.p.step == 2 && !g.o.helped && g.o.state != CTO1_HELD); }
    // a little early and the game made nothing of it: stands still, once; after the right press the move decides
    { Game g; g.One(); g.Frames(100); CHECK(g.Press(Y)); g.Up(Y); CHECK(g.Frames(2000) && g.o.verdict == CTV_EARLY && g.p.phase == CTP_RUN); CtMap m = {}; m.code[Y] = CTB_Y; m.votes[Y] = 3; CtOneGo(&g.o, &g.p, &m, CTB_Y); g.stood = false; g.Set(Y, true); g.Look(); CHECK(g.Has(Y)); { CtPress q = {}; q.nin = 1; q.in[0] = Y; q.t = g.now; CtPlayPress(&g.p, &q); } CHECK(!g.Frames(3000) && g.p.phase == CTP_FAIL); }
    for (double f : {4., 8.3, 16.7, 33.3}) { Game g; g.One(); const double t = g.p.last; while (!CtOneTime(&g.o, &g.p, g.now) && g.now < t + 900) g.now += f; CHECK(g.now - t >= 330 && g.now - t <= 330 + 33.4 && g.now + f - t < 330 + 69); }  // at any frame rate the press after it is in the measured time
    // Dual Swords as measured: the window of Low Quick 2 ends 550 ms after its press (recorded 531), that of Low Quick 1 583 ms (502). The press comes one frame after the standstill
    for (double f : {4.2, 8.3, 16.7}) for (int i = 0; i < 2; ++i) for (double off = 0; off < f; off += 1.1) {
        const int due = i ? 502 : 531, end = i ? 583 : 550; Game g; g_t.s[1].wait = due; g.One(); const double t = g.p.last; g.now = t + off;
        while (!CtOneTime(&g.o, &g.p, g.now, t + end) && g.now < t + 900) g.now += f;
        CHECK(g.now - t >= due - f - 1.01 && g.now - t <= due + 33.1 && g.now - t + f < end); g_t.s[1].wait = 330;
    }
    { Game g; g.One(); const double t = g.p.last; while (!CtOneTime(&g.o, &g.p, g.now, t + 200) && g.now < t + 900) g.now += 8.3; CHECK(g.now - t >= 330 && g.now - t <= 363); }  // it ended long before the recorded press: not this step's
    CHECK(fabs(CtOneEnd(1400, 1000, 24, 33) - 1550) < .01 && fabs(CtOneEnd(1200, 1000, 24, 33) - 1275) < .01 && !CtOneEnd(1400, 1000, 24, -1) && !CtOneEnd(1010, 1000, .6, 33) && !CtOneEnd(1400, 1000, 0, 33));
    { Game g; g_t.s[1].wait = 120; g.One(); const double t = g.p.last; CHECK(g.Frames(500) && g.now - t >= 120 && g.now - t <= 132.1); g_t.s[1].wait = 330; }  // a quick step: less
    { Game g; g.One(); g.Frames(320); CHECK(g.Press(Y)); CHECK(!g.Frames(3000) && g.p.phase == CTP_FAIL && !g.o.helped); }  // pressed on time and no move came: a mistake, nobody is asked for a press that could not connect
    // step 3 is the Ki Pulse held with X: RB alone may go down, X without it is wrong
    { Game g; g.One(); g.Frames(330); g.Press(Y); g.Frames(20); g.Move(0x61CD); g.Up(Y); CHECK(g.p.step == 2); g.Frames(300); CHECK(!g.Press(X) && g.told == 1); g.Up(X); g.Set(RB1, true); g.Set(RB2, true); g.Look(); CHECK(g.Has(RB1) && g.Has(RB2) && g.told == 1); CHECK(g.Press(X)); }
    { Game g; g.One(); g.Frames(100); g.Set(RB1, true); g.Set(RB2, true); g.Look(); CHECK(!g.Has(RB1) && !g.Has(RB2) && g.told == 1); }  // the Ki Pulse where none belongs
    { Game g; g.p.phase = CTP_RUN; g.p.step = 2; g.p.last = g.now; CtMap m = {}; for (int id : {(int)RB1, (int)RB2}) { m.code[id] = CTB_RB; m.votes[id] = 3; } m.code[X] = CTB_X; m.votes[X] = 3; CHECK(CtOneHand(&g.p, &m, CTB_X, [](uint16_t) { return false; }) == 0 && CtOneHand(&g.p, &m, CTB_X, [](uint16_t c) { return c == CTB_RB; }) == 1 && CtOneHand(&g.p, &m, CTB_RB, [](uint16_t) { return true; }) == 0); }
    // a step that comes by itself is none to stand still for; after the last button nothing is
    g_t.s[1].press.nin = 0;
    { Game g; g.One(); double due; CHECK(CtOneStep(&g.p, &due) == 2 && fabs(due - g.p.last - 830) < .01); g_t.n = 2; CHECK(CtOneStep(&g.p, &due) == -1 && !g.Frames(2000) && g.Press(B)); g_t.n = 3; }
    // the next step's button before this one's move has begun: the game gets it, and it counts
    { const CtTrial was = g_t; memset(&g_t, 0, sizeof g_t); g_t.weapon = 1; Add(X, 0, 8, 0x61CC); Add(Y, 330, 200, 0x61CD); Add(X, 100, 300, 0x61CE);
      Game g; g.One(); g.Frames(330); CHECK(g.Press(Y)); g.Up(Y); g.Frames(100); CHECK(g.Press(X) && !g.told); g.Up(X); g.Frames(90); g.Move(0x61CD); CHECK(g.p.step == 2 && g.p.right && !g.o.helped); CHECK(!g.Frames(200)); g.Move(0x61CE); CHECK(g.p.phase == CTP_DONE && !g.o.helped); g_t = was; }
    { CtOne o = {}; o.heldAt = 1000; CHECK(CtOneLeft(&o, 1000) == 10 && CtOneLeft(&o, 1001) == 10 && CtOneLeft(&o, 10999) == 1 && CtOneLeft(&o, 11000) == 0); }
}
int main() {
    g_t.weapon = 1; Add(X, 0, 8, 0x61CC); Add(Y, 330, 80, 0x61CD); CtStep& s = Add(X, 500, 10, 0x61CE); s.press.nheld = 2; s.press.held[0] = RB1; s.press.held[1] = RB2;
    Run();
    printf("ct_one_test: %d checks, %d failed\n", g_checks, g_fail);
    return g_fail != 0;
}
