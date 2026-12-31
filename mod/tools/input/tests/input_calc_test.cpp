// input_calc_test.cpp - the rules of the Input tool (input_calc.h) and what a mod does with a reading (common/pad_poll.h). Runs anywhere:
// run_input_calc.py builds it with g++ or zig.
#undef NDEBUG
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#ifdef _WIN32
#include <windows.h>
#else
typedef uint32_t DWORD;
#define WINAPI
#endif
#include "../input_calc.h"
#include "../../../common/pad_poll.h"
#include "../../../shared/abi/input_abi.h"
using namespace n3input;

static void Share() {
    assert(!UseLast(false, false, 0, false));                                // nothing read yet
    assert(UseLast(false, true, 0, false) && UseLast(false, true, 3999, false) && !UseLast(false, true, 4000, false));
    assert(UseLast(false, true, 4000, true) && UseLast(false, true, 19999, true) && !UseLast(false, true, 20000, true));  // another thread reads
    assert(!UseLast(false, false, 0, true));                                 // ... for the first time: wait for it
    assert(!UseLast(true, true, 0, false) && !UseLast(true, true, 0, true));  // N3IN_PAD_NOW
    // three mods in one game frame, 60 to 240 fps: one reading a frame, and nobody ever sees a state older than 4 ms
    for (uint64_t frame : {16667u, 8333u, 4167u}) {
        uint64_t at = 0, reads = 0;
        bool have = false;
        for (uint64_t f = 0; f < 1000; ++f)
            for (uint64_t mod : {0u, 300u, 1200u}) {
                const uint64_t now = 1000000 + f * frame + mod;
                if (!UseLast(false, have, now - at, false)) { at = now; have = true; ++reads; }
                assert(now - at < 4000);
            }
        assert(reads == 1000);
    }
}
static KeyCombo Of(const char* s, bool shift = false) { KeyCombo c; assert(ParseKeyCombo(s, shift, c)); return c; }
static void Chords() {
    assert(Of("F7").vk == 0x76 && Of("118") == Of("F7") && Of(" f7 ") == Of("F7") && Of("0x76") == Of("F7"));
    for (const char* off : {"", "0", "None", "off", "  "}) assert(Of(off) == KeyCombo{} && Of(off, true) == KeyCombo{});
    const KeyCombo c = Of("Ctrl+Shift + F10");
    assert(c.vk == 0x79 && c.ctrl && c.shift && !c.alt);
    assert(Of("Alt+O").vk == 'O' && Of("Alt+O").alt && Of("49", true).shift && Of("49", true).vk == '1');
    assert(Of("Ctrl+") == KeyCombo{} && Of("Ctrl") == KeyCombo{});  // no key: off
    KeyCombo bad = Of("F7");
    assert(!ParseKeyCombo("F99", false, bad) && bad == KeyCombo{} && !ParseKeyCombo("Ctrl+Hyper", false, bad) && !ParseKeyCombo("300", false, bad));
    assert(SettingOn("1") && SettingOn("") && !SettingOn("0"));
}
static void Presses() {
    Press p;
    Step(p, 1, true, true);  assert(p.count == 0);  // down before the first look
    Step(p, 1, true, true);  assert(p.count == 0);
    Step(p, 1, true, false); Step(p, 1, true, true); assert(p.count == 1);
    for (int i = 0; i < 50; ++i) Step(p, 1, true, true);
    assert(p.count == 1);                        // held: one press
    { Press q; Step(q, 1000, true, false); Step(q, 1999, true, true); assert(q.count == 1);
      Step(q, 2100, true, false, true, 0); Step(q, 3100, true, true, true, 9); assert(q.count == 1); }  // not asked for a second: like the first look
    Step(p, 1, false, false); Step(p, 1, false, false);
    Step(p, 1, true, true);  assert(p.count == 1);  // pressed in another program, still down when the game comes back
    Step(p, 1, true, false); Step(p, 1, true, true); assert(p.count == 2);
    Step(p, 1, true, false); Step(p, 1, false, false); Step(p, 1, true, false); Step(p, 1, true, true); assert(p.count == 3);
}
static void Taps() {
    Key k;
    Look(k, 5000, false, true); assert(k.presses == 0);   // the first look: "was pressed" may be an hour old
    Look(k, 5016, false, false); Look(k, 5032, false, true); assert(k.presses == 1 && !k.down);  // down and up between two looks
    Look(k, 5048, true, true); Look(k, 5064, true, true); Look(k, 5080, true, false); assert(k.presses == 2 && k.down);  // held (Windows repeats it)
    Look(k, 5096, false, true); assert(k.presses == 2);   // let go; the bit is left from holding
    Look(k, 9000, false, true); assert(k.presses == 2);   // nobody looked for seconds
    Look(k, 9016, false, true); assert(k.presses == 3);
    assert(!Lately(Key{}, 50) && Lately(k, 5180) && !Lately(k, 5181));

    // two shortcuts on one key, looked at one after the other in every frame: each press counts once for both, whoever asks Windows first
    for (int order = 0; order < 2; ++order) {
        Key key; Press p[2]; bool bit = false; uint64_t now = 1000;
        const auto frame = [&](bool down) {
            for (int i = 0; i < 2; ++i) { Look(key, now, down, bit); bit = false; Step(p[i ^ order], now, true, key.down, true, key.presses); }
            now += 16;
        };
        frame(false); frame(false);
        for (int n = 1; n <= 20; ++n) {
            bit = true;
            if (n % 2) { frame(false); }                    // a tap inside one frame
            else { frame(true); frame(true); frame(false); }
            frame(false);
            assert(p[0].count == (uint32_t)n && p[1].count == (uint32_t)n);
        }
    }
    // the second shortcut is looked at from a slower thread: it still gets the press that came and went in between
    Key key; Press fast, slow; uint64_t now = 1000;
    const auto look = [&](Press& p, bool down) { Look(key, now, down, false); Step(p, now, true, key.down, true, key.presses); now += 5; };
    look(fast, false); look(slow, false);
    look(fast, true); look(fast, false); look(slow, false);
    assert(fast.count == 1 && slow.count == 1);
    // Shift needed: a tap without it is no press, not even when Shift comes later
    Press s;
    Step(s, 1, true, false, false, 0); Step(s, 1, true, false, false, 1); Step(s, 1, true, false, true, 1); assert(s.count == 0);
    Step(s, 1, true, false, true, 2); assert(s.count == 1);
    Step(s, 1, true, false, false, 3); Step(s, 1, true, true, true, 3); assert(s.count == 2);  // the key held, then Shift: a press, as in the old loops
}
static void Shared() {
    assert(Together(Of("F9"), Of("120")) && Together(Of("F2"), Of("Shift+F2")) && Together(Of("Shift+F2"), Of("F2")));
    assert(!Together(Of("Ctrl+F2"), Of("Shift+F2")) && !Together(Of("F9"), Of("F8")) && !Together(Of("0"), Of("None")));
}

