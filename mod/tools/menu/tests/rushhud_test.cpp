// rushhud_test.cpp - Boss Rush HUD texts and places (overlay/rushhud_calc.h), the user's pick: mid-run V2 (mock_r4.py) and the
// end screen Design B (mock_sm.py). Text sizes are what GDI measures for the mock's fonts at 1080p (scaled with the height here).
// Checks: the 1920x1080 places match the mock (right edge 1890, top 186, baseline 216, BOSS RUSH over the name, the count's label
// under it), every size 720p..4K / ultrawide / 16:10 scales by H / 1080 from the right edge, nothing overlaps, the bitmap holds every
// piece + shadow and stays on screen and within the layer limit; the texts for a fight, the countdown, a waiting boss and every end.
#include <cstdio>
#include <cstring>
#include "../../../overlay/rushhud_calc.h"

static int g_fail = 0, g_checks = 0;
#define CHECK(c) do { ++g_checks; if (!(c)) { ++g_fail; std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)
using namespace rushhud;

static N3RushHud Base(int mode) {
    N3RushHud h{};
    h.size = sizeof h; h.version = N3RUSHHUD_VERSION; h.mode = mode;
    h.cur = 5; h.total = 8; h.cleared = 5; h.runMs = 1458600; h.bossMs = 63400; h.phase = N3HUD_FIGHTING;
    std::snprintf(h.diff, sizeof h.diff, "Nightmare");
    std::snprintf(h.boss, sizeof h.boss, "Yamagata Masakage");
    h.nSplits = 8;
    for (int i = 0; i < 8; ++i) {
        std::snprintf(h.split[i].name, sizeof h.split[i].name, "Boss %d", i + 1);
        h.split[i].state = i < 5 ? N3HUD_SPLIT_CLEARED : i == 5 ? N3HUD_SPLIT_CURRENT : N3HUD_SPLIT_PENDING;
    }
    return h;
}
// GDI sizes at 1080p (Georgia heavy italic 21 / 32 / 12, Georgia bold 11 tracked 3), scaled with the height
static void RunMeas(unsigned H, int nameW1080, Meas* m) {
    const float u = Unit(H);
    auto s = [&](int v) { return Px((float)v, u); };
    m[kTag] = {s(86), s(13), s(10)};
    m[kName] = {s(nameW1080), s(24), s(19)};
    m[kNum] = {s(17), s(37), s(29)};
    m[kLabelE] = {s(17), s(14), s(11)};
}
static void EndMeas(unsigned H, Meas* m) {
    const float u = Unit(H);
    auto s = [&](int v) { return Px((float)v, u); };
    m[kETag] = {s(138), s(16), s(13)};
    m[kETitle] = {s(310), s(104), s(79)};
    m[kEStats] = {s(290), s(21), s(16)};
}
static bool Inside(const Elem& e, int bx, int by, int bw, int bh, int pad) {
    return !e.on || (e.x >= bx && e.y >= by && e.x + e.w + pad <= bx + bw && e.y + e.h + pad <= by + bh);
}

