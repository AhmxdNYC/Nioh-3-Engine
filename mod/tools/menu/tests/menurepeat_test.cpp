// #137071: hold-to-repeat in game menus (menurepeat.h) - timing, gating, one-poll release at any poll rate.
#include "../menurepeat.h"
#include "../../../common/game_gate_calc.h"
#include <cstdio>
#include <initializer_list>
static int g_fail = 0, g_n = 0;
#define CHECK(x) do { ++g_n; if (!(x)) { ++g_fail; printf("FAIL line %d: %s\n", __LINE__, #x); } } while (0)
using namespace menurepeat;
using namespace gamegate;
// The GameState tool's debounce in short: on after 120 ms, off after 150 ms (its own tests: tools/gamestate/tests).
struct Debounce {
    uint64_t since = 0, last = 0;
    bool shown = false;
    bool Update(bool now, uint64_t t) {
        if (now) { if (!since) since = t; last = t; } else since = 0;
        return shown = (since && t - since >= 120) || (shown && t - last < 150);
    }
};

// 12-26, 9:41 AM (GameState and Menu logs): the load ends, control is back 105 ms later, the loading screen's menu signal drops only after 589 ms. He pushed
// the stick down at 467 ms. The tool's sample as its ABI describes it on that timeline, one picture and one pad read every 8 ms, wired as menu/pad_feed.h does it
struct AfterLoad {
    Debounce menuShown, ctlShown; uint64_t pausedAt = 0; N3GameState out = {}; MenuBlockSeen seen; LoadTail tail; StickState stick; uint64_t t = 1000; uint32_t held = 0;
    int step = 8, pulses = 0, stickKept = 0; uint32_t game = 0;  // what the game got: made-up D-pad presses, reads without his stick, his buttons at the last read
    bool fix, live = true; int every = 1, n = 0; Gates g; int pad = kPadFree;  // every: pad reads per picture; live: the pad read asks the game itself
    explicit AfterLoad(bool f) : fix(f) { out.known = 0x3F; }
    void Run(int ms, bool load, bool menu, bool ctlOff, uint32_t raw, bool paused = false, int blocks = 0) {
        for (int e = 0; e < ms; e += step, t += (uint64_t)step) {
            if (!paused) pausedAt = 0; else if (!pausedAt) pausedAt = t;
            out.stop_flags = (load ? N3GS_STOP_LOADING : 0) | (paused ? 8 : 0); out.input_blocks = blocks;
            out.on = (menuShown.Update(menu, t) ? N3GS_MENU : 0u) | (ctlShown.Update(ctlOff, t) ? N3GS_CONTROL_OFF : 0u) | (menu ? N3GS_MENU_NOW : 0u) | (ctlOff ? N3GS_CONTROL_NOW : 0u) |
                     (load ? N3GS_LOADING : 0u) | (paused && t - pausedAt >= 250 ? N3GS_PAUSED : 0u);
            if (n++ % every == 0) { g = From(out, true, out.stop_flags, kSrcMenu, seen); pad = tail.Update(out, true); }
            const int now = live ? out.stop_flags : -1; const bool loading = LoadRuns(pad, now), act = g.open && !(fix && NoMenuYet(pad, g.stopPaused, now));
            held = LoadHeld(held, raw, loading);
            const uint32_t dp = StickPulseGate(StickStep(stick, raw & (kSU | kSD | kSL | kSR), raw & 15u, act, t, 1), g.live);
            pulses += dp != 0; stickKept += act && g.stick && (raw & (kSU | kSD | kSL | kSR));
            game = (loading || !fix ? raw : raw & ~held) & 0xFFFFu;
        }
    }
    void Load(uint32_t raw = 0) { Run(400, false, true, true, raw); Run(11000, true, true, true, raw); pulses = stickKept = 0; Run(105, false, true, true, raw); }
};

// simulate polls every `step` ms for `ms` ms while holding `raw`; count released->pressed edges the game sees
static int Edges(State& s, uint32_t raw, bool active, uint64_t& t, int ms, int step, int speed, uint32_t bit, bool* sawPress = nullptr) {
    int edges = 0;
    bool prevDown = true;  // the game already counted the initial press
    for (int e = 0; e < ms; e += step, t += step) {
        const uint32_t rel = Step(s, raw, active, t, speed);
        const bool down = (raw & bit) && !(rel & bit);
        if (down && !prevDown) ++edges;
        if (down && sawPress) *sawPress = true;
        prevDown = down;
    }
    return edges;
}

