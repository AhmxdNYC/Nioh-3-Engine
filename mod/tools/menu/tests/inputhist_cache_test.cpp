// inputhist_cache_test.cpp - #189943 InputHistCache: the input history panel's quads depend only on the Layout key
// (inputhist_draw.h Prepare), so osd.cpp may replay the last frame's quads while the key is unchanged.
// Checks: (1) same key -> byte-identical quad stream; (2) every visible change (new input, frames-held number, side, position,
// rows, skin, press colour) changes the key; (3) an idle panel (all rows at the 99-frame cap) keeps its key; (4) quad count.
// cl /nologo /EHsc /std:c++17 /W4 /Isrc tests\inputhist_cache_test.cpp
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>
#include "../../../overlay/osd.h"
struct Q { float x, y, w, h, a, b, c, d; uint32_t col; int kind; };
static std::vector<Q> g_q;
namespace osd {
void DrawRect(float x, float y, float w, float h, uint32_t abgr) { g_q.push_back({x, y, w, h, 0, 0, 0, 0, abgr, 1}); }
float DrawText(float x, float y, const char* t, uint32_t c, float s) { g_q.push_back({x, y, s, (float)strlen(t), 0, 0, 0, 0, c, 2}); return x + 1; }
void DrawSprite(float x, float y, float w, float h, float u0, float v0, float u1, float v1, uint32_t c) { g_q.push_back({x, y, w, h, u0, v0, u1, v1, c, 3}); }
}  // namespace osd
#include "../../../overlay/inputhist_draw.h"

static int fails = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++fails; } } while (0)

static uint64_t KeyAt(unsigned W, unsigned H, float x, float y, bool right, uint64_t now, int style, std::vector<Q>* out = nullptr) {
    inputhist_draw::Layout L;
    inputhist_draw::Prepare(L, W, H, x, y, right, now, style);
    if (out) {
        g_q.clear();
        inputhist_draw::Emit(L, style);
        *out = g_q;
    }
    return L.key;
}
static bool Same(const std::vector<Q>& a, const std::vector<Q>& b) {
    return a.size() == b.size() && (a.empty() || !memcmp(a.data(), b.data(), a.size() * sizeof(Q)));
}

int main() {
    using namespace inputhist;
    g_rows = 20;
    Push(0, 0, 0, 0, 0, 1000);
    Push(0x1000, 0, 0, 0, 0, 1500);           // A
    Push(0x1000 | 0x0200, 0, 0, 0, 0, 1700);  // A + RB
    Push(0x0001, 0, 0, 255, 0, 2000);         // d-pad up + LT
    Push(0x4000 | 0x0040, 20000, 20000, 0, 0, 2200);  // X + L3, stick UR

    // (1) same key -> identical quads; and Draw() (the old entry point) emits the same stream
    std::vector<Q> a, b;
    const uint64_t k1 = KeyAt(2560, 1440, 20, 60, false, 2300, 0, &a);
    const uint64_t k2 = KeyAt(2560, 1440, 20, 60, false, 2300, 0, &b);
    CHECK(k1 == k2 && Same(a, b));
    g_q.clear();
    inputhist_draw::Draw(2560, 1440, 20, 60, false, 2300, 0);
    CHECK(Same(a, g_q));
    printf("panel quads per frame (2560x1440, 5 rows): %zu\n", a.size());
    CHECK(a.size() > 100);

    // (2) every visible change changes the key
    CHECK(KeyAt(2560, 1440, 20, 60, false, 2320, 0) != k1);  // top row frames-held 5 -> 7 (60 Hz frames)
    CHECK(KeyAt(2560, 1440, 20, 61, false, 2300, 0) != k1);  // position
    CHECK(KeyAt(2560, 1440, 2540, 60, true, 2300, 0) != k1); // side
    CHECK(KeyAt(1920, 1080, 20, 60, false, 2300, 0) != k1);  // screen size
    CHECK(KeyAt(2560, 1440, 20, 60, false, 2300, 1) != k1);  // skin
    padviz::g_pressRGB = 0x00FF0000u;
    CHECK(KeyAt(2560, 1440, 20, 60, false, 2300, 0) != k1);  // press colour
    padviz::g_pressRGB = 0x00FFFFFFu;
    g_rows = 12;
    CHECK(KeyAt(2560, 1440, 20, 60, false, 2300, 0) != k1);  // rows
    g_rows = 20;
    CHECK(KeyAt(2560, 1440, 20, 60, false, 2300, 0) == k1);
    Push(0, 0, 0, 0, 0, 2301);  // new input
    const uint64_t k3 = KeyAt(2560, 1440, 20, 60, false, 2310, 0);
    CHECK(k3 != k1);
    // a frames value is in the drawn stream: key differs <=> quads differ for the top-row count change
    std::vector<Q> c, d;
    KeyAt(2560, 1440, 20, 60, false, 2310, 0, &c);
    KeyAt(2560, 1440, 20, 60, false, 2600, 0, &d);
    CHECK(!Same(c, d));

    // (3) idle: once the top row passes 99 frames (1.65 s) the key holds still, so every later frame replays
    const uint64_t i1 = KeyAt(2560, 1440, 20, 60, false, 2301 + 1700, 0, &c);
    const uint64_t i2 = KeyAt(2560, 1440, 20, 60, false, 2301 + 60000, 0, &d);
    CHECK(i1 == i2 && Same(c, d));

    printf(fails ? "inputhist_cache_test: %d FAILED\n" : "inputhist_cache_test: ALL PASSED\n", fails);
    return fails ? 1 : 0;
}
