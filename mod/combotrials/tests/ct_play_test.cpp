// ct_play_test.cpp - playing a trial without a game: right, too early, too late, the wrong move, starting over after a mistake, the words of praise, and what the strip says. The times are
// made up; the moves are real ones of the sword. Built and run by ../build.bat.
#include <windows.h>
#include <string>
#include "../ct_play_calc.h"
#include "../ct_cheer_calc.h"
#include "../ct_look_calc.h"
#include "../ct_sound_calc.h"
#include "../ct_back_calc.h"
static int g_fail, g_checks;
#define CHECK(c) do { ++g_checks; if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); ++g_fail; } } while (0)

enum { NOTHING = -1, LIGHT = 0, HEAVY = 1, PULSE = 23 };  // the game's own input numbers
static CtTrial g_t;
static CtStep& Add(int in, int wait, int delay, uint32_t act, const char* name, uint32_t skill = 0) {
    CtStep& s = g_t.s[g_t.n++];
    s = CtStep(); s.wait = wait; s.delay = delay; s.act = act; s.skill = skill; s.weapon = 1; s.stance = CT_ST_MID; snprintf(s.name, sizeof s.name, "%s", name);
    if (in != NOTHING) { s.press.nin = 1; s.press.in[0] = (uint8_t)in; }
    return s;
}
static void MakeTrial() {  // light; light 330 ms later, kept by the game for 80 ms; heavy, held into a skill; ki pulse
    memset(&g_t, 0, sizeof g_t); g_t.weapon = 1; snprintf(g_t.title, sizeof g_t.title, "Sword trial 1");
    Add(LIGHT, 0, 30, 0x61CC, "Mid Quick 1"); Add(LIGHT, 330, 80, 0x61CD, "Mid Quick 2");
    CtStep& s = Add(HEAVY, 800, 10, 0x629D, "Tiger Sprint", 0xF647); s.also[0] = 0x624D; s.nalso = 1;
    Add(PULSE, 600, 20, 0x61B0, "Ki Pulse (Mid)");
}
struct Game {
    CtPlay p; double now = 5000; double pos = 0;
    Game(int strict = CT_NORMAL) { CtPlayStart(&p, &g_t, strict, now); }
    void Run(double ms) { for (double e = now + ms; now < e;) { now = now + 16 < e ? now + 16 : e; CtPlayTime(&p, now); } }
    void Press(int in, int dir = 0) { CtPress q = {}; q.nin = 1; q.in[0] = (uint8_t)in; q.dir = dir; q.t = now; CtPlayPress(&p, &q); }
    int Move(uint32_t act, const char* name, uint32_t skill = 0, int kind = AO_L_BASIC) { CtMove m = {}; m.act = act; m.skill = skill; m.row = (int)act; m.weapon = 1; m.stance = CT_ST_MID; m.kind = kind; m.name = name; m.t0 = now; return CtPlayMove(&p, &m); }
    void Do(int in, double wait, double delay, uint32_t act, const char* name, uint32_t skill = 0) { Run(wait); Press(in); Run(delay); Move(act, name, skill); }
    void One() { Do(LIGHT, 100, 30, 0x61CC, "Mid Quick 1"); }
    void Two() { One(); Do(LIGHT, 300, 80, 0x61CD, "Mid Quick 2"); }
    void Three() { Two(); Do(HEAVY, 720, 10, 0x624D, "Mid Strong 1"); Move(0x629D, "Tiger Sprint", 0xF647); }
    bool Failed(int step, int verdict) { if (p.phase == CTP_FAIL && p.step == step && p.verdict == verdict) return true; printf("  phase %d step %d %s %d ms\n", p.phase, p.step, k_ct_verdict[p.verdict], p.ms); return false; }
    CtView View(int weapon = 1, const char* cheer = nullptr) { static CtMap m; CtView v; CtViewPlay(&v, &p, &m, weapon, cheer, pos); return v; }
};
static void Right() {
    for (int strict : {CT_EASY, CT_NORMAL, CT_STRICT}) {
        Game g(strict);
        CHECK(g.p.phase == CTP_READY); g.Run(60000); CHECK(g.p.phase == CTP_READY);          // no hurry before the first move
        g.One(); CHECK(g.p.phase == CTP_RUN && g.p.step == 1);
        CHECK(!g.Move(0x6224, "Idle (Mid)"));                                               // standing is no mistake
        g.Do(LIGHT, 300, 80, 0x61CD, "Mid Quick 2"); CHECK(g.p.step == 2);
        g.Do(HEAVY, 720, 10, 0x624D, "Mid Strong 1"); CHECK(g.p.step == 3);                 // the first action of the held attack is enough
        CHECK(!g.Move(0x629D, "Tiger Sprint", 0xF647) && g.p.phase == CTP_RUN);             // and its later one no mistake
        g.Do(PULSE, 590, 20, 0x61B0, "Ki Pulse (Mid)"); CHECK(g.p.phase == CTP_DONE && g.p.done == 1 && !g.p.tries);
        CHECK(!strcmp(g.View().big, "Done!") && g.View().r[3].mark == CTM_DONE);
        g.Run(CT_DONE_MS + 50); CHECK(g.p.phase == CTP_READY && g.p.step == 0);  // again from the start
        g.One(); CHECK(g.p.phase == CTP_RUN && g.p.step == 1);
    }
    { Game g; g.One(); g.Do(LIGHT, 60, 50, 0x61CC, "Mid Quick 1"); CHECK(g.p.phase == CTP_RUN && g.p.step == 1);  // hammered: still the first one
      g.Do(LIGHT, 200, 80, 0x61CD, "Mid Quick 2"); CHECK(g.p.step == 2); }
    { Game g; g.One(); g.Do(LIGHT, 100, 280, 0x61CD, "Mid Quick 2"); CHECK(g.p.step == 2 && g.p.phase == CTP_RUN); }  // pressed early, the game kept it and made the right move: right
}
static void Buffered() {  // the next step's button before this one's move has begun, as a fast combo is recorded
    for (int strict : {CT_EASY, CT_NORMAL, CT_STRICT}) {
        memset(&g_t, 0, sizeof g_t); g_t.weapon = 1; Add(LIGHT, 0, 30, 0x61CC, "Mid Quick 1"); Add(LIGHT, 330, 270, 0x61CD, "Mid Quick 2"); Add(HEAVY, 190, 380, 0x61D0, "Mid Strong 1");
        { Game g(strict); g.One(); g.Run(300); g.Press(LIGHT); g.Run(190); g.Press(HEAVY); CHECK(g.p.phase == CTP_RUN && g.p.step == 1 && g.p.hasNx); g.Run(80); g.Move(0x61CD, "Mid Quick 2");
          CHECK(g.p.phase == CTP_RUN && g.p.step == 2 && g.p.right && !g.p.hasNx && g.p.youMs[1] == 330); g.Run(300); g.Move(0x61D0, "Mid Strong 1"); CHECK(g.p.phase == CTP_DONE && g.p.done == 1 && !g.p.tries && g.p.youMs[2] == 190); }
        { Game g(strict); g.One(); g.Run(330); g.Press(HEAVY); CHECK(g.Failed(1, CTV_WRONG)); }                 // heavy instead of light is still wrong
        { Game g(strict); g.One(); g.Run(300); g.Press(LIGHT); g.Run(190); g.Press(HEAVY); g.Run(2000); CHECK(g.p.phase == CTP_FAIL && g.p.step == 1 && !g.p.done); CtPlayAgain(&g.p, g.now, 1); CHECK(!g.p.hasNx && g.p.phase == CTP_READY); }  // light made nothing
        memset(&g_t, 0, sizeof g_t); g_t.weapon = 1; Add(LIGHT, 0, 30, 0x61CC, "Mid Quick 1"); Add(HEAVY, 60, 400, 0x61D0, "Mid Strong 1");
        { Game g(strict); g.Press(LIGHT); g.Run(16); g.Press(HEAVY); g.Run(16); g.Move(0x61CC, "Mid Quick 1"); CHECK(g.p.phase == CTP_RUN && g.p.step == 1 && g.p.right); g.Run(400); g.Move(0x61D0, "Mid Strong 1"); CHECK(g.p.phase == CTP_DONE); }  // the first two at once
    }
    { memset(&g_t, 0, sizeof g_t); g_t.weapon = 1; Add(LIGHT, 0, 30, 0x61CC, "Mid Quick 1"); Add(LIGHT, 330, 270, 0x61CD, "Mid Quick 2"); Add(HEAVY, 900, 20, 0x61D0, "Mid Strong 1");
      Game g; g.One(); g.Run(300); g.Press(LIGHT); g.Run(100); g.Press(HEAVY); CHECK(g.Failed(1, CTV_WRONG)); }                 // much too soon for the next step
    MakeTrial();
}
static void Early() {
    { Game g; g.Two(); g.Run(400); g.Press(HEAVY); CHECK(g.Failed(2, CTV_EARLY) && g.p.ms == 320 && g.p.tries == 1);  // much too soon: said at the press
      const CtView v = g.View(); CHECK(!strcmp(v.big, "Too early") && !strcmp(v.ms, "320 ms") && v.bad && v.r[2].mark == CTM_FAIL && v.r[1].mark == CTM_DONE && v.r[3].mark == CTM_NONE);
      CHECK(!strcmp(v.sub, "2 / 4") && v.r[2].has == 1 && v.r[2].youMs == 480 && v.r[2].ms == 800 && v.r[1].youMs == 330 && v.r[0].youMs == CTN_DASH && v.r[0].ms == CTN_DASH && !v.r[3].has); }  // the trial's time and the player's, both from the press before
    { Game g; g.Two(); g.Run(100); g.Press(LIGHT); CHECK(g.p.phase == CTP_RUN && g.View().r[2].has == 2 && g.View().r[2].youMs == CTN_NOTHING);  // the last button hammered: shown, no mistake
      g.Run(200); g.Press(LIGHT); CHECK(g.Failed(2, CTV_WRONG)); }                       // the wrong button: at the press
    { Game g; g.Two(); g.Run(470); g.Press(HEAVY); CHECK(g.p.phase == CTP_RUN); g.Run(370); CHECK(g.p.phase == CTP_RUN);  // a little early, and the game threw the press away: said as soon as its move is due
      g.Run(30); CHECK(g.Failed(2, CTV_EARLY) && g.p.ms == 250); }
    { Game g(CT_STRICT); g.One(); g.Do(LIGHT, 100, 280, 0x61CD, "Mid Quick 2"); CHECK(g.Failed(1, CTV_EARLY) && g.p.ms == 200); }  // Strict looks at the press itself
}
static void Late() {
    { Game g; g.One(); g.Run(800); CHECK(g.p.phase == CTP_RUN); g.Run(200); CHECK(g.Failed(1, CTV_LATE)); CHECK(!strcmp(g.View().big, "Too late")); }  // nothing at all
    { Game g; g.One(); g.Do(LIGHT, 700, 30, 0x61CC, "Mid Quick 1"); CHECK(g.Failed(1, CTV_LATE) && g.p.ms == 400); }   // the combo had started over
    { Game g; g.One(); g.Do(LIGHT, 700, 30, 0x61CD, "Mid Quick 2"); CHECK(g.p.step == 2); }                            // late, but the game still made it
    { Game g(CT_EASY); g.One(); g.Run(1400); CHECK(g.p.phase == CTP_RUN); g.Run(200); CHECK(g.Failed(1, CTV_LATE)); }
    { Game g(CT_STRICT); g.One(); g.Run(480); g.Press(LIGHT); CHECK(g.Failed(1, CTV_LATE)); }
}
static void Wrong() {
    { Game g; g.One(); g.Do(HEAVY, 300, 30, 0x61D0, "Mid Strong 1"); CHECK(g.Failed(1, CTV_WRONG)); const CtView v = g.View(); CHECK(!strcmp(v.big, "Wrong move") && !v.ms[0] && v.r[1].has == 1); }
    { Game g; g.Two(); g.Do(HEAVY, 720, 30, 0x61D0, "Mid Strong 2"); CHECK(g.Failed(2, CTV_WRONG)); }                   // the right button at the right time
    // the stick only matters when the move was wrong
    g_t.s[2].press.dir = CT_DIR_FWD;
    { Game g; g.Two(); g.Run(720); g.Press(HEAVY, CT_DIR_BACK); g.Run(10); g.Move(0x629D, "Tiger Sprint", 0xF647); CHECK(g.p.step == 3 && g.p.phase == CTP_RUN); }
    { Game g; g.Two(); g.Run(720); g.Press(HEAVY, CT_DIR_BACK); g.Run(10); g.Move(0x61D0, "Mid Strong 2"); CHECK(g.Failed(2, CTV_WRONG) && g.p.dir == CT_DIR_FWD && g.View().r[2].k.dir == CT_DIR_FWD && g.View().r[2].you.dir == CT_DIR_BACK); }
    { Game g; g.Two(); g.Run(720); g.Press(HEAVY, CT_DIR_FWD); g.Run(10); g.Move(0x61D0, "Mid Strong 2"); CHECK(g.Failed(2, CTV_WRONG) && !g.p.dir); }
    g_t.s[2].press.dir = 0;
    // being hit makes a move without a button: no mistake by itself
    { Game g; g.One(); g.Run(100); CHECK(!g.Move(0x2721, "2721", 0, AO_L_UNKNOWN) && g.p.phase == CTP_RUN); }
    // a move before the first one does nothing
    { Game g; g.Do(HEAVY, 100, 30, 0x61D0, "Mid Strong 1"); CHECK(g.p.phase == CTP_READY && !g.p.tries); }
}
static void Again() {  // after a mistake: always from step 1
    for (int seen : {0, 1}) for (int bad = 1; bad < 4; ++bad) {
        Game g; g.One(); if (bad > 1) g.Do(LIGHT, 300, 80, 0x61CD, "Mid Quick 2"); if (bad > 2) g.Do(HEAVY, 720, 10, 0x624D, "Mid Strong 1");
        g.Run(1500); CHECK(g.Failed(bad, CTV_LATE)); g.Press(HEAVY); CHECK(!g.Move(0x61CC, "Mid Quick 1"));  // standing still: nothing counts
        CtPlayAgain(&g.p, g.now, seen); CHECK(g.p.phase == CTP_READY && g.p.step == 0 && !g.p.hasP);
        CtView v = g.View();
        CHECK(!strcmp(v.big, "Too late") && v.bad && !strcmp(v.sub, "0 / 4") && v.r[bad].mark == CTM_FAIL && v.r[0].mark == CTM_NOW);  // it still says what went wrong
        for (int i = 1; i < v.n; ++i) CHECK(i == bad || v.r[i].mark == CTM_NONE);           // and all ticks are gone
        g.Run(seen ? 20 : CT_RED_MS + 20); v = g.View(); CHECK(v.r[bad].mark == CTM_NONE && v.r[0].mark == CTM_NOW && !strcmp(v.big, "Too late"));  // the row is normal, the words stay a little
        Game h = g; h.Do(HEAVY, 900, 10, 0x624D, "Mid Strong 1"); CHECK(h.p.phase == CTP_READY && h.p.tries == 1);  // not on from the step that went wrong
        h = g; h.One(); CHECK(h.p.phase == CTP_RUN && h.p.step == 1 && !h.View().big[0]);   // step 1 at once
        g.Run(CT_TELL_MS); CHECK(!g.View().big[0] && !strcmp(g.View().sub, "0 / 4, start in Mid") && g.p.phase == CTP_READY);
    }
    // what the failed try still does is no first step and no new mistake
    { Game g; g.One(); g.Do(LIGHT, 700, 30, 0x61CC, "Mid Quick 1"); CHECK(g.Failed(1, CTV_LATE)); CtPlayAgain(&g.p, g.now, 1); g.Run(100);
      CHECK(!g.Move(0x61CC, "Mid Quick 1") && g.p.phase == CTP_READY && !g.p.other); g.Run(3000); CHECK(g.p.phase == CTP_READY && g.p.tries == 1); g.One(); CHECK(g.p.step == 1); }
    { Game g; g.Two(); g.Run(300); g.Press(HEAVY); CHECK(g.Failed(2, CTV_EARLY)); CtPlayAgain(&g.p, g.now, 1); g.Run(20); CHECK(!g.Move(0x61CC, "Mid Quick 1") && g.p.phase == CTP_READY); }  // kept by the game over the reset
    // finished: the next round counts at once (real: three starts within 2 seconds did not)
    for (int wait : {20, 800, 2400, 5000}) {
        Game g; g.Three(); g.Do(PULSE, 590, 20, 0x61B0, "Ki Pulse (Mid)"); CHECK(g.p.phase == CTP_DONE && g.p.row == 1);
        g.Do(LIGHT, wait, 10, 0x61CC, "Mid Quick 1"); CHECK(g.p.phase == CTP_RUN && g.p.step == 1);
        g.Do(LIGHT, 300, 80, 0x61CD, "Mid Quick 2"); g.Do(HEAVY, 720, 10, 0x624D, "Mid Strong 1"); g.Do(PULSE, 590, 20, 0x61B0, "Ki Pulse (Mid)"); CHECK(g.p.phase == CTP_DONE && g.p.row == 2 && !strcmp(g.View().sub, "4 / 4, 2 in a row"));
        g.One(); g.Run(2000); CHECK(g.p.phase == CTP_FAIL && !g.p.row);
    }
    // what the strip says before the first step
    { Game f; CHECK(!strcmp(f.View().sub, "0 / 4, start in Mid") && f.View().r[0].mark == CTM_NOW && !strcmp(f.View().head, "Sword trial 1") && !strcmp(f.View(5).sub, "Take your weapon: Sword")); }
    { Game f; f.Run(100); f.Press(LIGHT); CtMove m = {}; m.act = 0x61C0; m.weapon = 1; m.stance = CT_ST_HIGH; m.kind = AO_L_BASIC; m.name = "High Quick 1"; m.t0 = f.now; CHECK(CtPlayMove(&f.p, &m) && f.p.phase == CTP_READY && !strcmp(f.View().sub, "You are in High. Start in Mid"));
      f.Do(HEAVY, 900, 10, 0x61D0, "Mid Strong 1"); CHECK(!strcmp(f.View().sub, "Start with step 1: Mid Quick 1")); f.One(); CHECK(f.p.step == 1 && !strcmp(f.View().sub, "1 / 4")); }
}
static void Pulse() {  // real: RB makes inputs 3 and 23, Left Shift only 23, and both are the Ki Pulse. 984 ms too early came nothing at all
    MakeTrial(); g_t.s[3].wait = 1414;
    Game g; g.Three(); g.Run(420); CtPress q = {}; q.nin = 2; q.in[0] = 3; q.in[1] = 23; q.t = g.now; CtPlayPress(&g.p, &q);
    CHECK(g.Failed(3, CTV_EARLY) && g.p.ms == 984);
    MakeTrial();
}
static void Cheer() {
    int all = 0;
    for (int a = 0; a < CTC_N; ++a) {
        const int n = k_ct_cheer[a].n; all += n; CHECK(n > 20 && n <= CT_CHEER_MAX);
        for (int i = 0; i < n; ++i) for (int b = a; b < CTC_N; ++b) for (int j = b == a ? i + 1 : 0; j < k_ct_cheer[b].n; ++j) if (!_stricmp(k_ct_cheer[a].w[i], k_ct_cheer[b].w[j])) { printf("twice: %s\n", k_ct_cheer[a].w[i]); CHECK(!"twice in the lists"); }
        for (int i = 0; i < n; ++i) CHECK(strlen(k_ct_cheer[a].w[i]) + 1 < sizeof(CtView().big));
        for (uint32_t seed : {1u, 77u, 0xDEADBEEFu}) {  // none twice before all were used, and never the same one twice in a row
            CtCheer c; CtCheerInit(&c, seed); const char* last = nullptr;
            for (int round = 0; round < 30; ++round) { std::string seen; for (int i = 0; i < n; ++i) { const char* w = CtCheerPick(&c, a); CHECK(w != last && seen.find(std::string("|") + w + "|") == seen.npos); seen += std::string("|") + w + "|"; last = w; } }
        }
    }
    CHECK(all >= 100);
    CtCheer c; CtCheerInit(&c, 5); Game g; auto say = [&] { CtCheerStep(&c, &g.p, g.now); return c.now; };
    g.One(); const char* a = say(); CHECK(a && c.kind == CTC_GOOD && g.View(1, a).big == std::string(a) + "!" && !g.View(1, a).bad && !g.View(1, a).gold && g.View(1, a).r[0].mark == CTM_DONE && g.View(1, a).r[1].mark == CTM_NOW);
    g.Do(LIGHT, 300, 80, 0x61CD, "Mid Quick 2"); const char* b = say(); CHECK(b && b != a && c.kind == CTC_GOOD);  // a new hit takes the place of the old word
    CHECK(!CtCheerTime(&c, &g.p, g.now + CT_CHEER_MS - 1) && c.now); { CtCheer d = c; CHECK(CtCheerTime(&d, &g.p, g.now + CT_CHEER_MS + 1) && !d.now); }
    g.Do(HEAVY, 720, 10, 0x624D, "Mid Strong 1"); say(); CHECK(c.kind == CTC_GREAT);                            // later in the trial
    { Game h = g; CtCheer d = c; h.Run(1300); CHECK(h.p.phase == CTP_FAIL && CtCheerTime(&d, &h.p, h.now - 1000) && !d.now); }  // a mistake ends it at once
    g.Do(PULSE, 590, 20, 0x61B0, "Ki Pulse (Mid)"); const char* e = say(); CHECK(c.kind == CTC_FINISH && g.View(1, e).gold && g.View(1, e).big == std::string(e) + "!");
    g.One(); say(); CHECK(c.kind == CTC_GOOD); g.p.row = 2; say(); CHECK(c.kind == CTC_GREAT);                   // after clears in a row
}
static void ByItself() {  // a step that came without a button when it was recorded
    MakeTrial(); g_t.s[2].press = CtPress();
    { Game g; g.Two(); g.Run(820); g.Move(0x629D, "Tiger Sprint", 0xF647); CHECK(g.p.step == 3); }
    { Game g; g.Two(); g.Do(PULSE, 1400, 20, 0x61B0, "Ki Pulse (Mid)"); CHECK(g.p.phase == CTP_DONE); }                // did not come: nobody's mistake
    { Game g; g.Two(); g.Run(10000); CHECK(g.Failed(3, CTV_LATE)); }
    MakeTrial();
}
static void Anything() {  // any presses and moves in any order: always a phase and a step that exist
    unsigned r = 7; int done = 0, bad = 0;
    auto rnd = [&](int n) { r = r * 1103515245u + 12345u; return (int)((r >> 16) % (unsigned)n); };
    static const struct { uint32_t act; const char* n; uint32_t sk; } mv[] = {{0x61CC, "Mid Quick 1", 0}, {0x61CD, "Mid Quick 2", 0}, {0x629D, "Tiger Sprint", 0xF647}, {0x61B0, "Ki Pulse (Mid)", 0}, {0x61D0, "Mid Strong 1", 0}, {0x6224, "Idle", 0}, {0x7001, "Dodge", 0}};
    for (int strict = 0; strict < 3; ++strict) {
        Game g(strict);
        for (int i = 0; i < 60000; ++i) {
            g.Run(rnd(300)); if (rnd(2)) { static const int in[] = {0, 1, 23, 4, 9}; g.Press(in[rnd(5)]); } const auto& m = mv[rnd(7)]; if (rnd(3)) g.Move(m.act, m.n, m.sk);
            CHECK(g.p.phase >= CTP_READY && g.p.phase <= CTP_DONE && g.p.step >= 0 && g.p.step <= g_t.n && (g.p.step < g_t.n || g.p.phase == CTP_DONE) && g.p.ms >= 0);
            if (g.p.phase == CTP_FAIL) { ++bad; g.View(); CtPlayAgain(&g.p, g.now, rnd(2)); } else if (g.p.phase == CTP_DONE) ++done;
        }
    }
    CHECK(bad > 1000 && done > 0);
}
static void Scroll() {
    for (int n : {3, 8, 30}) {  // where the list stands for each step: the start, then the step in the middle, then the end
        for (int st = 0; st <= n; ++st) { const int at = CtScrollTo(st, n, CT_ROWS); CHECK(at >= 0 && at <= (n > CT_ROWS ? n - CT_ROWS : 0) && (st >= n || (st >= at && st < at + CT_ROWS))); if (st > 4 && st < n - 4) CHECK(st - at == CT_ROWS / 2); }
        CHECK(CtScrollTo(0, n, CT_ROWS) == 0 && CtScrollTo(n, n, CT_ROWS) == (n > CT_ROWS ? n - CT_ROWS : 0));
    }
    for (double dt : {4., 16.7, 40.}) {  // the same way at any frame rate
        CtScroll s = {}; CtScrollStep(&s, 0, 0); double t = 0, last = 0, half = -1;
        CtScrollStep(&s, 1, t); while (s.pos != 1) { t += dt; CHECK(CtScrollStep(&s, 1, t) && s.pos >= last && s.pos <= 1); last = s.pos; if (half < 0 && s.pos > .5) half = t; }
        CHECK(t < CT_GLIDE_MS + dt + 1 && half < CT_GLIDE_MS * .3 + dt && !CtScrollStep(&s, 1, t + 5));
        for (int i = 2; i <= 22; ++i) { CtScrollStep(&s, i, t); CHECK(s.pos >= i - 1 && s.pos <= i); t += dt; CtScrollStep(&s, i, t); }  // a step every frame: never more than one row behind
        t += 500; CtScrollStep(&s, 22, t); CHECK(s.pos == 22);
        CtScrollStep(&s, 0, t); const double t0 = t; last = 22; while (s.pos != 0) { t += dt; CHECK(CtScrollStep(&s, 0, t) && s.pos <= last && s.pos >= 0); last = s.pos; } CHECK(t - t0 >= CT_BACK_MS && t - t0 < CT_BACK_MS + dt + 1);
    }
    // a long trial: the rows shown are the right ones, half a row off, too
    memset(&g_t, 0, sizeof g_t); g_t.weapon = 1; for (int i = 0; i < 30; ++i) { char n[8]; snprintf(n, sizeof n, "%d", i); Add(i & 1, 300, 10, 0x6100 + i, n); }
    Game g; g.pos = 11.5; CtView v = g.View(); CHECK(v.n == CT_ROWS && v.first == 11 && v.off == .5); for (int i = 0; i <= CT_ROWS; ++i) CHECK(atoi(v.r[i].name) == 11 + i);
    g.pos = 99; v = g.View(); CHECK(v.first == 22 && !v.off && !strcmp(v.r[7].name, "29") && !v.r[8].name[0]);
    for (int i = 0; i < 30; ++i) { g.Do(i & 1, 290, 10, 0x6100 + i, "x"); CHECK(g.p.step == i + 1); } CHECK(g.p.phase == CTP_DONE);
    MakeTrial();
}
static void Sounds() {
    static int16_t a[CT_SND_MAX], b[CT_SND_MAX];
    auto peak = [](const int16_t* p, int n) { int m = 0; for (int i = 0; i < n; ++i) m = abs(p[i]) > m ? abs(p[i]) : m; return m; };
    auto pitch = [](const int16_t* p, int n) { int z = 0; for (int i = 1; i < n; ++i) z += p[i - 1] < 0 && p[i] >= 0; return z * (double)CT_SND_HZ / n; };
    for (int kind = CTT_STEP; kind <= CTT_CLEAR; ++kind) for (int v : {5, 35, 100}) {
        const int n = CtSound(kind, 3, 6, v, a); CHECK(n > 0 && n <= CT_SND_MAX && n < CT_SND_HZ); const int m = peak(a, n);
        CHECK(m > 0 && m < 32000 && m <= 32000 * v / 100);                 // never cut off at the top
        CHECK(abs(a[0]) < 40 && abs(a[n - 1]) < 200);                     // no click at either end
        for (int i = 1; i < n; ++i) CHECK(abs(a[i] - a[i - 1]) < 9000);
    }
    double last = 0;
    for (int st = 1; st <= 8; ++st) { const int n = CtSound(CTT_STEP, st, 8, 60, a); const double p = pitch(a, n); CHECK(p > last && p > 480 && p < 1500); last = p; }  // rising
    CHECK(pitch(a, CtSound(CTT_FAIL, 1, 8, 60, a)) < 260);
    for (int st = 1; st <= 64; ++st) CHECK(CtSound(CTT_STEP, st, 64, 60, b) > 0);
    CHECK(CtSound(CTT_STEP, 1, 1, 60, b) > 0 && CtSound(CTT_NONE, 1, 1, 60, b) == 0);
}
// ---- back to the start (ct_back_calc.h)
static void Back() {
    CtFloor f = {}; CtPose p = {100, 50, 200, 90}, h;
    CHECK(!CtFloorHome(&f, &p, 0, &h));
    double t = 1000;
    for (int i = 0; i < 20; ++i, t += 16) CtFloorStep(&f, &p, t);  // he stands
    CHECK(CtFloorHome(&f, &p, t, &h) && h.x == 100 && h.y == 50 && h.yaw == 90);
    p.yaw = 30; CHECK(CtFloorHome(&f, &p, t, &h) && h.yaw == 30);
    for (double g : {981.0, 2500.0}) {  // a jump: no place in the air is firm ground, at any point of it
        CtPose q = p; const double v = 700, t0 = t; CtFloor j = f;
        for (; t < t0 + 2 * v / g * 1000; t += 16) { const double s = (t - t0) / 1000; q.y = (float)(50 + v * s - g * s * s / 2); CtFloorStep(&j, &q, t); CHECK(j.at.y < 57); }
        CHECK(CtFloorHome(&j, &p, t0 + 300, &h) && h.y < 57);     // the first move is a jump attack: from where he jumped
        q.x += 900; CHECK(!CtFloorHome(&j, &q, t0 + 300, &h));    // too far from it
        CHECK(!CtFloorHome(&j, &p, j.atT + 1600, &h));            // too long ago
    }
    { CtFloor j = {}; CtPose q = p; for (int i = 0; i < 300; ++i, t += 16) { q.y -= 3; CtFloorStep(&j, &q, t); } CHECK(!j.ok); }  // falling, or down a stairway: not proven
    { CtFloor j = {}; CtPose q = p; for (int i = 0; i < 300; ++i, t += 16) { q.x += 5; q.y += 0.1f; CtFloorStep(&j, &q, t); } CHECK(j.ok && CtFloorHome(&j, &q, t, &h) && fabsf(h.x - q.x) < 30); }  // walking on nearly flat ground
    { CtPose q = p; q.x = NAN; CHECK(!CtFloorHome(&f, &q, t, &h)); CtFloorStep(&f, &q, t); CHECK(!f.have); }
    CtPose a = {0, 0, 0, 0}, b = {1000, 100, 1000, 0};
    CHECK(CtBackFits(&a, &b) == CTB_OK); b.x = 1999; CHECK(CtBackFits(&a, &b) == CTB_FAR); b.x = 0; b.y = -301; CHECK(CtBackFits(&a, &b) == CTB_HIGH); b.y = NAN; CHECK(CtBackFits(&a, &b) == CTB_NOHOME);
}
int main() {
    MakeTrial();
    Right(); Buffered(); Early(); Late(); Wrong(); Again(); Pulse(); Cheer(); Scroll(); Sounds(); Back(); ByItself(); Anything();
    printf("ct_play_test: %d checks, %d failed\n", g_checks, g_fail);
    return g_fail != 0;
}