int main() {
    {   // inactive (gameplay): never touches the pad
        State s; uint64_t t = 1000;
        CHECK(Edges(s, kDDown | kLB | kLT | kSD, false, t, 3000, 8, 1, kDDown) == 0);
        CHECK(s.repeats == 0);
    }
    {   // Normal at 120 polls/s: nothing before 400 ms, then ~every 90 ms
        State s; uint64_t t = 1000;
        CHECK(Edges(s, kDDown, true, t, 399, 8, 1, kDDown) == 0);
        uint64_t t2 = t; State s2 = s;
        const int e = Edges(s2, kDDown, true, t2, 900, 8, 1, kDDown);
        CHECK(e >= 9 && e <= 11);  // 900 ms / 90 ms
    }
    {   // a 30 fps poller (33 ms) still sees every release and the press after it
        State s; uint64_t t = 1000;
        const int e = Edges(s, kDUp, true, t, 2400, 33, 1, kDUp);
        CHECK(e >= 15 && e <= 23);
    }
    {   // a very slow poller (100 ms): the release poll and a press poll alternate, never stuck released
        State s; uint64_t t = 1000; bool press = false;
        const int e = Edges(s, kRB, true, t, 2000, 100, 2, kRB, &press);
        CHECK(e >= 7 && press);
    }
    {   // speeds: Fast > Normal > Slow
        State a, b, c; uint64_t ta = 0, tb = 0, tc = 0;
        const int f = Edges(a, kDRight, true, ta, 3000, 4, 2, kDRight), n = Edges(b, kDRight, true, tb, 3000, 4, 1, kDRight),
                  sl = Edges(c, kDRight, true, tc, 3000, 4, 0, kDRight);
        CHECK(f > n && n > sl && sl > 0);
    }
    {   // release only the held repeatable bits: A / B / Start never released
        State s; uint64_t t = 1000;
        uint32_t any = 0;
        for (int i = 0; i < 300; ++i, t += 8) any |= Step(s, 0x1000 | 0x2000 | 0x0010 | kLT, true, t, 1);  // A, B, Start, LT
        CHECK(any == 0);  // #137566: LT is analog, never released
    }
    {   // menu opens while the button is already held: full delay from the open, no instant repeat
        State s; uint64_t t = 1000;
        for (int i = 0; i < 100; ++i, t += 8) Step(s, kDDown, false, t, 1);  // held in gameplay
        uint32_t r = 0;
        for (int i = 0; i < 45; ++i, t += 8) r |= Step(s, kDDown, true, t, 1);  // 360 ms into the menu
        CHECK(r == 0);
    }
    {   // let go and press again: the delay restarts
        State s; uint64_t t = 1000;
        Edges(s, kDLeft, true, t, 1000, 8, 1, kDLeft);
        Step(s, 0, true, t, 1); t += 8;
        uint32_t r = 0;
        for (int i = 0; i < 45; ++i, t += 8) r |= Step(s, kDLeft, true, t, 1);
        CHECK(r == 0);
    }
    {   // the menu closes mid-hold: the pad passes through at once
        State s; uint64_t t = 1000;
        Edges(s, kDDown, true, t, 1000, 8, 1, kDDown);
        uint32_t r = 0;
        for (int i = 0; i < 200; ++i, t += 8) r |= Step(s, kDDown, false, t, 1);
        CHECK(r == 0);
    }
    {   // shrine case end to end: control-off on, menu getters off -> a held D-down repeats; field (aggregate 0) never
        Debounce d; State s; uint64_t t = 1000; uint32_t r = 0;
        for (int i = 0; i < 200; ++i, t += 8) r |= Step(s, kDDown, d.Update((0x7 & 1u) != 0, t), t, 1);
        CHECK(r == kDDown && s.repeats >= 8);
        State g; Debounce e; uint32_t q = 0;
        for (int i = 0; i < 200; ++i, t += 8) q |= Step(g, kDDown, e.Update((0 & 1u) != 0, t), t, 1);
        CHECK(q == 0);
    }
    {   // #183 end to end: after the death screen / in a fight / in a soul core form a play reason stays on (bit 0 clear) and the
        // menu signal and stop flags are off -> a spun left stick never becomes D-pad presses and a held D-pad never repeats
        const uint32_t masks[] = {0x1800, 0x2040, 0x3840, 0x1AC0, 0x794, 0x3FD4};
        for (uint32_t m : masks) {
            Debounce d; StickState ss; State s; uint64_t t = 1000; uint32_t dp = 0, rel = 0;
            const uint32_t dirs[] = {kSU, kSR, kSD, kSL};
            for (int i = 0; i < 400; ++i, t += 8) {
                const bool act = d.Update((m & 1u) != 0, t);
                dp |= StickStep(ss, dirs[(i / 8) % 4], 0, act, t, 1);
                rel |= Step(s, kDLeft, act, t, 1);
            }
            CHECK(dp == 0 && ss.pulses == 0 && rel == 0);
        }
        Debounce d; StickState ss; uint64_t t = 1000; uint32_t dp = 0;  // a real control-off menu (bit 0) still steps from the stick
        for (int i = 0; i < 100; ++i, t += 8) dp |= StickStep(ss, (i / 30) % 2 ? kSD : 0, 0, d.Update((0x187 & 1u) != 0, t), t, 1);
        CHECK(dp == kDDown && ss.pulses >= 1);
    }
    {   // #138311 left stick = D-pad; #138487: a fresh tilt steps at once, then nothing more before 400 ms, then ~1 press per period
        StickState s; uint64_t t = 1000; int edges = 0; bool prev = false; uint32_t any = 0;
        StickStep(s, 0, 0, true, t, 1); t += 8;                                            // menu open, stick centred
        CHECK(StickStep(s, kSD, 0, true, t, 1) == kDDown); t += 8;                         // instant first step
        int first = 0; bool pv = true;
        for (int i = 0; i < 49; ++i, t += 8) { const bool d = (StickStep(s, kSD, 0, true, t, 1) & kDDown) != 0; if (d && !pv) ++first; pv = d; }
        CHECK(first == 0 && s.pulses == 1);
        for (int i = 0; i < 113; ++i, t += 8) { const uint32_t o = StickStep(s, kSD, 0, true, t, 1); any |= o; const bool d = (o & kDDown) != 0; if (d && !prev) ++edges; prev = d; }
        CHECK(any == kDDown && edges >= 9 && edges <= 11 && s.pulses >= 10);
        StickState g; uint64_t u = 1000; uint32_t q = 0;
        for (int i = 0; i < 300; ++i, u += 8) q |= StickStep(g, kSU | kSL, 0, false, u, 1);
        CHECK(q == 0 && g.pulses == 0);
    }
    {   // a slow poller (100 ms) alternates pulse / release, never stuck pressed
        StickState s; uint64_t t = 1000; int edges = 0; bool prev = false, sawUp = false;
        for (int i = 0; i < 30; ++i, t += 100) { const bool d = (StickStep(s, kSR, 0, true, t, 1) & kDRight) != 0; if (d && !prev) ++edges; if (!d && prev) sawUp = true; prev = d; }
        CHECK(edges >= 8 && sawUp);
    }
    {   // a real D-pad of the same direction wins (no extra pulse); stick released = no pulse; menu reopen = full delay
        StickState s; uint64_t t = 1000; uint32_t any = 0;
        for (int i = 0; i < 200; ++i, t += 8) any |= StickStep(s, kSU, kDUp, true, t, 1);
        CHECK(any == 0);
        for (int i = 0; i < 100; ++i, t += 8) StickStep(s, kSU, 0, true, t, 1);
        CHECK(StickStep(s, 0, 0, true, t, 1) == 0);
        StickStep(s, kSU, 0, false, t += 8, 1);
        any = 0; for (int i = 0; i < 49; ++i, t += 8) any |= StickStep(s, kSU, 0, true, t, 1);
        CHECK(any == 0);
    }
    {   // #138487 flick up -> down without a centre pause: down steps on its first poll, no 400 ms gap
        StickState s; uint64_t t = 1000;
        StickStep(s, 0, 0, true, t, 1); t += 8;
        CHECK(StickStep(s, kSU, 0, true, t, 1) == kDUp); t += 8;
        for (int i = 0; i < 10; ++i, t += 8) StickStep(s, kSU, 0, true, t, 1);
        CHECK(StickStep(s, 0, 0, true, t, 1) == 0); t += 8;                                // passes the centre for one poll
        CHECK(StickStep(s, kSD, 0, true, t, 1) == kDDown); t += 8;
        for (int i = 0; i < 10; ++i, t += 8) StickStep(s, kSD, 0, true, t, 1);
        CHECK(StickStep(s, kSL, 0, true, t, 1) == kDLeft);                                 // axis change, no centre poll at all
        CHECK(s.pulses == 3);
    }
    {   // #138487 a stick held when the menu opens: no instant step, full delay; released and tilted again = instant
        StickState s; uint64_t t = 1000; uint32_t any = 0;
        for (int i = 0; i < 49; ++i, t += 8) any |= StickStep(s, kSR, 0, true, t, 1);
        CHECK(any == 0);
        StickStep(s, 0, 0, true, t += 8, 1);
        CHECK(StickStep(s, kSR, 0, true, t += 8, 1) == kDRight);
    }
    {   // #140978 the left stick is held back from the game only while the menu signal is on and game time runs
        CHECK(StickHeldBack(true, false));    // pause / inventory menu, game time running: the character could walk
        CHECK(!StickHeldBack(true, true));    // game time stopped (58B/58C): the player cannot move, analog screens keep the stick
        CHECK(!StickHeldBack(false, true));   // stop flags only
        CHECK(!StickHeldBack(false, false));  // gameplay, or control-off only (shrine / blacksmith: the game takes control itself)
    }
    {   // #196 the BACK map (input block type 6) keeps its analog stick; the Start menu (type 3 only) still holds it back
        // (which entry types are in the list: the GameState tool's bit N3GS_STICK_SCREEN, tools/gamestate/tests)
        CHECK(StickHeldBack(true, false, false));   // Start: character must not walk
        CHECK(!StickHeldBack(true, false, true));   // map: stick pans
        CHECK(!StickHeldBack(false, false, true));
        // pulses: map (type 6) none, whatever the other signals say; Start (2E/3 only) as before
        const bool m6 = true, s6 = false;
        CHECK(!StickPulseLive(true, 2, true, false, false, m6));
        CHECK(!StickPulseLive(true, 2, true, true, true, m6));
        CHECK(StickPulseLive(true, 1, true, false, false, s6));
        CHECK(!StickPulseLive(true, 0, true, false, false, s6));   // #192 closing gap unchanged
        CHECK(StickPulseLive(true, 0, false, false, false, s6));   // #168467 menus without an entry unchanged
        CHECK(!StickHeldBack(true, false, m6) && !StickPulseLive(true, 2, true, false, false, m6));  // map: stick to the game, no pulse
        CHECK(StickHeldBack(true, false, s6) && StickPulseLive(true, 1, true, false, false, s6));    // Start: hold-back + pulses
    }
    {   // #192 leaving a game menu with the left stick held: no D-pad pulse after the game's menu signal drops (the gate's
        // 150 ms Debounce tail still reports the menu open; without the live gate a pulse in that tail reached gameplay)
        int leakOld = 0, leakNew = 0, inMenu = 0;
        static const int kSteps[] = {8, 16, 33};
        for (int step : kSteps) for (int off = 0; off < 300; off += 7) {
            Debounce d; StickState a, b; uint64_t t = 1000;
            for (int e = 0; e < 600 + off; e += step, t += step) {             // menu open, stick held left: repeats run
                const bool act = d.Update(true, t);
                StickStep(a, kSL, 0, act, t, 1);
                inMenu += StickPulseGate(StickStep(b, kSL, 0, act, t, 1), true) ? 1 : 0;
            }
            for (int e = 0; e < 400; e += step, t += step) {                   // menu closed (signal off), stick still held
                const bool act = d.Update(false, t);
                leakOld += StickStep(a, kSL, 0, act, t, 1) ? 1 : 0;
                leakNew += StickPulseGate(StickStep(b, kSL, 0, act, t, 1), false) ? 1 : 0;
            }
        }
        CHECK(inMenu > 0);     // the stick still steps the menu while it is open
        CHECK(leakOld > 0);    // the old wiring leaked pulses after close (this case reproduces #192)
        CHECK(leakNew == 0);   // fixed: none
        Debounce d; StickState s; uint64_t t = 1000; uint32_t any = 0;  // a one-poll blip of the signal inside an open menu: repeat resumes
        for (int i = 0; i < 80; ++i, t += 8) d.Update(true, t), StickStep(s, kSD, 0, d.shown, t, 1);
        StickPulseGate(StickStep(s, kSD, 0, d.Update(false, t), t, 1), false); t += 8;
        for (int i = 0; i < 40; ++i, t += 8) any |= StickPulseGate(StickStep(s, kSD, 0, d.Update(true, t), t, 1), true);
        CHECK(any == kDDown);
    }
    {   // #192 v2 (live #165444): the input-block list empties ~0.5 s before the menu signal drops; the field reads the pad in that gap
        CHECK(StickPulseLive(true, 1, true, false, false));     // menu open, list holds the menu's block: pulses pass
        CHECK(!StickPulseLive(true, 0, true, false, false));    // closing: list emptied, menu signal still on -> no pulse (the leak)
        CHECK(StickPulseLive(true, -1, false, false, false));   // list unreadable: menu signal alone (old rule)
        CHECK(!StickPulseLive(false, 1, false, false, false));  // no menu signal: none
        CHECK(StickPulseLive(false, 0, false, true, false));    // time stopped: unchanged
        CHECK(StickPulseLive(false, 0, false, false, true));    // control-off (shrine etc.): unchanged
        CHECK(StickPulseLive(true, 0, false, false, false));    // #168467: a menu that never adds a block entry (D63C0) keeps the stick
        // replay of the live trace (8 ms polls): open 960 ms (n=1), close pressed, n=0 at +330 ms, signal drops 0.5 s later
        StickState s; Debounce d; uint64_t t = 1000; int inMenu = 0, gap = 0, after = 0;
        for (int e = 0; e < 960; e += 8, t += 8) inMenu += StickPulseGate(StickStep(s, kSR, 0, d.Update(true, t), t, 1), StickPulseLive(true, 1, true, false, false)) ? 1 : 0;
        for (int e = 0; e < 500; e += 8, t += 8) gap += StickPulseGate(StickStep(s, kSR, 0, d.Update(true, t), t, 1), StickPulseLive(true, 0, true, false, false)) ? 1 : 0;
        for (int e = 0; e < 400; e += 8, t += 8) after += StickPulseGate(StickStep(s, kSR, 0, d.Update(false, t), t, 1), StickPulseLive(false, 0, false, false, false)) ? 1 : 0;
        CHECK(inMenu > 0);
        CHECK(gap == 0);
        CHECK(after == 0);
    }
    {   // #168467 replay of the live Main PC log (EF 6bbbe78f): D63C0 menu open 18 s with n=0, then a 5A37D4 menu with 2E/3 closing
        MenuBlockSeen b; StickState s; Debounce d; uint64_t t = 1000; int sysMenu = 0, inMenu = 0, gap = 0, after = 0;
        for (int e = 0; e < 2000; e += 8, t += 8) sysMenu += StickPulseGate(StickStep(s, kSD, 0, d.Update(true, t), t, 1), StickPulseLive(true, 0, b.Update(true, 0), false, false)) ? 1 : 0;
        for (int e = 0; e < 400; e += 8, t += 8) StickPulseGate(StickStep(s, 0, 0, d.Update(false, t), t, 1), StickPulseLive(false, 0, b.Update(false, 0), false, false));
        for (int e = 0; e < 960; e += 8, t += 8) inMenu += StickPulseGate(StickStep(s, kSR, 0, d.Update(true, t), t, 1), StickPulseLive(true, 1, b.Update(true, 1), false, false)) ? 1 : 0;
        for (int e = 0; e < 500; e += 8, t += 8) gap += StickPulseGate(StickStep(s, kSR, 0, d.Update(true, t), t, 1), StickPulseLive(true, 0, b.Update(true, 0), false, false)) ? 1 : 0;
        for (int e = 0; e < 400; e += 8, t += 8) after += StickPulseGate(StickStep(s, kSR, 0, d.Update(false, t), t, 1), StickPulseLive(false, 0, b.Update(false, 0), false, false)) ? 1 : 0;
        CHECK(sysMenu > 0);  // the stick steps a menu that never blocks (was 0)
        CHECK(inMenu > 0);
        CHECK(gap == 0);     // #192 leak still closed
        CHECK(after == 0);
        CHECK(!b.seen);      // reset when the signal drops
    }
    {
        for (int f = 0; f < 2; ++f) {  // 0 = without the fix: the soul core of that morning
            AfterLoad a(f != 0); a.Load(); a.Run(362, false, true, false, 0); a.Run(122, false, true, false, kSD); a.Run(600, false, false, false, kSD);
            CHECK(f ? !a.pulses && !a.stickKept : a.pulses > 0 && a.stickKept > 0);  // with it he walks at once
        }
        const uint32_t use[] = {1, 2, 4, 8, 0x4000, 0x8000};
        for (uint32_t b : use) for (int f = 0; f < 2; ++f) {  // held since the load: hidden until released, then his again, also inside the tail
            AfterLoad a(f != 0); a.Load(b); a.Run(200, false, true, false, b); CHECK(a.game == (f ? 0u : b)); a.Run(3000, false, false, false, b); CHECK(a.game == (f ? 0u : b));
            a.Run(16, false, false, false, 0); a.Run(16, false, false, false, b); CHECK(a.game == b);
            AfterLoad c(f != 0); c.Load(b); c.Run(16, false, true, false, 0); c.Run(16, false, true, false, b); CHECK(c.game == b);
        }
        // 12-26, 10:54 AM, the real frames: the load ends at 57.616, the stick went down with it, the pad was read at 57.621, control is back at 57.711, the
        // menu signal drops at 58.198. Both orders: the signal may also drop first (order 1) or with the load (2). Any phase and length of a picture, stick
        // down since the load began, since the read before its end, or later. Polls every 1 ms, so no read is missed
        int was = 0;
        for (int f = 0; f < 2; ++f) for (int live = 0; live < 2; ++live) for (int order = 0; order < 3; ++order) for (int every : {1, 5, 8, 17, 33, 90}) for (int at = 0; at < every; at += every > 17 ? 7 : 3)
            for (int from : {-11250, -3, 0, 2, 5, 60, 95, 300, 581}) {
                AfterLoad a(f != 0); a.live = live != 0; a.every = every; a.n = at; a.step = 1; int sent = 0;
                const uint64_t end = a.t + 534 + 11250; const uint64_t menuOff = order == 0 ? end + 582 : order == 1 ? end - 40 : end, ctlOn = end + 95;
                while (a.t < end + 900) {
                    const int rel = (int)((int64_t)a.t - (int64_t)end); const int before = a.pulses + a.stickKept;
                    if (rel < -200 && rel > -11000) { a.step = 8; } else a.step = 1;
                    a.Run(a.step, a.t + 11250 >= end && a.t < end, a.t < menuOff, a.t < ctlOn, rel >= from ? kSD : 0u);
                    if (rel >= (live ? -11250 : -11150)) sent += a.pulses + a.stickKept - before;  // not one during the load either: it could be the frame that ends it. Without the live flags the load is known one picture late
                }
                if (f) { CHECK(!sent); if (sent) printf("  live %d order %d every %d at %d from %d: %d\n", live, order, every, at, from, sent); } else was += sent;
            }
        CHECK(was > 0);
        { AfterLoad a(true); a.Load(); a.Run(16, false, true, false, 0x4000 | 2); CHECK(a.game == (0x4000 | 2)); }                          // a press of his own after the load
        { AfterLoad a(true); a.Load(0x3000 | 0x0300 | 0x00F0 | 0x8000); a.Run(100, false, true, false, 0x3000 | 0x0300 | 0x00F0 | 0x8000); CHECK(a.game == (0x3000 | 0x0300 | 0x00F0)); }  // A, B, bumpers, stick clicks, Start: never
        { AfterLoad a(true); a.Load(); a.Run(480, false, true, false, 0); a.Run(1000, false, false, false, 0); a.Run(600, false, true, false, kSD); CHECK(a.pulses > 0); }  // the next menu, no entry of its own
        { AfterLoad a(true); a.Load(); a.Run(100, false, true, false, 0); a.Run(600, false, true, false, kSD, false, 1); CHECK(a.pulses > 0); }          // a menu opened right then
        { AfterLoad a(true); a.Load(); a.Run(100, false, true, false, 0); a.Run(9000, false, true, false, kSD, true); CHECK(a.pulses > 0); a.pulses = 0; a.Run(16, false, true, false, 0); a.Run(480, false, true, false, kSD); CHECK(!a.pulses); }  // paused in between
        { AfterLoad a(true); a.Load(); a.Run(9000, false, true, false, kSD); CHECK(!a.pulses); a.Run(200, false, false, false, 0); a.Run(200, false, true, false, 0); a.Run(100, false, true, false, kSD); CHECK(a.pulses > 0); }  // however long it stays; off once, and the next one is a menu
    }
    {   // dominant axis: a mostly-down diagonal pulses only D-down
        CHECK(StickDominant(kSD | kSR, 22000, -30000) == kSD);
        CHECK(StickDominant(kSD | kSR, 30000, -22000) == kSR);
        CHECK(StickDominant(0, 30000, 0) == 0);
    }
    printf("%s: %d/%d checks\n", g_fail ? "FAIL" : "PASS", g_n - g_fail, g_n);
    return g_fail ? 1 : 0;
}
