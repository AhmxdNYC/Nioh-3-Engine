// clothsolve_harness.cpp - CLS: calls the game's own cloth functions, stock and with the caves, on random bodies and compares every byte they
// write. Built and run by run_clothsolve_harness.py. Not a game test.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <random>
#include <vector>

extern "C" {
extern uint32_t cls_enable;
extern uint64_t cls_distResume, cls_distExit, cls_bendResume, cls_bendExit, cls_boxResume, cls_boxExit;
void caveClsDistance();
void caveClsBend();
void caveClsBox();
}

namespace {
int g_fail = 0;
int g_differ[3][2][2];  // pass (distance, bend, box), CLS off / on, body flag 2 off / on
#define CHECK(c) do { if (!(c)) { if (g_fail++ < 10) printf("FAILED line %d: %s\n", __LINE__, #c); } } while (0)

using Solve = void (*)(void* body);
using Box = void (*)(const float* points, uint32_t n, float* corner, float* largest, float* half);
struct Game { Solve distance, bend; Box box; };

Game Load(const char* path, const uint32_t* v, bool patched) {
    FILE* f = nullptr;
    if (fopen_s(&f, path, "rb") || !f) exit(2);
    _fseeki64(f, 0, SEEK_END);
    const size_t n = (size_t)_ftelli64(f);
    rewind(f);
    uint8_t* m = (uint8_t*)VirtualAlloc(nullptr, n + 0x1000, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    if (!m || fread(m, 1, n, f) != n) exit(2);
    fclose(f);
    if (patched) {
        uint8_t* thunk = m + ((n + 63) & ~(size_t)63);
        auto put = [&](uint32_t at, void (*cave)(), int len) {
            uint8_t* s = m + at;
            const void* to = (const void*)cave;
            memcpy(thunk, "\xFF\x25\0\0\0\0", 6);
            memcpy(thunk + 6, &to, 8);
            const int32_t rel = (int32_t)(thunk - (s + 5));
            memset(s, 0x90, len);
            s[0] = 0xE9;
            memcpy(s + 1, &rel, 4);
            thunk += 16;
        };
        put(v[0], &caveClsDistance, 9);
        put(v[1], &caveClsBend, 6);
        put(v[2], &caveClsBox, 6);
        cls_distResume = (uint64_t)(m + v[0] + 9);
        cls_distExit = (uint64_t)(m + v[0] + 0x1E3);
        cls_bendResume = (uint64_t)(m + v[1] + 6);
        cls_bendExit = (uint64_t)(m + v[1] + 0x2DF);
        cls_boxResume = (uint64_t)(m + v[2] + 6);
        cls_boxExit = (uint64_t)(m + v[2] + 0x55);
    }
    return {(Solve)(m + v[3]), (Solve)(m + v[4]), (Box)(m + v[5])};
}

struct Distance { uint16_t a, b; float moveA, moveB, rest; uint16_t flags; int16_t kind; };
struct Bend { uint16_t a, b, c, flags; float moveA, moveB, moveC, rest; };

// two points whose squared distance is exactly the largest one the game still treats as "no direction"
bool Tiny(float& x, float& y) {
    const float want = 1.1920929e-05f;
    for (int i = 0; i < 4000000; ++i) {
        x = 0.0001f + i * 8e-10f;
        y = sqrtf(want - x * x);
        if (y * y + x * x == want) return true;
    }
    return false;
}

struct Body {
    alignas(16) uint8_t obj[0x600] = {};
    std::vector<float> points;
    std::vector<uint32_t> movable;
    std::vector<Distance> dist;
    std::vector<Bend> bend;
    template <class T> void Put(size_t at, T v) { memcpy(obj + at, &v, sizeof v); }

    // odd: with infinite, not-a-number, huge and equal points
    Body(uint32_t seed, uint32_t nPoints, uint32_t nCons, bool odd) {
        std::mt19937 r(seed);
        auto rnd = [&](uint32_t n) { return (uint32_t)(r() % n); };
        auto real = [&](float lo, float hi) { return lo + (hi - lo) * (float)(r() >> 8) / 16777216.0f; };
        points.resize(4 * (size_t)nPoints);
        for (float& p : points) p = real(-3, 3);
        for (uint32_t i = 0; i < nPoints; ++i) points[4 * i + 3] = rnd(4) ? 1.0f : real(0, 2);
        movable.resize(nPoints);
        for (uint32_t& m : movable) m = rnd(5) != 0;
        if (odd) {
            static float x, y;
            static const bool have = Tiny(x, y);
            for (uint32_t i = 0; i + 1 < nPoints; i += 2) {
                float *p = &points[4 * i], *q = p + 4;
                switch (rnd(9)) {
                case 0: memcpy(q, p, 16); break;
                case 1: p[rnd(4)] = std::numeric_limits<float>::infinity(); break;
                case 2: p[rnd(4)] = std::numeric_limits<float>::quiet_NaN(); break;
                case 3: p[rnd(4)] = real(-1, 1) * 3e38f; break;
                case 4: if (have) { memset(p, 0, 32); p[0] = x; p[1] = y; } break;
                case 5: for (int k = 0; k < 4; ++k) p[k] = real(-1, 1) * 1e-3f, q[k] = real(-1, 1) * 1e-3f; break;
                case 6: p[rnd(4)] = -0.0f; q[rnd(4)] = 0.0f; break;
                case 7: for (int k = 0; k < 4; ++k) p[k] = real(-1, 1) * 1e-21f, q[k] = 0; break;
                }
            }
        }
        for (uint32_t i = 0; i < nCons; ++i) {
            const uint32_t a = rnd(nPoints), near2 = a ^ 1;
            const uint16_t pa = (uint16_t)a, pb = (uint16_t)(rnd(2) && near2 < nPoints ? near2 : rnd(nPoints));
            dist.push_back({pa, pb, real(-1, 0), real(0, 1), odd && !rnd(6) ? 0.0f : real(0, 2), (uint16_t)rnd(8), (int16_t)rnd(4)});
            bend.push_back({pa, pb, (uint16_t)rnd(nPoints), (uint16_t)rnd(16), real(-1, 1), real(-1, 1), real(-1, 1), odd && !rnd(6) ? 0.0f : real(0, 2)});
        }
        Put(0x198, rnd(3) ? 0u : 2u);
        Put(0x1B8, nCons); Put(0x1BC, nCons);
        for (size_t at : {0x218, 0x21C, 0x220, 0x224}) Put(at, rnd(4) ? real(0, 1) : rnd(2) ? 0.0f : real(-1, 2));
        Put(0x284, real(0, 0.2f)); Put(0x290, real(0, 2)); Put(0x3E0, real(0.1f, 1));
        Point();
    }
    Body(const Body& o) : points(o.points), movable(o.movable), dist(o.dist), bend(o.bend) { memcpy(obj, o.obj, sizeof obj); Point(); }
    void Point() { Put(0x450, points.data()); Put(0x4B0, dist.data()); Put(0x4B8, bend.data()); Put(0x528, movable.data()); }
};

// every bit; two numbers that are no number count as the same, whatever their payload
bool Same(const float* a, const float* b, size_t n) {
    for (size_t i = 0; i < n; ++i)
        if (memcmp(a + i, b + i, 4) && !(a[i] != a[i] && b[i] != b[i])) return false;
    return true;
}
bool Same(const Body& a, const Body& b) {
    return Same(a.points.data(), b.points.data(), a.points.size()) && a.movable == b.movable && !memcmp(a.obj, b.obj, 0x450) &&
           !memcmp(a.dist.data(), b.dist.data(), a.dist.size() * 20) && !memcmp(a.bend.data(), b.bend.data(), a.bend.size() * 24);
}

// counts a difference and prints the first few of each kind with the numbers
void Compare(int pass, uint32_t on, const Body& start, const std::vector<float>& a, const std::vector<float>& b, bool same) {
    if (same) return;
    ++g_fail;
    const bool flag = start.obj[0x198] != 0;
    if (g_differ[pass][on][flag]++ >= 3) return;
    printf("DIFFERS: %s, CLS %s, flag 2 %s, %zu constraints\n", pass == 0 ? "distance" : pass == 1 ? "bend" : "box", on ? "on" : "off", flag ? "set" : "clear", start.dist.size());
    int shown = 0;
    for (size_t i = 0; i < a.size() && shown < 4; ++i)
        if (!Same(&a[i], &b[i], 1)) { ++shown; printf("  number %zu: game %.9g, ours %.9g\n", i, a[i], b[i]); }
    if (!shown) printf("  all points equal: the body or a table was written\n");
}

template <class F> double Best(int runs, F f) {
    double best = 1e9;
    LARGE_INTEGER q, a, b;
    QueryPerformanceFrequency(&q);
    for (int k = 0; k < runs; ++k) {
        QueryPerformanceCounter(&a);
        f();
        QueryPerformanceCounter(&b);
        const double us = 1e6 * (double)(b.QuadPart - a.QuadPart) / (double)q.QuadPart;
        if (us < best) best = us;
    }
    return best;
}
}  // namespace

int main(int argc, char** argv) {
    if (argc != 8) return 2;
    uint32_t v[6];
    for (int i = 0; i < 6; ++i) v[i] = (uint32_t)strtoul(argv[2 + i], nullptr, 16);
    const Game stock = Load(argv[1], v, false), mine = Load(argv[1], v, true);
    float x, y;
    CHECK(Tiny(x, y));

    size_t moved = 0;
    for (uint32_t on = 0; on < 2; ++on) {
        cls_enable = on;
        for (uint32_t seed = 1; seed <= 60000; ++seed) {
            const uint32_t points = 1 + seed % 61, cons = seed % 97;
            const bool odd = seed % 2 != 0;
            const Body start(seed, points, cons, odd);
            Body a(start), b(start);
            stock.distance(a.obj); mine.distance(b.obj);
            Compare(0, on, start, a.points, b.points, Same(a, b));
            moved += !Same(a.points.data(), start.points.data(), a.points.size());
            Body c(start), d(start);
            stock.bend(c.obj); mine.bend(d.obj);
            Compare(1, on, start, c.points, d.points, Same(c, d));
            moved += !Same(c.points.data(), start.points.data(), c.points.size());
            float ra[12], rb[12];
            memset(ra, 0x55, sizeof ra); memset(rb, 0x55, sizeof rb);
            stock.box(start.points.data(), points, ra, ra + 4, ra + 8);
            mine.box(start.points.data(), points, rb, rb + 4, rb + 8);
            Compare(2, on, start, std::vector<float>(ra, ra + 12), std::vector<float>(rb, rb + 12), Same(ra, rb, 12));
            stock.box(start.points.data(), 0, ra, ra + 4, ra + 8);
            mine.box(start.points.data(), 0, rb, rb + 4, rb + 8);
            CHECK(Same(ra, rb, 12));
        }
    }
    CHECK(moved > 100000);
    for (int p = 0; p < 3; ++p)
        for (int on = 0; on < 2; ++on)
            for (int m = 0; m < 2; ++m)
                if (g_differ[p][on][m]) printf("%s, CLS %s, flag 2 %s: %d bodies differ\n", p == 0 ? "distance" : p == 1 ? "bend" : "box", on ? "on" : "off", m ? "set" : "clear", g_differ[p][on][m]);
    printf("60000 random bodies x (off, on): %zu passes moved points\n", moved);

    const Body still(7, 400, 1200, false);
    float r[12];
    for (const Game* g : {&stock, &mine}) {
        Body w(still);
        const double d = Best(2000, [&] { memcpy(w.points.data(), still.points.data(), still.points.size() * 4); g->distance(w.obj); });
        const double e = Best(2000, [&] { memcpy(w.points.data(), still.points.data(), still.points.size() * 4); g->bend(w.obj); });
        const double x3 = Best(2000, [&] { g->box(still.points.data(), 400, r, r + 4, r + 8); });
        printf("%s: 1200 distance %.2f us, 1200 bend %.2f us, box of 400 points %.2f us\n", g == &stock ? "stock" : "CLS  ", d, e, x3);
    }
    printf(g_fail ? "FAILED: %d\n" : "clothsolve_harness: ALL OK\n", g_fail);
    return g_fail != 0;
}
