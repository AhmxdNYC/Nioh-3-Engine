// rush_picks_draw_test.cpp - draws the pick picture (common/run_cards_draw.h) at three sizes: it fills its place, every card's text is there and fits its
// card, the lit card moves. With a file name: also writes the 1080-line picture over a dark back as a .bmp to look at.
#define _CRT_SECURE_NO_WARNINGS
#include <windows.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
#include "common/tests/boss_run_ident.h"
#include "common/boss_run/bossrush_picks_draw.h"

static int checks = 0, fails = 0;
#define CHECK(c) do { ++checks; if (!(c)) { ++fails; std::printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)
static int Card(const char* key) { for (int i = 0; i < brush::PickCount(); ++i) if (!std::strcmp(brush::PickAt(i).key, key)) return i; return 0; }

int main(int argc, char** argv) {
    PkView v;
    brush::PickRun p; brush::PickStart(p, true, 42810); p.taken[Card("tides")] = p.taken[Card("fasterfoe")] = 1; p.score = 5120; p.fight = 3;
    p.offer[0] = Card("twinsouls"); p.offer[1] = Card("twofaces"); p.offer[2] = Card("fasterfoe");
    for (int i = 0; i < 3; ++i) PkSet(v, i, brush::PickFaceOf(p, i));
    snprintf(v.next, sizeof v.next, "Next: Yamagata Masakage  (4 of 8)");
    snprintf(v.score, sizeof v.score, "Score 5,120  x1.15"); snprintf(v.foot, sizeof v.foot, "Run code 42810");
    snprintf(v.list, sizeof v.list, "You have: Ki Breaker, Heavy Blows, Faster Foe");
    snprintf(v.take, sizeof v.take, "A / Enter");
    for (int H : {720, 1080, 2160}) {
        const int w = PkPx(kPkW, H), h = PkPx(kPkH, H);
        std::vector<uint32_t> a((size_t)w * h), b((size_t)w * h);
        PkView u = v; u.sel = 0;
        CHECK(PkPaint(a.data(), w, h, H, v) && PkPaint(b.data(), w, h, H, u) && a != b);
        size_t dark = 0, bad = 0;
        for (uint32_t px : a) { const unsigned al = px >> 24; dark += al >= 180; bad += (px & 255) > al || (px >> 8 & 255) > al || (px >> 16 & 255) > al; }
        CHECK(!bad && dark > a.size() / 3);  // premultiplied; the rows have their back
        if (H == 1080 && argc > 1) {
            std::vector<uint32_t> o(a);
            for (int i = 0; i < w * h; ++i) { const unsigned al = 255 - (a[(size_t)i] >> 24); auto c = [&](int s, unsigned bg) { return ((a[(size_t)i] >> s & 255) + bg * al / 255) << s; }; o[(size_t)i] = c(0, 70) | c(8, 82) | c(16, 78); }
            BITMAPFILEHEADER f{}; BITMAPINFOHEADER bi{};
            bi.biSize = sizeof bi; bi.biWidth = w; bi.biHeight = -h; bi.biPlanes = 1; bi.biBitCount = 32;
            f.bfType = 0x4D42; f.bfOffBits = sizeof f + sizeof bi; f.bfSize = f.bfOffBits + (DWORD)(o.size() * 4);
            if (FILE* fp = std::fopen(argv[1], "wb")) { std::fwrite(&f, sizeof f, 1, fp); std::fwrite(&bi, sizeof bi, 1, fp); std::fwrite(o.data(), 4, o.size(), fp); std::fclose(fp); }
        }
    }
    {   // every shape can be drawn, and something of it is seen; every card has one
        HDC dc = CreateCompatibleDC(nullptr); void* bits = nullptr; HBITMAP bm = N3Dib32(dc, 100, 100, &bits); const HGDIOBJ o = SelectObject(dc, bm);
        for (int i = 1; i < n3run::kIcIcons; ++i) {
            memset(bits, 0, 40000); const bool ok = PkArt::PkShape(dc, n3run::PickIconShape(i), 1.f); GdiFlush();
            int ink = 0, edge = 0; for (int y = 0; y < 100; ++y) for (int x = 0; x < 100; ++x) { const bool on = (((uint32_t*)bits)[y * 100 + x] & 255) != 0; ink += on; edge += on && (x < 1 || y < 1 || x > 98 || y > 98); }
            CHECK(ok && ink > 900 && ink < 7000 && edge < 40); if (!ok || ink <= 900 || ink >= 7000 || edge >= 40) std::printf("  icon %d: %d %d %d\n", i, ok, ink, edge);
        }
        SelectObject(dc, o); DeleteObject(bm); DeleteDC(dc);
        for (int i = 0; i < brush::PickCount(); ++i) { CHECK(n3run::PickIconFor(brush::PickAt(i).key, brush::PickAt(i).weapon)); }
    }
    // every card's words fit its row at the smallest and at the usual size: with none, one and two of it held, at the trader, and the ways
    for (int H : {720, 1080, 2160}) {
        const auto fits = [&](const PkView& u) { int cut = -1; CHECK(PkPaint(nullptr, PkPx(kPkW, H), PkPx(kPkH, H), H, u, &cut)); CHECK(!cut); if (cut) std::printf("  %d lines, %d cut: %s | %s | %s\n", H, cut, u.face[0].name, u.face[0].text, u.face[0].foot); };
        for (int i = 0; i < brush::PickCount(); ++i) for (int have = 0; have < 3; ++have) for (int price : {0, 2000}) { PkView u = v; brush::PickRun q; brush::PickStart(q, true, 1); q.taken[i] = have; for (int k = 0; k < 3; ++k) PkSet(u, k, brush::PickCardFace(q, i, price)); fits(u); }
        for (int stage : {(int)brush::kStWay, (int)brush::kStTrade}) for (int c = 0; c < brush::PickCount(); ++c) { p.stage = stage; p.cut = c; p.offer[0] = c; p.offer[1] = p.offer[2] = stage == brush::kStWay ? 1 : -1; PkView u = v; for (int k = 0; k < 3; ++k) PkSet(u, k, brush::PickFaceOf(p, k)); fits(u); }
    }
    std::printf("rush_picks_draw: %d checks, %d failed\n", checks, fails);
    return fails ? 1 : 0;
}
