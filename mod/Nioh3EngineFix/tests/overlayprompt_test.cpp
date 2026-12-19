// overlayprompt_test.cpp - offline proof for the first-launch "keep the top-right shortcuts?" decision logic (overlayprompt_calc.h).
#include <cstdio>
#include <cstring>

#include "../src/overlayprompt_calc.h"

static int g_fail = 0;
#define CHECK(c)                                                    \
    do {                                                            \
        if (!(c)) { ++g_fail; printf("FAIL line %d: %s\n", __LINE__, #c); } \
    } while (0)

using namespace overlayprompt;

static Inputs Fresh() {  // not asked yet, reminder always on, idle title screen
    Inputs in;
    in.shown = false;
    in.pauseHint = 2;
    in.titleIdle = true;
    return in;
}
static Press P(const char* k) {
    Press p;
    p.left = !strcmp(k, "left"); p.right = !strcmp(k, "right"); p.up = !strcmp(k, "up"); p.down = !strcmp(k, "down");
    p.ok = !strcmp(k, "ok"); p.back = !strcmp(k, "back");
    return p;
}
// runs ticks every 16 ms from t until the popup shows (or limit); returns the time it showed (0 = never)
static uint64_t ShowAt(State& s, const Inputs& in, uint64_t t, uint64_t limit = 10000) {
    for (uint64_t e = t + limit; t < e; t += 16) {
        Step(s, in, Press{}, t);
        if (s.phase == Phase::Showing) return t;
    }
    return 0;
}

int main() {
    // visibility rule = DrawImpl's reminder rule
    CHECK(HintVisible(2, false) && HintVisible(1, true) && !HintVisible(1, false) && !HintVisible(0, true));
    // safe moments: idle title or stopped game time; never while loading or busy; a time-running game menu is not safe
    {
        Inputs in = Fresh();
        CHECK(SafeMoment(in));
        in.titleIdle = false; CHECK(!SafeMoment(in));
        in.timeStopped = true; CHECK(SafeMoment(in));
        in.loading = true; CHECK(!SafeMoment(in));
        in.loading = false; in.busy = true; CHECK(!SafeMoment(in));
        Inputs menuRunning = Fresh(); menuRunning.titleIdle = false; menuRunning.hintPaused = true;  // inventory / shrine: time runs
        CHECK(!Eligible(menuRunning));
    }
    // settles kSettleMs before showing, starts on Keep
    {
        State s;
        const uint64_t at = ShowAt(s, Fresh(), 1000);
        CHECK(at >= 1000 + kSettleMs && at < 1000 + kSettleMs + 32);
        CHECK(s.sel == 0 && s.shows == 1 && s.shownAt == at);
    }
    // a short safe stretch (a transition) never shows it; the stretch restarts
    {
        State s; Inputs in = Fresh(); uint64_t t = 100;
        for (; t < 100 + kSettleMs - 100; t += 16) Step(s, in, Press{}, t);
        Inputs off = in; off.titleIdle = false; Step(s, off, Press{}, t);
        CHECK(s.phase == Phase::Pending && s.safeSince == 0);
        const uint64_t at = ShowAt(s, in, t + 16);
        CHECK(at >= t + 16 + kSettleMs);
    }
    // already answered, or the player turned the reminder off: never shown, done
    {
        State s; Inputs in = Fresh(); in.shown = true;
        CHECK(ShowAt(s, in, 0, 5000) == 0 && s.phase == Phase::Done);
        State s2; Inputs off = Fresh(); off.pauseHint = 0;
        CHECK(ShowAt(s2, off, 0, 5000) == 0 && s2.phase == Phase::Done);
        // turned on again later in the session: still not asked
        CHECK(ShowAt(s2, Fresh(), 6000, 5000) == 0);
    }
    // PauseHint 1 (game menus only): only when its own menu signal shows it
    {
        State s; Inputs in = Fresh(); in.pauseHint = 1;
        CHECK(ShowAt(s, in, 0, 4000) == 0 && s.phase == Phase::Pending);
        in.hintPaused = true;
        CHECK(ShowAt(s, in, 5000) != 0);
    }
    // A on Keep; Right + A = Hide; B / Esc = Keep; Up/Down flip; grace ignores early presses
    {
        State s; const uint64_t at = ShowAt(s, Fresh(), 0);
        CHECK(Step(s, Fresh(), P("ok"), at + 10) == Answer::None && s.phase == Phase::Showing);  // in the grace window
        CHECK(Step(s, Fresh(), P("ok"), at + kGraceMs) == Answer::Keep && s.phase == Phase::Done);
        CHECK(Step(s, Fresh(), P("ok"), at + kGraceMs + 20) == Answer::None);  // done: nothing more
    }
    {
        State s; const uint64_t at = ShowAt(s, Fresh(), 0), t = at + kGraceMs;
        CHECK(Step(s, Fresh(), P("right"), t) == Answer::None && s.sel == 1);
        CHECK(Step(s, Fresh(), P("left"), t + 16) == Answer::None && s.sel == 0);
        CHECK(Step(s, Fresh(), P("down"), t + 32) == Answer::None && s.sel == 1);
        CHECK(Step(s, Fresh(), P("ok"), t + 48) == Answer::Hide && s.phase == Phase::Done);
    }
    {
        State s; const uint64_t at = ShowAt(s, Fresh(), 0), t = at + kGraceMs;
        Step(s, Fresh(), P("right"), t);
        CHECK(Step(s, Fresh(), P("back"), t + 16) == Answer::Keep);  // B is always Keep, even with Hide selected
    }
    {   // Back wins a mixed frame
        State s; const uint64_t at = ShowAt(s, Fresh(), 0);
        Step(s, Fresh(), P("right"), at + kGraceMs);
        Press mix = P("ok"); mix.back = true;
        CHECK(Step(s, Fresh(), mix, at + kGraceMs + 16) == Answer::Keep);
    }
    // the safe moment ends while it is up (game unpaused, mod menu opened, load): hidden, no answer, back later on Keep
    {
        State s; Inputs in = Fresh(); in.titleIdle = false; in.timeStopped = true;
        const uint64_t at = ShowAt(s, in, 0);
        Step(s, in, P("right"), at + kGraceMs);
        Inputs running = in; running.timeStopped = false;
        CHECK(Step(s, running, P("ok"), at + kGraceMs + 16) == Answer::None && s.phase == Phase::Pending);
        Inputs menu = in; menu.busy = true;
        CHECK(Step(s, menu, Press{}, at + 1000) == Answer::None && s.phase == Phase::Pending);
        const uint64_t again = ShowAt(s, in, at + 2000);
        CHECK(again >= at + 2000 + kSettleMs && s.sel == 0 && s.shows == 2);
        // the reminder turned off from elsewhere (overlay key, Mod Forge) while it is up: done, never asks again
        Inputs off = in; off.pauseHint = 0;
        CHECK(Step(s, off, Press{}, again + 500) == Answer::None && s.phase == Phase::Done);
    }
    // pulse: 1 at the start and each period, 0 at half, always 0..1
    CHECK(Pulse(0) > 0.999f && Pulse(kPulseMs) > 0.999f && Pulse(kPulseMs / 2) < 0.001f);
    for (uint64_t ms = 0; ms < 5000; ms += 7) CHECK(Pulse(ms) >= 0.f && Pulse(ms) <= 1.f);
    // texts the player sees
    CHECK(!strcmp(kWhere, "You can change this anytime in the mod menu > Menu > Mod menu reminder (top-right)."));
    CHECK(strlen(kLine1) + 1 + strlen(kLine2) == strlen("See the shortcuts in the top-right corner? Keep showing them?"));

    if (g_fail) { printf("overlayprompt_test: %d FAILED\n", g_fail); return 1; }
    puts("PASS: overlay prompt logic (settle, safe moments, never re-ask, Keep/Hide/B, hide on unsafe, pulse)");
    return 0;
}
