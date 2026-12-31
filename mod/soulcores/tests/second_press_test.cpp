// second_press_test.cpp - the rules of the second press (second_press.h): where the last hit is, when the window opens and closes, what a press
// does, how the last hit is held, the light, where the player comes out. Made-up action rows, no game. Every core: second_press_report.py.
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>
#include "../second_press.h"
static int g_n, g_bad;
#define CHECK(x) do { ++g_n; if (!(x)) { ++g_bad; printf("FAIL %d: %s\n", __LINE__, #x); } } while (0)
static const float FPS = 100.f;  // 1 frame = 10 ms

static sp::Act Mk(uint16_t id, uint16_t next, std::vector<int> w, int ec = -1) {  // w = start, end, start, end ..
    sp::Act a; a.id = id; a.next = next; a.ec = ec;
    for (size_t i = 0; i + 1 < w.size(); i += 2) sp::AddWin(a, w[i], w[i + 1]);
    return a;
}
static sp::Plan P(const std::vector<sp::Act>& a, uint32_t first, const sp::Cfg& c, const float* clip = nullptr) { return sp::MakePlan(a.data(), sp::Walk(a.data(), (int)a.size(), first), c, FPS, clip); }
static bool Near(float a, float b) { return fabsf(a - b) < 0.6f; }

