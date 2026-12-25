// player_style_test.cpp - the offsets read out of the game's script functions (common/player_style_calc.h): made-up functions with the same shape, and wrong ones.
#include <cstdio>
#include <cstring>
#include <vector>
#include "common/player_style_calc.h"

static int checks = 0, fails = 0;
#define CHECK(c) do { ++checks; if (!(c)) { ++fails; std::printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)
typedef std::vector<uint8_t> Code;
static Code Make(int i) {  // the pattern itself with zeros for the ??, a few bytes in
    Code c(N3PS_LOOK, 0x90); int at = 9;
    for (const char* p = kN3PsFn[i].pat; *p; p += p[2] ? 3 : 2) c[(size_t)at++] = p[0] == '?' ? 0 : (uint8_t)(N3PsNib(p[0]) << 4 | N3PsNib(p[1]));
    return c;
}
static void Put(Code& c, int at, uint32_t v) { memcpy(&c[(size_t)(9 + at)], &v, 4); }
struct Set {
    Code f[N3PS_N];
    Set() {
        for (int i = 0; i < N3PS_N; ++i) f[i] = Make(i);
        Put(f[0], 3, 0x3A0); f[0][9 + 14] = 0x2C;
        Put(f[1], 3, 0x3B0); f[1][9 + 15] = 8; Put(f[1], 22, 1000); Put(f[1], 27, 0x51); Put(f[1], 35, 5000); Put(f[1], 42, 0x3B0); Put(f[1], 49, 1000 - 27);
        Put(f[2], 3, 0x3B0); f[2][9 + 15] = 8; Put(f[2], 24, 0xA6C);
        Put(f[3], 3, 0x37C8); Put(f[3], 14, 100); f[3][9 + 23] = 0x18; f[3][9 + 26] = 0x14; f[3][9 + 30] = 6;
    }
    int Go(N3PsOffs* o) { const uint8_t* m[N3PS_N]; for (int i = 0; i < N3PS_N; ++i) m[i] = N3PsPlace(f[i].data(), N3PS_LOOK, kN3PsFn[i].pat); return N3PsDecode(m, o); }
};
int main() {
    N3PsOffs o;
    { Set s; CHECK(s.Go(&o) == 3 && o.status == 0x3A0 && o.style == 0x2C && o.comp == 0x3B0 && o.ctrl == 8 && o.seal == 0xA6C && o.change == 0x51 && o.nin == 0x37C8 && o.ninMax == 0x18 && o.ninCur == 0x14 && o.ninN == 6);
      CHECK(o.allow == &s.f[1][9] + 26 + 1000 && o.act == &s.f[1][9] + 39 + 5000 && o.ninAt == &s.f[3][9] + 18 + 100); }
    { Set s; s.f[0][9] = 0x49; CHECK(!s.Go(&o)); }                                   // no style: nothing
    { Set s; s.f[1][9] = 0x49; CHECK(s.Go(&o) == 2); }                                // no request: no style cards, the ninjutsu still
    { Set s; Put(s.f[1], 49, 77); CHECK(s.Go(&o) == 2); }                             // allow and forbid are not the same function
    { Set s; Put(s.f[2], 3, 0x3B8); CHECK(s.Go(&o) == 2); }                           // another object
    { Set s; Put(s.f[2], 24, 0x123456); CHECK(s.Go(&o) == 2); }
    { Set s; s.f[3][9 + 30] = 200; CHECK(s.Go(&o) == 1); s.f[3][9 + 30] = 3; CHECK(s.Go(&o) == 3 && o.ninN == 3); s.f[3][9 + 26] = 0x18; CHECK(s.Go(&o) == 1); }
    { Set s; memcpy(&s.f[2][60], &s.f[2][9], 28); CHECK(s.Go(&o) == 2); }             // two places: not trusted
    CHECK(!N3PsMatch((const uint8_t*)"\x48\x8B", (const uint8_t*)"\x48\x8B" + 1, "48 8B"));  // never past the end
    { const uint8_t* m[N3PS_N] = {}; CHECK(!N3PsDecode(m, &o)); }
    std::printf("player_style: %d checks, %d failed\n", checks, fails);
    return fails ? 1 : 0;
}
