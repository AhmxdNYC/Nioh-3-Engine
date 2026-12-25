// ct_one.h - "One by one" (the setting Mode = 1): a trial played step by step; which presses the game gets and when it stands still is worked out in ct_one_calc.h.
// It hooks nothing: while a trial is under way the player's input object has the copy of its method table "Show me" uses (ct_show.h), and the answer to "what is down"
// goes to the game without the presses that are kept back. Before step 1 and after the last one the object is the game's own again. Only buttons that make moves are ever
// kept back; stick, camera and menus are not touched. The object is given back, and time runs, on everything that ends a trial, in a menu and when the setting is changed.
// Needs ct_show.h, ct_freeze.h, ct_back.h and g_play, g_map, g_lock, Failed of combotrials.cpp.
#pragma once
#include "ct_one_calc.h"
static struct {
    volatile LONG want;        // the setting, and it is possible here
    volatile LONG menu;        // a menu of the game is open, and that is known
    volatile LONG quick;       // the mistake was looked at long enough, or was none: no standstill for it, back at once
    volatile LONG64 ranAt;     // real time: game time went on then, or is about to
    CtOne o;                   // under g_lock
    uint64_t gave[4];          // what the game got at its last look
    double gms; uint64_t pl, hp; bool ran, odd;
    struct { int step, wait, delay; double at, from; bool given; } look;  // the last standstill, until it is known what came of it; step 0 = none
    struct { double frame, gms; int end; bool wait; } at;  // for the log: how far the move was when it stood still
    int secs;                  // the mod's thread: shown last
} g_one;