static void Plans() {
    const sp::Cfg c;
    // several hits: from the end of the hit before the last one, 150 ms before the last one it closes
    std::vector<sp::Act> a = {Mk(1, 0xFFFF, {}), Mk(0xC53, 1, {40, 50, 100, 110, 200, 210})};
    sp::Plan p = P(a, 0xC53, c);
    CHECK(p.kase == sp::SEVERAL && p.hits == 3 && p.piece == 0 && Near(p.open, 110) && Near(p.aimF, 200) && p.slow == 1 && p.windowMs == 750);
    // under 500 ms between the last two: one hit earlier
    a[1] = Mk(0xC53, 1, {40, 50, 100, 110, 140, 150}); p = P(a, 0xC53, c); CHECK(p.kase == sp::SEVERAL && Near(p.open, 50) && Near(p.aimF, 140) && p.windowMs == 750);
    // one hit: from 250 ms on
    a[1] = Mk(0xC53, 1, {90, 95}); p = P(a, 0xC53, c); CHECK(p.kase == sp::ONE && Near(p.open, 25) && Near(p.aimF, 90) && p.windowMs == 500 && p.slow == 1);
    // room only when it opens before the 250 ms
    a[1] = Mk(0xC53, 1, {55, 60}); p = P(a, 0xC53, c); CHECK(p.kase == sp::ONE && Near(p.open, 5) && p.slow == 1 && p.windowMs == 350);
    // too early even then: slowed so far that 350 ms are left, never below 40 %
    a[1] = Mk(0xC53, 1, {40, 45}); p = P(a, 0xC53, c); CHECK(p.kase == sp::SHORT && p.open == 0 && Near(p.slow * 100, 80) && p.windowMs >= 349 && p.windowMs <= 351);
    a[1] = Mk(0xC53, 1, {4, 9}); p = P(a, 0xC53, c); CHECK(p.kase == sp::SHORT && Near(p.slow * 100, 40) && p.windowMs == 0);
    // a stream: before its last third
    a[1] = Mk(0xC53, 1, {60, 66, 75, 80, 90, 96, 105, 110, 120, 150}); p = P(a, 0xC53, c); CHECK(p.kase == sp::STREAM && Near(p.aim, 120) && Near(p.open, 55) && p.windowMs == 500);
    a[1] = Mk(0xC53, 1, {60, 180}); p = P(a, 0xC53, c); CHECK(p.kase == sp::STREAM && Near(p.aim, 140));
    // no hit at all: only once the clip's length is known, before its last third
    a[1] = Mk(0xC53, 1, {}); p = P(a, 0xC53, c); CHECK(p.kase == sp::UNKNOWN && p.piece < 0);
    const float len[1] = {300}; p = P(a, 0xC53, c, len); CHECK(p.kase == sp::UNKNOWN && p.piece == 0 && Near(p.aimF, 200) && Near(p.open, 150) && p.windowMs == 350);
}
static void Strings() {
    const sp::Cfg c;
    // the last hit is in the second piece, the first one's clip goes on after its hit
    std::vector<sp::Act> a = {Mk(1, 0xFFFF, {}), Mk(0xC53, 0xC54, {40, 50}), Mk(0xC54, 1, {30, 35})};
    const sp::Chain r = sp::Walk(a.data(), 3, 0xC53); CHECK(r.n == 2 && r.hits == 2);
    sp::Plan p = P(a, 0xC53, c); CHECK(p.piece == 1 && Near(p.aimF, 30) && !p.exact[0] && p.Left(0, 45) > 1e8f && Near(p.Left(1, 10), 20));
    const float clip[2] = {120, 0}; p = P(a, 0xC53, c, clip); CHECK(p.exact[0] && Near(p.aim, 150) && Near(p.Left(0, 100), 50) && Near(p.open, 50) && p.windowMs == 850);
    // a hit on the first frame of the last piece: with the clip known the window still closes before it
    a[2] = Mk(0xC54, 1, {0, 5}); p = P(a, 0xC53, c, clip); sp::Window w; bool open = false; float closed = -1;
    for (float f = 0; f < 120 && closed < 0; ++f) { const int e = w.Tick(p, 0, f, FPS, 1, c); if (e > 0) open = true; if (e < 0) closed = f; }
    CHECK(open && Near(closed, 105));
    // another action than expected: what was seen stays, then on from there
    std::vector<sp::Act> b = {Mk(1, 0xFFFF, {}), Mk(0xC53, 0xC54, {40, 50}), Mk(0xC54, 1, {30, 35}), Mk(0xC60, 1, {80, 90})};
    const sp::Chain j = sp::Rejoin(b.data(), 4, sp::Walk(b.data(), 4, 0xC53), 0, 0xC60); CHECK(j.n == 2 && sp::At(b.data(), j, 0xC53) == 0 && sp::At(b.data(), j, 0xC60) == 1 && sp::At(b.data(), j, 0xC54) < 0);
    // an endless link ends
    b[1].next = 0xC54; b[2].next = 0xC53; CHECK(sp::Walk(b.data(), 4, 0xC53).n == 2);
    // hits are the same in every use: the plan depends on nothing but the rows
    for (int i = 0; i < 100; ++i) { const sp::Plan q = P(a, 0xC53, c, clip); if (memcmp(&q.open, &p.open, 8) || q.windowMs != p.windowMs || q.piece != p.piece) { CHECK(!"the same"); break; } }
}
static void Windows() {
    const sp::Cfg c; const std::vector<sp::Act> a = {Mk(1, 0xFFFF, {}), Mk(0xC53, 1, {40, 50, 200, 210})}; const sp::Plan p = P(a, 0xC53, c);
    sp::Window w; int opens = 0, closes = 0; float o = 0, cl = 0;
    for (float f = 0; f < 260; ++f) { const int e = w.Tick(p, 0, f, FPS, 1, c); if (e > 0) { ++opens; o = f; } if (e < 0) { ++closes; cl = f; } CHECK(w.open == (opens && !closes)); }
    CHECK(opens == 1 && closes == 1 && Near(o, 50) && Near(cl, 185));
    // slowed: the closing time is real time
    sp::Window s; for (float f = 0; f < 260; ++f) if (s.Tick(p, 0, f, FPS, 0.5f, c) < 0) cl = f;
    CHECK(cl >= 192 && cl <= 193);
    // past the hit already, or no plan: never opens
    sp::Window l; CHECK(l.Tick(p, 1, 0, FPS, 1, c) == 0 && !l.open && l.closed); sp::Window n; CHECK(n.Tick(sp::Plan{}, 0, 100, FPS, 1, c) == 0 && !n.open);
    // the press: only in the window, once, by the style of that moment; unknown = Samurai
    CHECK(sp::OnPress(sp::NONE, false, 0) == sp::NONE && sp::OnPress(sp::NONE, true, 0) == sp::SAMURAI && sp::OnPress(sp::NONE, true, 1) == sp::NINJA && sp::OnPress(sp::NONE, true, -1) == sp::SAMURAI);
    CHECK(sp::OnPress(sp::SAMURAI, true, 1) == sp::NONE && sp::OnPress(sp::NINJA, true, 0) == sp::NONE);
}
static void Holds() {  // 60 and 30 ticks a second, pressed early and late: the hit comes 350 ms later, smooth, never a stop
    for (float dt : {1 / 60.f, 1 / 30.f, 1 / 120.f}) for (float left0 : {0.7f, 0.4f, 0.2f}) {
        sp::Hold h; float left = left0, t = 0, was = 1, jump = 0, least = 1;
        while (left > 0 && t < 5) { const float r = h.Tick(dt, left, 0.35f); if (fabsf(r - was) > jump) jump = fabsf(r - was); if (r < least) least = r; was = r; left -= dt * r; t += dt; }
        CHECK(t - left0 > 0.27f && t - left0 < 0.42f && least >= 0.29f && jump < 0.45f);
    }
    sp::Hold h; CHECK(h.Tick(0.016f, 0, 0.35f) == 1);
}
static void Light() {
    CHECK(sp::Glow(false, sp::NONE, -1, -1, -1, 0) == 0 && sp::Glow(true, sp::NONE, 0, -1, -1, 1) > 0 && sp::Glow(true, sp::NONE, 0.5f, -1, -1, 1) == 1);
    CHECK(sp::Glow(false, sp::NONE, 2, -1, -1, 1) == 0 && sp::Glow(false, sp::NINJA, 2, 0, -1, 1) == 0);  // closed or Ninja: gone at once
    float was = 0; for (float t = 0; t <= 1.f; t += 0.05f) { const float s = sp::Glow(true, sp::SAMURAI, 1, t, -1, 1 - t); CHECK(s > was); was = s; } CHECK(was <= 3.01f);
    CHECK(sp::Glow(true, sp::SAMURAI, 1, 1, 0, 0) == 5 && sp::Glow(true, sp::SAMURAI, 1, 1, 0.31f, 0) == 0 && sp::Glow(false, sp::NONE, 1, -1, 0.1f, 0) == 0);
    float v[3]; sp::Rgb("FF8000", 0, v); CHECK(v[0] == 1 && fabsf(v[1] - 128 / 255.f) < 1e-4f && v[2] == 0);
    for (const char* bad : {"", "FF80", "GG0000", "FF80001"}) { sp::Rgb(bad, 0x0000FF, v); CHECK(v[0] == 0 && v[2] == 1); }
}
static void Spots() {
    const sp::P3 y{0, 0, 0}, e{100, 0, 0}; const sp::P3 s = sp::Spot(y, &e, 0, 200); CHECK(Near(s.x, -200) && Near(s.z, 0));
    float least = 1e9f; for (int k = 0; k < 8; ++k) { const sp::P3 q = sp::Spot(y, &e, k, 200); CHECK(Near(sp::Flat(q, y), 200) && sp::Flat(q, e) <= sp::Flat(s, e) + 0.1f); for (int m = 0; m < k; ++m) { const float d = sp::Flat(q, sp::Spot(y, &e, m, 200)); if (d < least) least = d; } }
    CHECK(least > 100);
}
int main() {
    Plans(); Strings(); Windows(); Holds(); Light(); Spots();
    printf("second_press_test: %d checks, %d failed\n", g_n, g_bad);
    return g_bad != 0;
}
