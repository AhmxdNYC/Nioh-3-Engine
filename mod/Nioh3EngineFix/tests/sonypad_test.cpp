// sonypad_test.cpp - offline test of sonypad_core::Filter (GitHub #223). Not a game test. Run: tests/run_sonypad_test.py
#include <cstdio>
#include <cstring>

#include "../../input/sonypad_core.h"

using namespace sonypad_core;

static int g_fail = 0;
#define CHECK(c)                                                       \
    do {                                                               \
        if (!(c)) {                                                    \
            std::printf("FAIL line %d: %s\n", __LINE__, #c);           \
            ++g_fail;                                                  \
        }                                                              \
    } while (0)

struct Pad {
    uint8_t b[0x80];
};

static Pad Make(uint32_t buttons, uint8_t lx, uint8_t ly, uint8_t rx, uint8_t ry, uint8_t l2, uint8_t r2) {
    Pad p;
    for (int i = 0; i < 0x80; ++i) p.b[i] = (uint8_t)(0xA0 + i);  // motion / touch filler: must never change
    p.b[0] = (uint8_t)buttons;
    p.b[1] = (uint8_t)(buttons >> 8);
    p.b[2] = (uint8_t)(buttons >> 16);
    p.b[3] = (uint8_t)(buttons >> 24);
    p.b[4] = lx, p.b[5] = ly, p.b[6] = rx, p.b[7] = ry, p.b[8] = l2, p.b[9] = r2;
    return p;
}

static bool TailSame(const Pad& a, const Pad& b) { return std::memcmp(a.b + kTouched, b.b + kTouched, 0x80 - kTouched) == 0; }

int main() {
    {   // menu closed, no latch: untouched
        Latch l;
        Pad p = Make(0x4000, 0x10, 0xF0, 0x20, 0x30, 200, 0), o = p;
        CHECK(Filter(p.b, false, l) == kPassed);
        CHECK(std::memcmp(p.b, o.b, sizeof(p.b)) == 0);
        CHECK(!l.on);
    }
    {   // menu open: buttons 0, left stick centred, triggers 0, right stick kept, the rest untouched
        Latch l;
        Pad p = Make(0x0000F00Fu | 0x100000u, 0x00, 0xFF, 0x11, 0xEE, 255, 128), o = p;
        CHECK(Filter(p.b, true, l) == kBlankedOpen);
        CHECK(Buttons(p.b) == 0);
        CHECK(p.b[kOffLX] == 0x80 && p.b[kOffLY] == 0x80);
        CHECK(p.b[kOffRX] == 0x11 && p.b[kOffRY] == 0xEE);
        CHECK(p.b[kOffL2] == 0 && p.b[kOffR2] == 0);
        CHECK(TailSame(p, o));
        CHECK(l.on);
    }
    {   // menu closes while A (cross) is held: hidden whole until released, then passes again
        Latch l;
        Pad p = Make(0x4000, 0x80, 0x80, 0x80, 0x80, 0, 0);
        CHECK(Filter(p.b, true, l) == kBlankedOpen);
        p = Make(0x4000, 0x30, 0x80, 0x10, 0x90, 0, 0);
        CHECK(Filter(p.b, false, l) == kBlankedLatch);
        CHECK(Buttons(p.b) == 0 && p.b[kOffLX] == 0x80 && p.b[kOffRX] == 0x80 && p.b[kOffRY] == 0x80);
        CHECK(l.on);
        p = Make(0, 0x30, 0x80, 0x10, 0x90, 0, 0);
        Pad o = p;  // released (sticks may rest anywhere): the game sees it again
        CHECK(Filter(p.b, false, l) == kPassed);
        CHECK(std::memcmp(p.b, o.b, sizeof(p.b)) == 0);
        CHECK(!l.on);
        p = Make(0x4000, 0x80, 0x80, 0x80, 0x80, 0, 0), o = p;  // a fresh press after release reaches the game
        CHECK(Filter(p.b, false, l) == kPassed);
        CHECK(std::memcmp(p.b, o.b, sizeof(p.b)) == 0);
    }
    {   // a held trigger keeps the latch too
        Latch l;
        Pad p = Make(0, 0x80, 0x80, 0x80, 0x80, 0, 90);
        Filter(p.b, true, l);
        p = Make(0, 0x80, 0x80, 0x80, 0x80, 0, 90);
        CHECK(Filter(p.b, false, l) == kBlankedLatch);
        CHECK(p.b[kOffR2] == 0);
        p = Make(0, 0x80, 0x80, 0x80, 0x80, 0, 0);
        CHECK(Filter(p.b, false, l) == kPassed);
    }
    {   // a trigger resting inside the XInput dead zone (1..30) does not hold the latch (regression #190379)
        Latch l;
        Pad p = Make(0x4000, 0x80, 0x80, 0x80, 0x80, 12, 30);
        Filter(p.b, true, l);
        p = Make(0, 0x80, 0x80, 0x80, 0x80, 12, 30);
        Pad o = p;
        CHECK(Filter(p.b, false, l) == kPassed);
        CHECK(std::memcmp(p.b, o.b, sizeof(p.b)) == 0);  // the resting value still reaches the game untouched
        CHECK(!l.on);
    }
    {   // just above the dead zone (31) is a press: the latch holds until it drops to 30 or below
        Latch l;
        Pad p = Make(0, 0x80, 0x80, 0x80, 0x80, 31, 0);
        Filter(p.b, true, l);
        p = Make(0, 0x80, 0x80, 0x80, 0x80, 31, 0);
        CHECK(Filter(p.b, false, l) == kBlankedLatch);
        CHECK(p.b[kOffL2] == 0);
        p = Make(0, 0x80, 0x80, 0x80, 0x80, 30, 0);
        CHECK(Filter(p.b, false, l) == kPassed);
        CHECK(p.b[kOffL2] == 30);
    }
    {   // closing with nothing held: passes on the first closed read
        Latch l;
        Pad p = Make(0, 0x80, 0x80, 0x80, 0x80, 0, 0);
        Filter(p.b, true, l);
        p = Make(0, 0x70, 0x80, 0x80, 0x80, 0, 0);
        Pad o = p;
        CHECK(Filter(p.b, false, l) == kPassed);
        CHECK(std::memcmp(p.b, o.b, sizeof(p.b)) == 0);
    }
    if (g_fail) {
        std::printf("%d FAILED\n", g_fail);
        return 1;
    }
    std::printf("ALL OK\n");
    return 0;
}