static struct { int found; uint32_t frame, end; } g_oneWin;  // where a move's frame and the end of its window are (ct_sites.h); found: 0 not looked for, 1 yes, -1 no
static void OneFind() {  // the mod's own thread
    if (g_oneWin.found) return;
    static const char* const pat[2] = {kCtFramePat, kCtWindowPat};
    const uint8_t* m[2] = {}; int n[2];
    for (int i = 0; i < 2; ++i) { GrPat p; n[i] = GrParse(pat[i], &p) ? GrScan(&p, &m[i]) : -1; }
    if (n[0] == 1 && n[1] == 1) { g_oneWin.frame = m[0][8]; g_oneWin.end = CtAt(m[1], 9); }
    const bool ok = n[0] == 1 && n[1] == 1 && !(g_oneWin.frame & 3) && g_oneWin.end < AO_ROW;
    if (ok) Log("one by one: a move's frame is at +0x%X, the end of its window at +0x%X of its row", g_oneWin.frame, g_oneWin.end);
    else Log("one by one: the game's own window was not found (%d / %d matches), the recorded time alone counts", n[0], n[1]);
    InterlockedExchange((volatile LONG*)&g_oneWin.found, ok ? 1 : -1);
}
static __attribute__((noinline)) bool OneFrame(uint64_t ctrl, uint32_t act, double* frame, int* end) {
    if (g_oneWin.found <= 0) return false;
    __try {
        const uint8_t* a = *(uint8_t* volatile*)(ctrl + g_offs.act);
        if ((uintptr_t)a < 0x10000 || *(const volatile uint32_t*)a != act) return false;
        const uint8_t* row = *(uint8_t* volatile*)(a + g_offs.row);
        if ((uintptr_t)row < 0x10000) return false;
        *end = *(const volatile int16_t*)(row + g_oneWin.end);
        *frame = *(const volatile float*)(ctrl + g_oneWin.frame);
        return *frame >= 0 && *frame < 10000;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
static double OneEnd(uint64_t ctrl, double now) {  // g_lock held. Until when the game takes the next move, 0 = not known
    g_one.at.frame = -1; g_one.at.end = 0;
    if (!OneFrame(ctrl, g_mv.act, &g_one.at.frame, &g_one.at.end) || g_play.phase != CTP_RUN || !g_play.step) return 0;
    CtMove m; memset(&m, 0, sizeof m); m.act = g_mv.act; m.skill = g_mv.word == AO_ACT_NONE ? 0 : g_mv.word;
    return CtIsStep(&g_play.t->s[g_play.step - 1], &m) ? CtOneEnd(now, g_mv.t0, g_one.at.frame, g_one.at.end) : 0;  // else it is another move's window
}

static bool OneLive(uint64_t obj) {  // else the game gets everything, as if nothing were here
    return g_one.want && (uint64_t)g_csh.obj == obj && !CtShowOn() && (g_ctFz.hold == CTF_ONE || (LONGLONG)GetTickCount64() - g_one.ranAt < CSH_FEED_MS);
}
static bool OneAsk(const uint64_t real[4], const uint64_t went[4], uint64_t held[4], uint64_t pressed[4]) {  // the game's thread. went = went down now. true = it gets something else
    const double now = g_ctGms ? *g_ctGms : 0;
    uint64_t redo[4] = {}, lost = 0;
    AcquireSRWLockExclusive(&g_lock);
    if (g_one.o.state == CTO1_GO) memcpy(redo, g_one.o.redo, sizeof redo);
    if (CtOneFilter(&g_one.o, &g_play, real, now, held)) {
        static int lines;
        if (lines++ < 2000) Log("%.0f one by one: input %d kept from the game at step %d: %s", now, g_one.o.bad.in[0], g_play.step + 1, k_ct_verdict[g_one.o.verdict]);
        g_sound = CTT_FAIL;
        if (g_wake) SetEvent(g_wake);
        InterlockedIncrement(&g_ver);
    }
    ReleaseSRWLockExclusive(&g_lock);
    for (int i = 0; i < 4; ++i) { pressed[i] = held[i] & ~g_one.gave[i]; lost |= pressed[i] & redo[i] & ~went[i]; }
    memcpy(g_one.gave, held, sizeof g_one.gave);
    // The pad is read on while the game stands still. When the press that ended the standstill was read before time ran again, the game finds the button down, but not
    // going down, and only that makes a move.
    if (lost) Log("%.0f one by one: the button was down before time ran again, the game is told that it goes down now", now);
    return lost || memcmp(held, real, 32) != 0;
}
static void OneFail(int verdict, double now) {  // g_lock held
    if (g_play.phase != CTP_RUN) return;
    if (g_one.o.hasBad) { g_play.cur = g_one.o.bad; g_play.hasCur = 1; }
    CtFail(&g_play, verdict, 0, "", now);
    CtOneClear(&g_one.o);
    InterlockedExchange(&g_one.quick, 1);
    Failed(verdict == CTV_HIT ? "hit, or not alive" : "it stood still long enough", now);
    InterlockedIncrement(&g_ver);
}
static void OneCame(double now) {  // g_lock held. For the log: did the right press still connect after the standstill
    const int k = g_one.look.step - 1;
    if (k < 0) return;
    const bool on = g_play.phase == CTP_RUN || g_play.phase == CTP_DONE, done = on && g_play.step > k;
    if (on && !done) { g_one.look.given |= g_one.o.given != 0; return; }
    g_one.look.step = 0;
    const bool miss = g_play.phase == CTP_FAIL || g_play.told;
    Log("%.0f one by one: after the standstill at step %d (recorded %d ms, kept %d ms, stood still at %.0f ms) %s%s%s", now, k + 1, g_one.look.wait, g_one.look.delay, g_one.look.at,
        done ? "the right press CONNECTED" : miss ? g_one.look.given ? "the right press did NOT connect: " : "no right press came: " : "the trial was started over", done || !miss ? "" : k_ct_verdict[g_play.verdict], done || !miss || !g_play.got[0] ? "" : ", another move came");
    if (done) Log("%.0f one by one: that press was %d ms after the step before, its move %.0f ms after time ran again", now, g_play.youMs[k], now - g_one.look.at - g_one.look.from);
}
// The feed: the game's thread, once per frame, before the time of the step is looked at.
static void OneFeed(uint64_t ctrl, double now) {
    if (now != g_one.gms) { g_one.gms = now; g_one.ranAt = (LONG64)GetTickCount64(); }
    if (g_one.at.wait && now != g_one.at.gms) {
        double f; int e; const double was = g_one.at.frame;
        g_one.at.wait = false;
        if (OneFrame(ctrl, g_mv.act, &f, &e)) Log("%.0f one by one: time runs again after %.0f ms of game time, the move is at frame %.1f, it was at %.1f, its window ends at %d", now, now - g_one.at.gms, f, was, e);
    }
    if (CtShowOn()) { g_one.ran = false; g_one.look.step = 0; return; }
    AcquireSRWLockExclusive(&g_lock);
    OneCame(now);
    if (g_one.want && g_play.phase == CTP_RUN && (g_one.menu || g_handMenu)) { g_cheer.now = nullptr; CtPlayAgain(&g_play, now, 1); InterlockedIncrement(&g_ver); }  // as with the mod menu
    CtOneSee(&g_one.o, &g_play);
    const bool run = g_one.want && g_play.phase == CTP_RUN, kept = (g_one.o.block[0] | g_one.o.block[1] | g_one.o.block[2] | g_one.o.block[3]) != 0;
    if (run) g_play.tol.press = 0;  // the right press after a standstill is late by its nature
    ReleaseSRWLockExclusive(&g_lock);
    if (!run) { if (g_csh.obj && (!kept || !g_one.want)) CshOut(); g_one.ran = false; return; }  // a button that was kept back stays so until it is let go
    const uint64_t obj = CshInputOf(ctrl), pl = N3PlayerNow();
    uint64_t st = 0, hp = 0;
    if (obj != (uint64_t)g_csh.obj) {
        Input in;
        CshOut();
        ReadInput(ctrl, &in);
        AcquireSRWLockExclusive(&g_lock);
        memcpy(g_one.o.was, in.held, 32); memcpy(g_one.gave, in.held, 32); memset(g_one.o.block, 0, 32);
        ReleaseSRWLockExclusive(&g_lock);
        g_csh.in = 0;
        if (!in.ok || !CshIn(obj)) {
            CshOut();
            if (!g_one.odd) Log("one by one: the player's input is of another kind, this trial goes on as Full");
            g_one.odd = true;
            return;
        }
    }
    const bool alive = CtBkAlive(pl, &st, &hp), hit = g_one.ran && pl == g_one.pl && (!alive || hp < g_one.hp);
    g_one.ran = true; g_one.pl = pl; g_one.hp = hp;
    AcquireSRWLockExclusive(&g_lock);
    if (hit) OneFail(CTV_HIT, now);
    const double end = OneEnd(ctrl, now);
    const bool hold = !hit && CtOneTime(&g_one.o, &g_play, now, end);
    if (hold) { if (!g_one.o.heldAt) g_one.o.heldAt = GetTickCount64(); g_play.row = 0; InterlockedIncrement(&g_ver);
        double due; const int k = CtOneStep(&g_play, &due);
        g_one.look.step = k + 1; g_one.look.given = false; g_one.look.wait = (int)(due - g_play.last + .5); g_one.look.delay = g_trial.s[k].delay; g_one.look.from = g_play.last; g_one.look.at = now - g_play.last;
        g_one.at.wait = g_one.at.frame >= 0; g_one.at.gms = now;
    }
    const int step = g_one.look.step, verdict = g_one.o.verdict;
    ReleaseSRWLockExclusive(&g_lock);
    if (!hold) return;
    const char* const why = CtFreeze(CT_ONE_MS + 2000);  // here and now: the mod's thread was up to 77 ms late in the game
    Log("%.0f one by one: %s at step %d, recorded %d ms after the step before, kept %d ms by the game, now %.0f ms: %s%s", now, k_ct_verdict[verdict], step, g_one.look.wait, g_one.look.delay, g_one.look.at, why ? "it cannot stand still: " : "the game stands still", why ? why : "");
    if (end) Log("%.0f one by one: the game takes the move until %.0f ms after the step before (frame %d, now %.1f)", now, end - g_one.look.from, g_one.at.end, g_one.at.frame);
    if (why) { AcquireSRWLockExclusive(&g_lock); OneFail(verdict, now); ReleaseSRWLockExclusive(&g_lock); }
    if (g_wake) SetEvent(g_wake);
}
// ---- the mod's own thread
static void OneSet(bool on) {  // a trial begins, or the setting was changed
    if (on && (!CshFind() || !CtStopCounter())) {
        static bool told;
        if (!told) Say("Combo Trials: One by one is not possible on this game version, trials are played as Full");
        told = true; on = false;
    }
    if (on) OneFind();
    InterlockedExchange(&g_one.want, on);
}
static void OneLeave(const char* why) {  // out of the standstill, and the trial starts over where he is
    AcquireSRWLockExclusive(&g_lock);
    CtOneClear(&g_one.o);
    if (g_play.phase == CTP_RUN) { g_cheer.now = nullptr; CtPlayAgain(&g_play, g_ctGms ? *g_ctGms : 0, 1); }
    ReleaseSRWLockExclusive(&g_lock);
    CtThawNow(why);
    InterlockedIncrement(&g_ver);
}
static void OneOff() {  // the feed is gone already
    InterlockedExchange(&g_one.want, 0);
    CshOut();
    AcquireSRWLockExclusive(&g_lock);
    memset(&g_one.o, 0, sizeof g_one.o); g_one.o.step = -1;
    ReleaseSRWLockExclusive(&g_lock);
    g_one.ran = g_one.odd = false; g_one.quick = 0; g_one.look.step = 0; g_one.at.wait = false;
}
static bool OneHolds() {  // true = it stands still for a step: nothing else to do now
    static CtIn hand;
    uint32_t key[8]; uint16_t pad, code = CT_NONE; int lx, ly;
    if (!g_one.want && g_ctFz.hold != CTF_ONE) return false;
    const bool frozen = g_ctFz.hold == CTF_ONE && g_ctFz.held;  // read before the state: that is set first
    Hand(&pad, key, &lx, &ly);
    const bool pressed = CtInStep(&hand, pad, key, 0, &code) != 0;  // also before it stands still: what is down then is no answer
    AcquireSRWLockShared(&g_lock); const bool held = g_one.o.state == CTO1_HELD; const int verdict = g_one.o.verdict, left = CtOneLeft(&g_one.o, GetTickCount64()); ReleaseSRWLockShared(&g_lock);
    if (!held) { if (frozen) CtThawNow("the step is over"); return false; }
    if (!g_one.want) { OneLeave("the mode was changed"); return true; }
    if (g_menu || g_one.menu || g_handMenu) { OneLeave("a menu"); return true; }
    if (!N3PicGameWindow()) { OneLeave("another window is in front"); return true; }
    if (!left) {
        AcquireSRWLockExclusive(&g_lock); OneFail(verdict, g_ctGms ? *g_ctGms : 0); ReleaseSRWLockExclusive(&g_lock);
        return false;  // as after any mistake: Mistake() lets time run and has him put back
    }
    if (left != g_one.secs) { g_one.secs = left; InterlockedIncrement(&g_ver); }
    if (!pressed) return true;
    AcquireSRWLockExclusive(&g_lock);
    const CtMap* const m = &g_map[code & CT_KEY ? 1 : 0];
    const int right = CtOneHand(&g_play, m, code, [&](uint16_t c) { return c & CT_KEY ? (key[(c & 0xFF) >> 5] >> (c & 31) & 1) != 0 : (pad >> c & 1) != 0; });
    if (right) CtOneGo(&g_one.o, &g_play, m, code);
    ReleaseSRWLockExclusive(&g_lock);
    if (!right) return true;
    g_one.ranAt = (LONG64)GetTickCount64();
    CtThawNow(right > 0 ? "the right button" : "a button nobody knows yet: the game says what it is");
    return true;
}
