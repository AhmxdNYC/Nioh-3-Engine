// ct_ghost_test.cpp - the ghost's poses: kept, cut, written, refused, turned, and given to another skeleton. Built and run by ../build.bat.
#include <stdio.h>
#include <vector>
#include "../ct_ghost_calc.h"
static int g_fail, g_checks;
#define CHECK(c) do { ++g_checks; if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); ++g_fail; } } while (0)
static bool Near(float a, float b, float e = .03f) { return fabsf(a - b) < e; }
static bool NearQ(const float* a, const float* b) { return fabsf(fabsf(a[0] * b[0] + a[1] * b[1] + a[2] * b[2] + a[3] * b[3]) - 1) < 1e-3f; }
static void Axis(float x, float y, float z, float a, float* q) { const float n = 1 / sqrtf(x * x + y * y + z * z), s = sinf(a / 2) * n; q[0] = x * s; q[1] = y * s; q[2] = z * s; q[3] = cosf(a / 2); }
enum { N = 6 };  // root, hip, chest, arm, hand, leg
static const int kParent[N] = {-1, 0, 1, 2, 3, 1};
static const int16_t kMap[8] = {0, 1, 2, -1, 3, 4, 5, -1};
static void Pose(CgLocal* p, float t) {
    for (int i = 0; i < N; ++i) { p[i].parent = kParent[i]; for (float& s : p[i].scale) s = 1; Axis(1, .3f * i, .5f, t * (.4f + .2f * i), p[i].q); p[i].p[0] = 5.f * i; p[i].p[1] = 20.f + i; p[i].p[2] = -3; p[i].p[3] = 1; }
}
static CgXf At(float t) { CgXf x = {{100 + 30 * t, 7, -50}, {0, 0, 0, 1}, {1, 1, 1}}; Axis(0, 1, 0, .5f * t, x.q); return x; }
static CgClip c, d; static CgPose o;
int main() {
    c.cap = d.cap = 1 << 20; c.data = (uint8_t*)calloc(1, c.cap); d.data = (uint8_t*)calloc(1, d.cap);
    CgLocal p[N]; Pose(p, 0);
    CHECK(sizeof(CgLocal) == 0x30 && sizeof(CgBone) == 14);
    CHECK(CgTrackOf(&c.t[0], kMap, 8, p, N) && CgTrackOf(&c.t[1], kMap, 3, p, 3)); c.t[0].slot = 0; c.t[1].slot = 3; c.tracks = 2; c.frameBytes = CgFrameBytes(&c); c.key = 77;
    CHECK(CgSame(&c.t[0], kMap, 8, N) && !CgSame(&c.t[0], kMap, 7, N) && !CgSame(&c.t[1], kMap, 8, N));
    { CgTrack t; int16_t m[2] = {0, 9}; CHECK(!CgTrackOf(&t, m, 2, p, N)); CgLocal q[N]; Pose(q, 0); q[2].parent = 4; CHECK(!CgTrackOf(&t, kMap, 8, q, N)); CHECK(!CgTrackOf(&t, kMap, 8, p, CG_BONES + 1)); }
    for (int i = 0; i < 40; ++i) {
        const float t = (float)i * .033f; Pose(p, t); const int f = CgNext(&c, 1000 + i * 33); CHECK(f == i); const CgXf at = At(t);
        CHECK(CgPut(CgPart(&c, CgFrame(&c, f), 0), &at, p, N)); if (i < 20) CHECK(CgPut(CgPart(&c, CgFrame(&c, f), 1), &at, p, 3));  // the weapon goes away half way
    }
    CHECK(CgNext(&c, 1000) == -1 && !c.full);
    // what was put in comes out, also between two poses
    for (float t : {0.f, .33f, .5f, 1.1f}) {
        Pose(p, t); const CgXf at = At(t); CHECK(CgAt(&c, 0, 1000 + t * 1000, &o)); CHECK(Near(o.at.p[0], at.p[0]) && NearQ(o.at.q, at.q));
        for (int i = 0; i < N; ++i) CHECK(NearQ(o.q[i], p[i].q) && Near(o.p[i][0], p[i].p[0]) && Near(o.p[i][1], p[i].p[1]));
    }
    CHECK(CgAt(&c, 1, 1300, &o) && !CgAt(&c, 1, 1900, &o) && CgAt(&c, 0, -9e9, &o) && Near(o.at.p[0], 100) && CgAt(&c, 0, 9e9, &o) && Near(o.at.p[0], At(39 * .033f).p[0]) && !CgAt(&c, 2, 1300, &o));
    // a bone's place in the world: by hand, and the same after the whole thing was moved and turned
    CHECK(CgAt(&c, 0, 1500, &o));
    { CgXf w, by = o.at; for (int b : {0, 1, 2, 3, 4}) { CgXf l; for (int k = 0; k < 3; ++k) { l.p[k] = o.p[b][k]; l.s[k] = 1; } memcpy(l.q, o.q[b], 16); CgUnder(&by, &l, &by); } CgWorld(&c.t[0], &o, 4, &w); CHECK(Near(w.p[0], by.p[0]) && Near(w.p[2], by.p[2]) && NearQ(w.q, by.q));
      CgMove m = {{100, 7, -50}, {900, 10, 40}, 1.2f}; CgXf root = o.at, hand = w; CgMoved(&m, &root); CgMoved(&m, &hand); CgPose q = o; q.at = root; CgXf w2; CgWorld(&c.t[0], &q, 4, &w2); CHECK(Near(w2.p[0], hand.p[0], .1f) && Near(w2.p[1], hand.p[1], .1f) && Near(w2.p[2], hand.p[2], .1f) && NearQ(w2.q, hand.q));
      CgXf s = At(0); CHECK(Near(CgYaw(s.q), 0)); CgMoved(&m, &s); CHECK(Near(s.p[0], 900) && Near(s.p[2], 40) && Near(CgYaw(s.q), 1.2f)); }
    { float q[4], v[3] = {0, 0, 1}, r[3]; Axis(0, 1, 0, .7f, q); CgTurn(q, v, r); CHECK(Near(r[0], sinf(.7f)) && Near(r[2], cosf(.7f))); CHECK(Near(CgYaw(q), .7f)); }  // as the game's stick: x = sin, z = cos
    // another skeleton with the same joints in another order, and a bone of its own
    { const int16_t map[8] = {-1, -1, 1, 2, 3, 0, -1, -1}; CgLocal h[4]; memset(h, 0, sizeof h); h[2].p[0] = 99; const int up = CgSpread(&c.t[0], &o, map, 8, h, 4, 0);
      CHECK(up == 1 && !memcmp(h[1].q, o.q[2], 16) && !memcmp(h[3].q, o.q[3], 16) && !memcmp(h[0].q, o.q[4], 16) && h[2].p[0] == 99 && h[1].p[0] == o.p[2][0]);
      const int16_t whole[8] = {0, 1, 2, -1, 3, 4, 5, -1}; CgLocal b[N]; CHECK(CgSpread(&c.t[0], &o, whole, 8, b, N, 0) == 0 && !memcmp(b[0].q, o.q[0], 16)); const int16_t none[2] = {-1, -1}; CHECK(CgSpread(&c.t[0], &o, none, 2, b, N, 0) == CG_ALONE);
      const int16_t wild[8] = {0, 500, 2, 0, 0, 0, 0, 0}; CgSpread(&c.t[0], &o, wild, 8, b, N, 0); }
    // a piece of clothing keeps its own root; one that stands elsewhere, or shares no joint with the body, is known
    { const int16_t root[8] = {0, -1, 1, 2, -1, -1, -1, -1}; CgLocal h[3]; memset(h, 0, sizeof h); h[0].p[0] = 77; CHECK(CgSpread(&c.t[0], &o, root, 8, h, 3, 1) == 1 && h[0].p[0] == 77 && h[1].p[0] == o.p[2][0]); CHECK(CgSpread(&c.t[0], &o, root, 8, nullptr, 3, 1) == 1);
      static CgTrack t; static CgPose q; Pose(p, .5f); CgXf at = At(.5f), w; CHECK(CgPoseOf(&t, &q, &at, kMap, 8, p, N)); CgWorld(&t, &q, 1, &w); CHECK(CgGap(&t, &q, root, 8, 3, &w) < .01f); w.p[2] += 50; CHECK(Near(CgGap(&t, &q, root, 8, 3, &w), 50));
      const int16_t own[8] = {0, -1, -1, -1, -1, -1, -1, -1}; CHECK(CgGap(&t, &q, own, 8, 1, &w) < 0); w.p[0] = NAN; CHECK(CgGap(&t, &q, root, 8, 3, &w) < 0); at.p[0] = NAN; CHECK(!CgPoseOf(&t, &q, &at, kMap, 8, p, N)); }
    // a weapon he draws later: the poses before stay as they are, it was not there in them
    { static CgClip g; g.cap = 1 << 16; g.data = (uint8_t*)malloc(g.cap); memset(g.data, 0xEE, g.cap); g.tracks = 0; Pose(p, 0); CHECK(CgAdd(&g, 0, kMap, 8, p, N) && g.tracks == 1 && g.frameBytes == CgFrameBytes(&g));
      std::vector<uint8_t> was; for (int i = 0; i < 9; ++i) { Pose(p, i * .1f); const CgXf at = At(i * .1f); const int f = CgNext(&g, i * 40); CHECK(CgPut(CgPart(&g, CgFrame(&g, f), 0), &at, p, N)); was.insert(was.end(), CgFrame(&g, f), CgFrame(&g, f) + g.frameBytes); }
      const uint32_t fb = g.frameBytes; CHECK(CgAdd(&g, 2, kMap, 3, p, 3) && g.tracks == 2 && g.t[1].slot == 2 && g.frameBytes == CgFrameBytes(&g)); for (int i = 0; i < 9; ++i) CHECK(!memcmp(CgFrame(&g, i), &was[(size_t)i * fb], fb) && !CgAt(&g, 1, i * 40, &o));
      const CgXf at = At(1); CHECK(CgPut(CgPart(&g, CgFrame(&g, CgNext(&g, 400)), 1), &at, p, 3) && CgAt(&g, 1, 400, &o) && !CgAt(&g, 1, 399, &o)); for (int k = 3; k <= CG_TRACKS; ++k) CHECK(CgAdd(&g, k, kMap, 3, p, 3)); CHECK(!CgAdd(&g, 10, kMap, 3, p, 3)); g.tracks = 2; g.frameBytes = CgFrameBytes(&g); g.cap = g.frameBytes * 11; CHECK(!CgAdd(&g, 4, kMap, 3, p, 3)); CHECK(CgAt(&c, 0, 1500, &o)); }
    // cut to the trial, written and read again
    // his actions: in the order of time, and after the cut first the one he was in then
    CHECK(CgActAdd(&c, -90000, 5) && CgActAdd(&c, 900, 6) && CgActAdd(&c, 1100, 7) && !CgActAdd(&c, 1099, 8) && CgActAdd(&c, 1300, 8) && CgActAdd(&c, 1300, 9) && CgActAdd(&c, 2001, 10) && c.acts == 6);
    CgCut(&c, 1100, 2000, 1200); CHECK(c.acts == 3 && c.a[0].ms == -100 && c.a[0].act == 7 && c.a[1].ms == 100 && c.a[1].act == 8 && c.a[2].act == 9); CHECK(CgActsDue(&c, -101) == 0 && CgActsDue(&c, -100) == 1 && CgActsDue(&c, 99.9) == 1 && CgActsDue(&c, 100) == 3 && CgActsDue(&c, 1e9) == 3);
    { static CgClip e; e.acts = 0; CHECK(CgActAdd(&e, 5, 1)); CgCut(&e, 10, 20, 10); CHECK(e.acts == 1 && e.a[0].ms == 0 && e.a[0].act == 1); CgCut(&e, 10, 20, 0); CHECK(e.acts == 1 && e.a[0].ms == 10); while (CgActAdd(&e, 11, 2)) {} CHECK(e.acts == CG_ACTS); }
    CHECK(c.frames == 27 && CgTime(&c, 0) == -68 && CgAt(&c, 0, 300, &o)); { const CgXf at = At(.5f); CHECK(Near(o.at.p[0], at.p[0])); }
    std::vector<uint8_t> f(CgFileBytes(&c)); CHECK(CgWrite(&c, f.data()) == f.size());
    CHECK(CgRead(&d, f.data(), f.size()) && d.key == 77 && d.acts == 3 && !memcmp(d.a, c.a, 3 * sizeof(CgAct)) && d.frames == 27 && d.tracks == 2 && d.t[1].n == 3 && d.t[1].slot == 3 && !memcmp(d.data, c.data, (size_t)c.frames * c.frameBytes) && !memcmp(d.t[0].map, c.t[0].map, 16));
    // anything wrong in it: refused, and nothing read outside
    for (size_t n = 0; n < f.size(); n += n < 400 ? 1 : 97) { std::vector<uint8_t> s(f.begin(), f.begin() + (ptrdiff_t)n); CHECK(!CgRead(&d, s.data(), n)); }
    { uint32_t r = 7; int in = 0; for (int i = 0; i < 4000; ++i) { std::vector<uint8_t> s = f; for (int k = 0; k < 3; ++k) { r = r * 1664525u + 1013904223u; s[(r >> 8) % (i & 1 ? 200 : s.size() - 4)] = (uint8_t)(r >> 3); } const uint32_t h = CgSum(s.data(), s.size() - 4); memcpy(&s[s.size() - 4], &h, 4);
        if (CgRead(&d, s.data(), s.size())) { ++in; for (int t = -100; t < 1000; t += 90) for (int k = 0; k < d.tracks; ++k) if (CgAt(&d, k, t, &o)) { CgXf w; CgWorld(&d.t[k], &o, d.t[k].n - 1, &w); CgLocal b[N]; CgSpread(&d.t[k], &o, kMap, 8, b, N, 0); } } } CHECK(in > 100); }
    { std::vector<uint8_t> s = f; CHECK(!memcmp(s.data(), "CTGHOST3", 8)); s[7] = '1'; const uint32_t h = CgSum(s.data(), s.size() - 4); memcpy(&s[s.size() - 4], &h, 4); CHECK(!CgRead(&d, s.data(), s.size())); }  // another version: no ghost here
    // one of before the actions is read, and has none; times that go back or a wrong number of them: refused
    { size_t at = sizeof(CgHead); for (int i = 0; i < c.tracks; ++i) at += 12 + (size_t)c.t[i].joints * 2 + (size_t)c.t[i].n * 14; const auto sum = [](std::vector<uint8_t>& s) { const uint32_t h = CgSum(s.data(), s.size() - 4); memcpy(&s[s.size() - 4], &h, 4); };
      std::vector<uint8_t> s = f; s.erase(s.begin() + (ptrdiff_t)at, s.begin() + (ptrdiff_t)at + 4 + 3 * 8); s[7] = '2'; sum(s); CHECK(CgRead(&d, s.data(), s.size()) && !d.acts && d.frames == 27); s[7] = '3'; sum(s); CHECK(!CgRead(&d, s.data(), s.size()));
      for (int k = 0; k < 5; ++k) { s = f; const int32_t v[5] = {200, -5001, 2, 4, CG_ACTS + 1}; memcpy(&s[at + (k < 2 ? 4 : 0)], &v[k], 4); sum(s); CHECK(!CgRead(&d, s.data(), s.size()) && !d.acts); } }
    { std::vector<uint8_t> s(CG_BYTES_MAX + 1u, 0); memcpy(s.data(), f.data(), f.size()); CHECK(!CgRead(&d, s.data(), s.size())); }  // too big
    d.cap = 100; CHECK(!CgRead(&d, f.data(), f.size()));
    // too far away or no number: not kept
    { CgLocal q[N]; Pose(q, 0); q[3].p[1] = 700; CgXf at = At(0); uint8_t* k = CgPart(&c, CgFrame(&c, 0), 0); CHECK(!CgPut(k, &at, q, N)); q[3].p[1] = NAN; CHECK(!CgPut(k, &at, q, N)); Pose(q, 0); at.q[0] = NAN; CHECK(!CgPut(k, &at, q, N)); }
    c.frames = 0; c.cap = c.frameBytes * 3; CHECK(CgNext(&c, 1) == 0 && CgNext(&c, 2) == 1 && CgNext(&c, 3) == 2 && CgNext(&c, 4) == -1 && c.full);
    // belongs to its trial: the title does not matter, a time does
    { static CtTrial t; t.n = 2; t.s[1].wait = 500; const uint32_t k = CgKey(&t); strcpy(t.title, "x"); CHECK(CgKey(&t) == k); t.s[1].wait = 501; CHECK(CgKey(&t) != k); }
    printf("ct_ghost_test: %d checks, %d failed\n", g_checks, g_fail);
    return g_fail != 0;
}