// what each moved mod does with the four slots, against its old code
static uint32_t g_rng = 12345;
static uint32_t Rnd() { g_rng = g_rng * 1664525u + 1013904223u; return g_rng >> 8; }
static int g_conn[4], g_calls;
static uint8_t g_state[4][16];
static DWORD WINAPI Fake(DWORD i, void* st) { ++g_calls; if (!g_conn[i]) return 1167; memcpy(st, g_state[i], 16); return 0; }
static uint16_t B(const uint8_t* st) { return (uint16_t)(st[4] | st[5] << 8); }
static void Mods() {
    static_assert(sizeof(N3InputPad) == 16 && sizeof(N3InputPads) == 80 && offsetof(N3InputPad, buttons) == 4 && offsetof(N3InputPad, lt) == 6 && offsetof(N3InputPad, lx) == 8, "XINPUT_STATE");
    SmPadPoll p;
    SmPadPollInit(&p);
    for (uint32_t n = 1; n <= 200000; ++n) {
        for (int i = 0; i < 4; ++i) {
            g_conn[i] = Rnd() % 3 != 0;
            for (int k = 0; k < 16; ++k) g_state[i][k] = Rnd() % 4 ? 0 : (uint8_t)Rnd();
        }
        memset(p.emptyHave, 0, sizeof p.emptyHave);  // every slot is asked, as the old loops did (N3IN_PAD_NOW)
        g_calls = 0;
        assert(SmPadPollTick(&p, n, n * 16, Fake) == 4 && g_calls == 4);
        // Training's gate, Extra Weapons, Style Meter's inputs: every pad's buttons together, the larger trigger
        uint16_t b = 0, wantB = 0; uint8_t l = 0, r = 0, wantL = 0, wantR = 0; int a = 0, page = 0, wantA = 0, wantPage = 0;
        for (int i = 0; i < 4; ++i) if (g_conn[i]) {
            wantB |= B(g_state[i]);
            if (g_state[i][6] > wantL) wantL = g_state[i][6];
            if (g_state[i][7] > wantR) wantR = g_state[i][7];
            wantA |= (B(g_state[i]) & 0x1000) != 0;      // the result card's confirm: A on any pad
            wantPage |= (B(g_state[i]) & 0x000C) != 0;   // its page: D-pad left / right on any pad
        }
        SmPadOr(&p, &b, &l, &r);
        a = (b & 0x1000) != 0; page = (b & 0x000C) != 0;
        assert(b == wantB && l == wantL && r == wantR && a == wantA && page == wantPage);
        // Style Meter's move logger: the first pad with input, else the first pad (its old loop)
        uint16_t ob = 0; uint8_t ol = 0, orr = 0;
        for (int i = 0; i < 4; ++i) {
            if (!g_conn[i]) continue;
            const uint8_t* st = g_state[i];
            const bool in = B(st) || st[6] > 64 || st[7] > 64;
            if (in || !ob) { ob = B(st); ol = st[6]; orr = st[7]; }
            if (in) break;
        }
        SmPadPick(&p, &b, &l, &r);
        assert(b == ob && l == ol && r == orr);
    }
}
static void Hide() {
    static Takes t; static Hidden h;
    const int k1 = 0x02, sh = 0x2A, rsh = 0x36, ct = 0x1D, w = 0x11;
    uint64_t now = 100000;
    KeyCombo c; c.vk = '1'; c.shift = true;
    // one read of the keyboard by the game with these keys down; the answer: does it get the 1, the others must always arrive
    auto game = [&](std::initializer_list<int> down) {
        uint8_t k[256] = {};
        for (int d : down) k[d] = 0x80;
        HideTaken(t, h, k, now += 16);
        for (int i = 0; i < 256; ++i) if (i != k1) { bool d = false; for (int x : down) d |= x == i; assert((k[i] != 0) == d); }
        return k[k1] != 0;
    };
    auto asked = [&] { t.v[0] = Take(c, k1, now); };
    assert(!game({}) && game({sh, k1}) && !game({sh}));            // no mod asks: the game's
    asked(); assert(game({k1}) && game({k1}) && !game({}));        // never without Shift
    asked(); assert(!game({sh}) && !game({sh, k1}) && !game({k1}) && !game({k1}) && !game({}) && game({k1}) && !game({}));  // until it is let go, and only that press
    asked(); assert(!game({rsh, w, k1}) && !game({}));             // the right Shift, both in one read; running goes on
    asked(); assert(game({k1}) && game({sh, k1}) && !game({}));    // the game had it before Shift: it stays
    asked(); assert(!game({sh, k1})); now += 5000; assert(!game({sh, k1}) && !game({}) && game({sh, k1}) && !game({}));  // held long: no late press; then nobody asks
    t.v[0] = Take(c, k1, now + 20); assert(!game({sh, k1}) && !game({}));  // looked at while the game reads
    c.ctrl = true; asked(); assert(game({sh, k1}) && !game({}) && !game({sh, ct, k1}) && !game({}));
    c.ctrl = false; c.shift = false; asked(); assert(!t.v[0] && game({sh, k1}) && !game({}));  // a shortcut without Shift hides nothing
    c.shift = true; assert(!Take(c, 0, now)); c.vk = 0; assert(!Take(c, k1, now));
    c.vk = '1'; t.v[kTakes - 1] = Take(c, k1, now); assert(!game({sh, k1}) && !game({}));
}
int main() {
    Hide();
    Share();
    Chords();
    Presses();
    Taps();
    Shared();
    Mods();
    puts("input_calc_test OK");
    return 0;
}