int main() {
    // ---- texts: fight / countdown / waiting ----
    {
        RunText t;
        N3RushHud h = Base(N3HUD_RUN);
        CHECK(BuildRunText(h, t) && !std::strcmp(t.tag, "BOSS RUSH") && !std::strcmp(t.name, "Yamagata Masakage"));
        CHECK(!std::strcmp(t.num, "3") && !std::strcmp(t.label, "left") && t.ramp);  // 8 bosses, 5 cleared: this one + 2 = 3 left
        h.nextSecs = 3; h.phase = N3HUD_QUEUED; std::snprintf(h.boss, sizeof h.boss, "Tachibana Ginchiyo");
        CHECK(BuildRunText(h, t) && !std::strcmp(t.name, "Next: Tachibana Ginchiyo") && !std::strcmp(t.num, "3") && !std::strcmp(t.label, "sec") && !t.ramp);
        std::strcpy(h.tag, "BOSS RUN"); CHECK(BuildRunText(h, t) && !std::strcmp(t.tag, "BOSS RUN"));  // the sender's own word
        h.version = 5; CHECK(BuildRunText(h, t) && !std::strcmp(t.tag, "BOSS RUSH")); h.version = N3RUSHHUD_VERSION; h.tag[0] = 0;  // an older sender
        h.nextSecs = 250; CHECK(BuildRunText(h, t) && !std::strcmp(t.num, "99"));
        h.nextSecs = -1; CHECK(BuildRunText(h, t) && !std::strcmp(t.name, "Next: Tachibana Ginchiyo") && !t.num[0] && !t.label[0]);  // waiting on a gate: no count
        h.nextSecs = 0; h.phase = N3HUD_STARTING; CHECK(BuildRunText(h, t) && !std::strcmp(t.num, "3") && t.ramp);  // being placed: the fight's look
        h.cleared = 8; h.phase = N3HUD_FIGHTING; CHECK(BuildRunText(h, t) && !t.num[0]);  // nothing left: no count
        h.mode = N3HUD_SUMMARY; CHECK(!BuildRunText(h, t));
        h.mode = N3HUD_RUN; h.cleared = 0; h.boss[0] = 0; CHECK(BuildRunText(h, t) && !std::strcmp(t.name, "?") && !std::strcmp(t.num, "8"));
    }
    // ---- mid-run places: 1920x1080 = the mock ----
    {
        Meas m[kRunElems]; RunMeas(1080, 206, m);
        const RunLayout L = PlaceRun(1920, 1080, m);
        const Elem &tag = L.e[kTag], &name = L.e[kName], &num = L.e[kNum], &lab = L.e[kLabelE];
        CHECK(num.on && num.x + num.w == 1890 && num.y + m[kNum].asc == 216);           // right edge 1890, baseline 186 + 30
        CHECK(name.on && name.x + name.w == num.x - 10 && name.y + m[kName].asc == 216);  // 10 px left of the count, same baseline
        CHECK(tag.on && tag.x + tag.w == num.x - 10 && tag.y == 188);                    // BOSS RUSH right-aligned over the name, top 186 + 2
        CHECK(lab.on && lab.y == 221 && lab.x + lab.w / 2 == num.x + num.w / 2);          // "left" centred under the count, 5 px below the baseline
        // the cells touch by design (mock: BOSS RUSH's ascender at 188, the name's at ~197); the inks do not: the tag's baseline is
        // above the name's cap tops (Georgia cap height ~0.69 em), the count's digits (no descent) end above the label
        CHECK(!Overlap(name, num) && !Overlap(tag, num) && !Overlap(lab, name));
        CHECK(tag.y + m[kTag].asc <= name.y + m[kName].asc - (int)(0.69f * kNamePx));
        CHECK(lab.y >= num.y + m[kNum].asc);
        CHECK(Inside(tag, L.bx, L.by, L.bw, L.bh, L.shadow) && Inside(name, L.bx, L.by, L.bw, L.bh, L.shadow) && Inside(num, L.bx, L.by, L.bw, L.bh, L.shadow) && Inside(lab, L.bx, L.by, L.bw, L.bh, L.shadow));
        CHECK(L.bx + L.bw <= 1920 && L.by >= 150 && L.by + L.bh < 300 && L.shadow == 2);  // a small bitmap in the corner, nothing else
        CHECK(NameMaxW(1920, 1080, m[kNum].w) == 1890 - 17 - 10 - 960);
    }
    // ---- every size: scaled by H / 1080 from the right edge ----
    {
        const unsigned sz[][2] = {{1280, 720}, {1600, 900}, {1920, 1080}, {1920, 1200}, {2560, 1080}, {2560, 1440}, {3440, 1440}, {3840, 2160}, {5120, 1440}, {7680, 2160}};
        for (const auto& s : sz) {
            const unsigned W = s[0], H = s[1];
            const float u = Unit(H);
            Meas m[kRunElems]; RunMeas(H, 206, m);
            const RunLayout L = PlaceRun(W, H, m);
            CHECK(L.e[kNum].x + L.e[kNum].w == (int)W - Px(30, u));
            CHECK(L.e[kTag].y == Px(186, u) + Px(2, u));
            CHECK(L.e[kNum].y + m[kNum].asc == Px(186, u) + Px(30, u));
            CHECK(L.bx >= 0 && L.by >= 0 && L.bx + L.bw <= (int)W && L.by + L.bh <= (int)H && L.bw <= kLayerMaxSide && L.bh <= kLayerMaxSide);
            CHECK(L.e[kName].x > (int)W / 2 && !Overlap(L.e[kName], L.e[kNum]) && !Overlap(L.e[kTag], L.e[kNum]));
            CHECK(L.by > (int)(0.15f * H) && L.by + L.bh < (int)(0.30f * H));  // under the corner note, well above the bottom HUD
            CHECK(FontPx(kNamePx, u) >= 14 && FontPx(kNumPx, u) >= 21);
        }
        CHECK(FontPx(kNamePx, Unit(1080)) == 21 && FontPx(kNumPx, Unit(1080)) == 32 && FontPx(kNamePx, Unit(2160)) == 42 && FontPx(kLabelPx, Unit(720)) == 8);
    }
    // ---- no count (waiting): the name and BOSS RUSH take the right edge ----
    {
        Meas m[kRunElems]; RunMeas(1080, 260, m); m[kNum] = {}; m[kLabelE] = {};
        const RunLayout L = PlaceRun(1920, 1080, m);
        CHECK(!L.e[kNum].on && !L.e[kLabelE].on && L.e[kName].x + L.e[kName].w == 1890 && L.e[kTag].x + L.e[kTag].w == 1890);
        Meas z[kRunElems] = {};
        const RunLayout E = PlaceRun(1920, 1080, z);
        CHECK(E.bw == 0 && E.bh == 0);
    }
    // ---- end texts ----
    {
        EndText t;
        N3RushHud h = Base(N3HUD_SUMMARY);
        h.outcome = N3HUD_OUT_CLEARED; h.cleared = 8;
        for (int i = 0; i < 8; ++i) h.split[i].state = N3HUD_SPLIT_CLEARED;
        CHECK(BuildEndText(h, t) && !std::strcmp(t.title, "Cleared!") && !std::strcmp(t.tag, "BOSS RUSH"));
        CHECK(!std::strcmp(t.stats, "8/8 bosses   \xC2\xB7   24:18.6   \xC2\xB7   no deaths"));
        CHECK(t.segs == 8 && t.seg[0] == kSegCleared && t.seg[7] == kSegCleared);
        h.outcome = N3HUD_OUT_DIED; h.cleared = 0; h.runMs = 23000;  // 2.0.16-test3 23:34:24: died to the first boss after 0:23.0
        for (int i = 0; i < 8; ++i) h.split[i].state = i == 0 ? N3HUD_SPLIT_DIED : N3HUD_SPLIT_PENDING;
        CHECK(BuildEndText(h, t) && !std::strcmp(t.title, "Defeated") && !std::strcmp(t.stats, "0/8 bosses   \xC2\xB7   0:23.0   \xC2\xB7   1 death"));
        CHECK(t.seg[0] == kSegDied && t.seg[1] == kSegPending);
        h.infHp = N3HUD_INFHP_ON;   // 2.0.16-test6: a run with Infinite health on says so
        CHECK(BuildEndText(h, t) && !std::strcmp(t.stats, "0/8 bosses   \xC2\xB7   0:23.0   \xC2\xB7   1 death   \xC2\xB7   infinite health"));
        h.infHp = N3HUD_INFHP_CANTDIE; CHECK(BuildEndText(h, t) && std::strstr(t.stats, "can't die") && !std::strstr(t.stats, "infinite"));
        h.infHp = N3HUD_INFHP_ON | N3HUD_INFHP_CANTDIE; CHECK(BuildEndText(h, t) && std::strstr(t.stats, "infinite health"));
        { N3RushHud k = h; k.infHp = 0; CHECK(Key(h, 1920, 1080) != Key(k, 1920, 1080)); }  // the flag redraws the card
        h.infHp = 0;
        h.outcome = N3HUD_OUT_ENDED; std::snprintf(h.outcomeText, sizeof h.outcomeText, "Ended");
        CHECK(BuildEndText(h, t) && !std::strcmp(t.title, "Ended"));
        h.outcomeText[0] = 0; CHECK(BuildEndText(h, t) && !std::strcmp(t.title, "Run ended"));
        h.runMs = 3723000; CHECK(BuildEndText(h, t) && std::strstr(t.stats, "1:02:03"));
        h.total = 200; h.nSplits = 96; CHECK(BuildEndText(h, t) && t.segs == kMaxSegs);
        CHECK(!t.note[0]);  // no record beaten: no line
        std::snprintf(h.note, sizeof h.note, "New best!"); CHECK(BuildEndText(h, t) && !std::strcmp(t.note, "New best!"));
        std::memset(h.note, 'x', sizeof h.note); CHECK(BuildEndText(h, t) && std::strlen(t.note) == sizeof h.note - 1);  // not terminated: cut
        CHECK(!t.style[0]);  // no Style line sent: none
        std::snprintf(h.style, sizeof h.style, "Style rank A   \xC2\xB7   avg 3.84   \xC2\xB7   best SS");
        CHECK(BuildEndText(h, t) && !std::strcmp(t.style, h.style));
        { N3RushHud v = h; v.version = 3; CHECK(BuildEndText(v, t) && !t.style[0]); }  // an older sender: never its bytes
        std::memset(h.style, 'y', sizeof h.style); CHECK(BuildEndText(h, t) && std::strlen(t.style) == sizeof h.style - 1);  // not terminated: cut
        h.style[0] = 0;
        h.mode = N3HUD_RUN; CHECK(!BuildEndText(h, t));
    }
    // ---- end places: 1920x1080 = the mock ----
    {
        Meas m[kEndElems]; EndMeas(1080, m);
        const EndLayout L = PlaceEnd(1920, 1080, m);
        CHECK(L.cx == 960 && L.e[kETag].y == 276 && L.e[kETag].x + L.e[kETag].w / 2 == 960);
        CHECK(L.e[kETitle].y + m[kETitle].asc == 381 && L.e[kETitle].x + L.e[kETitle].w / 2 == 960);
        CHECK(L.e[kEStats].y == 426 && L.barX == 820 && L.barW == 280 && L.barY == 462 && L.barH == 5);
        CHECK(L.bandY0 == 260 && L.bandY1 == 490 && L.stroke == 3 && L.blur == 6);
        CHECK(!Overlap(L.e[kETag], L.e[kETitle]) && !Overlap(L.e[kETitle], L.e[kEStats]) && L.e[kEStats].y + L.e[kEStats].h <= L.barY);
        CHECK(L.bx == 0 && L.bw == 1920 && L.by <= L.bandY0 && L.by + L.bh >= L.barY + L.barH && L.by + L.bh <= 1080);
        CHECK(BandAlpha(0, 1920) == 0 && BandAlpha(960, 1920) == 150 && BandAlpha(480, 1920) == 75 && BandAlpha(1919, 1920) == 0);
        CHECK(!L.e[kENote].on);  // no "New best!": nothing placed
        m[kENote] = {86, 17, 13};  // "New best!" 14 px Georgia italic
        const EndLayout N = PlaceEnd(1920, 1080, m);
        CHECK(N.e[kENote].on && N.e[kENote].y == 472 && N.e[kENote].x + N.e[kENote].w / 2 == 960);
        CHECK(N.e[kENote].y >= N.barY + N.barH && N.e[kENote].y + N.e[kENote].h <= N.bandY1);  // under the bar, inside the band
        CHECK(N.by + N.bh >= N.e[kENote].y + N.e[kENote].h && N.e[kETag].y == L.e[kETag].y && N.barY == L.barY);  // nothing else moves
        CHECK(!L.e[kEStyle].on && !N.e[kEStyle].on && N.bandY1 == L.bandY1);  // no Style line: nothing placed, the band as before
        // 2.0.28 the Style line: under the bar in the note's place, the note under it, the band's bottom down to hold both
        m[kEStyle] = {402, 19, 15};  // "Style rank A  .  avg 3.84  .  best SS" 16 px Georgia italic
        const EndLayout S = PlaceEnd(1920, 1080, m);
        CHECK(S.e[kEStyle].on && S.e[kEStyle].y == 472 && S.e[kEStyle].x + S.e[kEStyle].w / 2 == 960 && S.e[kEStyle].y >= S.barY + S.barH);
        CHECK(S.e[kENote].on && S.e[kENote].y == 496 && !Overlap(S.e[kEStyle], S.e[kENote]) && S.bandY1 == 514);
        CHECK(S.e[kENote].y + S.e[kENote].h <= S.bandY1 && S.by + S.bh >= S.e[kENote].y + S.e[kENote].h);  // both inside the band and the bitmap
        CHECK(S.e[kETag].y == L.e[kETag].y && S.e[kEStats].y == L.e[kEStats].y && S.barY == L.barY && S.bandY0 == L.bandY0);  // the top half stays
        m[kENote] = {};  // the Style line alone
        const EndLayout O = PlaceEnd(1920, 1080, m);
        CHECK(O.e[kEStyle].on && O.e[kEStyle].y == 472 && !O.e[kENote].on && O.by + O.bh >= O.e[kEStyle].y + O.e[kEStyle].h);
    }
    {
        const unsigned sz[][2] = {{1280, 720}, {1920, 1080}, {2560, 1440}, {3840, 2160}, {5120, 1440}, {7680, 2160}};
        for (const auto& s : sz) {
            const unsigned W = s[0], H = s[1];
            Meas m[kEndElems]; EndMeas(H, m);
            const EndLayout L = PlaceEnd(W, H, m);
            CHECK(L.bw <= kLayerMaxSide && L.bh <= kLayerMaxSide && L.bx >= 0 && L.bx + L.bw <= (int)W && L.by >= 0 && L.by + L.bh <= (int)H);
            CHECK(L.bx <= L.e[kETitle].x && L.e[kETitle].x + L.e[kETitle].w <= L.bx + L.bw);  // the title is inside the (capped) bitmap
            CHECK(L.e[kETitle].x + L.e[kETitle].w / 2 == (int)W / 2 || L.e[kETitle].x + L.e[kETitle].w / 2 == (int)W / 2 - 1);
        }
        CHECK(FitPx(84, 1000, 1920) == 84 && FitPx(84, 2000, 1920) == 84 * 1728 / 2000 && FitPx(84, 100000, 100) == 8);
    }
    // ---- the redraw key: same texts = same key, a new second / boss / size = a new key ----
    {
        N3RushHud a = Base(N3HUD_RUN), b = a;
        b.runMs += 5000; b.bossMs += 5000;  // the timers are not on the V2 HUD: no redraw
        CHECK(Key(a, 1920, 1080) == Key(b, 1920, 1080));
        b.cleared = 6; CHECK(Key(a, 1920, 1080) != Key(b, 1920, 1080));
        CHECK(Key(a, 1920, 1080) != Key(a, 2560, 1440));
        N3RushHud c = a; c.mode = N3HUD_SUMMARY; CHECK(Key(a, 1920, 1080) != Key(c, 1920, 1080));
        N3RushHud d = c; std::snprintf(d.note, sizeof d.note, "New best!"); CHECK(Key(c, 1920, 1080) != Key(d, 1920, 1080));  // the line appears: redraw
        N3RushHud e = c; std::snprintf(e.style, sizeof e.style, "Style rank: rating the last fight..."); CHECK(Key(c, 1920, 1080) != Key(e, 1920, 1080));
        N3RushHud f = e; std::snprintf(f.style, sizeof f.style, "Style rank S"); CHECK(Key(e, 1920, 1080) != Key(f, 1920, 1080));  // the rank comes in: redraw
    }
    {   // 2.0.16-test11: the HUD's place / size, Style Meter's rule (shared/hud_place.h): per mille of the window, -1 = default
        Meas m[kRunElems]; RunMeas(1080, 206, m);
        const RunLayout D = PlaceRun(1920, 1080, m), D2 = PlaceRun(1920, 1080, m, RunPlace{});
        CHECK(D.bx == D2.bx && D.by == D2.by && D.bw == D2.bw && D.e[kNum].x + D.e[kNum].w == 1890);  // default = the old top-right place
        RunPlace p; p.x = 500; p.y = 500;
        const RunLayout C = PlaceRun(1920, 1080, m, p);
        CHECK(C.e[kNum].x + C.e[kNum].w == 960 && C.e[kTag].y == 540 + 2 && C.e[kNum].y + m[kNum].asc == 540 + 30);  // right edge at 50 %, top at 50 %
        CHECK(N3PlaceAnchor(1920, 500, 7) == 960 && N3PlaceAnchor(1080, -1, 186) == 186 && N3PlaceAnchor(2560, 1000, 0) == 2560);
        p.x = 200; p.y = 100; const RunLayout Lf = PlaceRun(2560, 1440, m, p);
        CHECK(Lf.e[kNum].x + Lf.e[kNum].w == 512 && Lf.e[kTag].y == 144 + Px(2, Unit(1440)) && Lf.bx >= 0);
        CHECK(NameMaxW(1920, 1080, 17, p) >= 40 && NameMaxW(1920, 1080, 17, p) <= 384);  // left of the middle: the room runs to the left edge
        // size: Style Meter's size steps scale the unit (fonts, gaps, the default place's offsets) like StyleMeterScale
        RunPlace big; big.scale = 200;
        CHECK(RunUnit(1080, big) == 2.0f && RunTop(1080, big) == 372 && RunRight(1920, 1080, big) == 1920 - 60);
        RunPlace bs; bs.x = 900; bs.y = 300; bs.scale = 50;
        CHECK(RunUnit(1080, bs) == 0.5f && RunRight(1920, 1080, bs) == 1728 && RunTop(1080, bs) == 324);
        // the snapshot: an older sender (version < 3) or zero size = the default place at 100 %; out-of-range values clamped
        N3RushHud h = Base(N3HUD_RUN); h.placeX = 300; h.placeY = 400; h.scalePct = 150;
        RunPlace q = PlaceOf(h); CHECK(q.x == 300 && q.y == 400 && q.scale == 150);
        h.version = 2; q = PlaceOf(h); CHECK(q.x == -1 && q.y == -1 && q.scale == 100);
        h.version = 3; h.placeX = 5000; h.placeY = -9; h.scalePct = 0; q = PlaceOf(h); CHECK(q.x == 1000 && q.y == -1 && q.scale == 100);
        // a moved HUD redraws (the key changes)
        N3RushHud k1 = Base(N3HUD_RUN), k2 = k1; k1.placeX = -1; k2.placeX = 400; CHECK(Key(k1, 1920, 1080) != Key(k2, 1920, 1080));
        k2 = k1; k2.scalePct = 150; CHECK(Key(k1, 1920, 1080) != Key(k2, 1920, 1080));
    }
    {   // 2.0.16-test11: the end card's fade (alphaPermille, version 3); the run HUD and an older sender at full opacity
        N3RushHud e = Base(N3HUD_SUMMARY); e.alphaPermille = 250; CHECK(LayerAlpha(e) == 0.25f);
        e.alphaPermille = 5000; CHECK(LayerAlpha(e) == 1.0f); e.alphaPermille = -3; CHECK(LayerAlpha(e) == 0.0f);
        e.version = 2; e.alphaPermille = 0; CHECK(LayerAlpha(e) == 1.0f);
        N3RushHud r = Base(N3HUD_RUN); r.alphaPermille = 0; CHECK(LayerAlpha(r) == 1.0f);
    }
    {   // version 5: the run's cards under the HUD
        N3RushHud h = Base(N3HUD_RUN);
        CHECK(!BuildPickText(h).n);
        std::snprintf(h.picks, sizeof h.picks, "Score 3,400  x1.35\nNo Healing (this fight)\nKi Breaker x2");
        PickText t = BuildPickText(h); CHECK(t.n == 3 && !std::strcmp(t.s[0], "Score 3,400  x1.35") && !std::strcmp(t.s[2], "Ki Breaker x2"));
        N3RushHud o = h; o.version = 4; CHECK(!BuildPickText(o).n && Key(o, 1920, 1080) != Key(h, 1920, 1080));  // an older sender: never its bytes
        N3RushHud e = h; e.mode = N3HUD_SUMMARY; CHECK(!BuildPickText(e).n);
        N3RushHud full = h; for (size_t i = 0; i < sizeof full.picks; ++i) full.picks[i] = i % 4 == 3 ? '\n' : 'x';  // 80 lines, not terminated
        t = BuildPickText(full); CHECK(t.n == kPickLines && !std::strcmp(t.s[kPickLines - 1], "and 67 more"));
        Meas m[kRunElems]; RunMeas(1080, 206, m);
        const RunLayout L0 = PlaceRun(1920, 1080, m);
        Meas z[3] = {{120, 17, 13}, {150, 17, 13}, {90, 17, 13}}; Elem p[3];
        RunLayout L = L0; PlacePicks(L, 1920, 1080, z, 3, p);
        for (int i = 0; i < 3; ++i) {
            CHECK(p[i].on && p[i].x + p[i].w == 1890 && p[i].y >= L0.by + L0.bh && (!i || p[i].y == p[i - 1].y + 17));
            CHECK(p[i].x >= L.bx && p[i].y >= L.by && p[i].x + p[i].w < L.bx + L.bw && p[i].y + p[i].h < L.by + L.bh);
        }
        CHECK(L.bx <= L0.bx && L.by == L0.by && L.bx + L.bw >= L0.bx + L0.bw);
        RunPlace low; low.x = 900; low.y = 940;  // at the bottom: above the HUD
        const RunLayout B0 = PlaceRun(1920, 1080, m, low); RunLayout B = B0; PlacePicks(B, 1920, 1080, z, 3, p, low);
        CHECK(p[2].y + p[2].h <= B0.by && p[0].y >= B.by && B.by + B.bh >= B0.by + B0.bh);
        RunLayout N = L0; PlacePicks(N, 1920, 1080, z, 0, p); CHECK(N.bx == L0.bx && N.bw == L0.bw && N.bh == L0.bh);  // no cards: nothing moves
    }
    std::printf("rushhud: %d checks, %d failed\n", g_checks, g_fail);
    return g_fail ? 1 : 0;
}
