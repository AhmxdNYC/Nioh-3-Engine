// rushhud_calc.h - Boss Rush HUD, the user's pick (D:\uo-scratch\brhud-mock: mid-run V2 = mock_r4.py, end screen Design B = mock_sm.py):
// the texts built from an N3RushHud snapshot and where each piece goes on a W x H back buffer. Pure (no Windows, no D3D): the drawing
// (osd/rushhud.h) measures each text with GDI and passes the sizes in; tools/menu/tests/rushhud_test.cpp checks texts and places.
//   Mid-run (V2): top-right, no box / panel / backing. Right edge x = 1890, top y = 186 at 1920 x 1080, everything scaled by H / 1080
//   (as the Style Meter scales), right edge kept 30 px (scaled) from the screen's right edge on any width. From the right: a 32 px count
//   (bosses left, red -> gold Ethereal ramp; between bosses the countdown seconds, white) with a small "left" / "sec" under it; to its
//   left the boss name ("Next: <boss>" between bosses) in the Style Meter's pop-up text (21 px Georgia heavy italic, warm gold, black
//   +2,+2 shadow) and above the name a small tracked gold "BOSS RUSH".
//   End screen (Design B): centred across the screen on a soft dark band, small tracked "BOSS RUSH", a large orange-red "Cleared!"
//   ("Defeated" / the end reason otherwise), "x/y bosses · time · deaths" under it and a segmented bar (one segment per boss); under the
//   bar, only when a Boss Rush record was beaten, a small "New best!" (N3RushHud.note, 14 px italic, the pop-up gold).
#pragma once
#include <cstdint>
#include <cstdio>
#include <cstring>
#include "../shared/rush_hud_abi.h"
#include "../shared/hud_place.h"  // 2.0.16-test11: Style Meter's place rule (user 02:28: the HUD movable like the Style Meter display)

namespace rushhud {

// ---- the look (1080p px; scaled by U = H / 1080) ----
constexpr float kRightGap = 30.0f, kTop = 186.0f;              // mid-run: right edge 1890 at 1920 wide, top 186
constexpr float kBaseDy = 30.0f;                               // name / count baseline below the top
constexpr float kNumGap = 10.0f, kLabelDy = 5.0f, kTagDy = 2.0f;
constexpr int kNamePx = 21, kNumPx = 32, kLabelPx = 12, kTagPx = 11, kTagTrack = 3;
constexpr float kEndCy = 380.0f;                               // end screen centre line
constexpr int kEndTagPx = 14, kEndTagTrack = 6, kEndTitlePx = 84, kEndStatsPx = 18;
constexpr float kEndTagDy = -104.0f, kEndTitleBaseDy = 1.0f, kEndStatsDy = 46.0f, kEndBarDy = 82.0f, kEndBarW = 280.0f, kEndBarH = 5.0f;
constexpr int kEndNotePx = 14;
constexpr float kEndNoteDy = 92.0f;                            // "New best!": its cell top, just under the bar, inside the band
constexpr int kEndStylePx = 16;                                // 2.0.28 the Style line (N3RushHud.style, version 4): the stats look, smaller
constexpr float kEndStyleDy = 92.0f, kEndStyleShift = 24.0f;   // ... in the note's place under the bar; the note and the band's bottom move
                                                               // down kEndStyleShift when it is there (nothing moves without it)
// the title's baseline: the mock draws it 'mm' at cy - 18 with Palatino Linotype BI 84 px (FreeType ascent 62, descent 24) -> baseline
// cy - 18 + (62 - 24) / 2 = cy + 1. Placed by baseline because GDI's cell metrics for Palatino differ (cell-centred sat 14 px low).
constexpr float kBandUp = 120.0f, kBandDown = 110.0f;          // the soft band: centre line -120 .. +110
constexpr int kTitleStroke = 3, kTitleBlur = 6, kShadowPx = 2;
constexpr int kLayerMaxSide = 4096;                            // osd/layers.h kLayerMax
constexpr int kMaxSegs = 40;
// colours 0xRRGGBB (mock_r4.py / mock_sm.py)
constexpr uint32_t kGoldPop = 0xFFD27Au, kSilver = 0xE6EAF0u, kGold = 0xC9B37Eu, kLabel = 0xB9BEC6u, kValue = 0xF2E6C8u, kRim = 0xA89A6Cu,
                   kRimHi = 0xC4B482u, kDied = 0xE0303Au;

inline float Unit(unsigned H) { return (float)H / 1080.0f; }
// ---- 2.0.16-test11 the mid-run HUD's place and size (Boss Rematch: [BossRush] HudX / HudY / HudScale, the Style Meter rows' rule) ----
struct RunPlace { int x = -1, y = -1, scale = 100; };  // per mille (-1 = default top-right), size %
inline RunPlace PlaceOf(const N3RushHud& h) {
    RunPlace p;
    if (h.version < 3) return p;
    p.x = h.placeX < -1 ? -1 : h.placeX > 1000 ? 1000 : h.placeX;
    p.y = h.placeY < -1 ? -1 : h.placeY > 1000 ? 1000 : h.placeY;
    p.scale = h.scalePct <= 0 ? 100 : h.scalePct < 25 ? 25 : h.scalePct > 400 ? 400 : h.scalePct;
    return p;
}
// the mid-run HUD's unit: H / 1080 x its size (the Style Meter scales the same way: height / 1080 x StyleMeterScale)
inline float RunUnit(unsigned H, const RunPlace& p) { return Unit(H) * (float)p.scale / 100.0f; }
inline int Px(float v, float u) { const float p = v * u; return (int)(p + (p >= 0 ? 0.5f : -0.5f)); }
inline int FontPx(int px, float u) { const int p = Px((float)px, u); return p < 8 ? 8 : p; }
inline int ShadowPx(float u) { const int p = Px((float)kShadowPx, u); return p < 1 ? 1 : p; }
inline const char* Time(uint32_t ms, char* b, size_t n) {
    const uint32_t t = ms / 100, s = t / 10, m = s / 60, h = m / 60;
    if (h) snprintf(b, n, "%u:%02u:%02u", h, m % 60, s % 60);
    else snprintf(b, n, "%u:%02u.%u", m, s % 60, t % 10);
    return b;
}

// a measured text: advance width, cell height, ascent (cell top -> baseline), in pixels
struct Meas { int w = 0, h = 0, asc = 0; };
// a placed text cell (screen pixels, top-left)
struct Elem { int x = 0, y = 0, w = 0, h = 0; bool on = false; };
inline bool Overlap(const Elem& a, const Elem& b) {
    return a.on && b.on && a.x < b.x + b.w && b.x < a.x + a.w && a.y < b.y + b.h && b.y < a.y + a.h;
}

// ---- mid-run (V2) ----
enum { kTag = 0, kName, kNum, kLabelE, kRunElems };
struct RunText {
    char tag[16] = "BOSS RUSH";
    char name[96] = "";
    char num[12] = "";
    char label[8] = "";
    bool ramp = false;     // the count in the Ethereal ramp (fight); else flat white (countdown)
};
// the sender's own word for the run; an older or silent sender keeps "BOSS RUSH"
template <size_t N> inline void TagText(const N3RushHud& h, char (&t)[N]) { if (h.version >= 6 && h.tag[0]) snprintf(t, N, "%.*s", (int)sizeof h.tag - 1, h.tag); }
// false = nothing to draw (not a run snapshot)
inline bool BuildRunText(const N3RushHud& h, RunText& t) {
    t = RunText{};
    if (h.mode != N3HUD_RUN) return false;
    TagText(h, t.tag);
    const char* boss = h.boss[0] ? h.boss : "?";
    if (h.nextSecs > 0) {           // between bosses: "Next: <boss>", the seconds, "sec"
        snprintf(t.name, sizeof t.name, "Next: %s", boss);
        snprintf(t.num, sizeof t.num, "%d", h.nextSecs > 99 ? 99 : h.nextSecs);
        snprintf(t.label, sizeof t.label, "sec");
        return true;
    }
    if (h.phase == N3HUD_QUEUED) {  // the next boss is waiting on a gate / being requested: its name, no count
        snprintf(t.name, sizeof t.name, "Next: %s", boss);
        return true;
    }
    const int left = h.total - h.cleared;  // the current boss counts as left until it is beaten
    snprintf(t.name, sizeof t.name, "%s", boss);
    if (left > 0) { snprintf(t.num, sizeof t.num, "%d", left); snprintf(t.label, sizeof t.label, "left"); t.ramp = true; }
    return true;
}
struct RunLayout {
    Elem e[kRunElems];
    int bx = 0, by = 0, bw = 0, bh = 0;  // the bitmap (screen pixels) holding every piece and its shadow
    int shadow = 1;
    float u = 1;
};
// how wide the name may be: from the count's left gap to the middle of the screen
// the HUD's right edge and top (screen px): the default top-right place, or the player's (N3PlaceAnchor, as the Style Meter)
inline int RunRight(unsigned W, unsigned H, const RunPlace& p) { const float u = RunUnit(H, p); return N3PlaceAnchor((int)W, p.x, (int)W - Px(kRightGap, u)); }
inline int RunTop(unsigned H, const RunPlace& p) { return N3PlaceAnchor((int)H, p.y, Px(kTop, RunUnit(H, p))); }
inline int NameMaxW(unsigned W, unsigned H, int numW, const RunPlace& p = RunPlace{}) {
    const float u = RunUnit(H, p);
    const int right = RunRight(W, H, p) - numW - (numW ? Px(kNumGap, u) : 0);
    const int w = right >= (int)W / 2 + 40 ? right - (int)W / 2 : right - Px(kRightGap, u);  // left of the middle: room to the left edge
    return w < 40 ? 40 : w;
}
// m[kTag..kLabelE]: the measured texts (w = 0: that piece is not shown)
inline RunLayout PlaceRun(unsigned W, unsigned H, const Meas* m, const RunPlace& p = RunPlace{}) {
    RunLayout L;
    const float u = L.u = RunUnit(H, p);
    L.shadow = ShadowPx(u);
    const int rx = RunRight(W, H, p), top = RunTop(H, p), base = top + Px(kBaseDy, u);
    int x = rx;
    if (m[kNum].w > 0) {
        Elem& n = L.e[kNum];
        n = {rx - m[kNum].w, base - m[kNum].asc, m[kNum].w, m[kNum].h, true};
        if (m[kLabelE].w > 0) L.e[kLabelE] = {n.x + (n.w - m[kLabelE].w) / 2, base + Px(kLabelDy, u), m[kLabelE].w, m[kLabelE].h, true};
        x = n.x - Px(kNumGap, u);
    }
    if (m[kName].w > 0) L.e[kName] = {x - m[kName].w, base - m[kName].asc, m[kName].w, m[kName].h, true};
    if (m[kTag].w > 0) L.e[kTag] = {x - m[kTag].w, top + Px(kTagDy, u), m[kTag].w, m[kTag].h, true};
    int x0 = (int)W, y0 = (int)H, x1 = 0, y1 = 0;
    for (const Elem& e : L.e) {
        if (!e.on) continue;
        if (e.x < x0) x0 = e.x; if (e.y < y0) y0 = e.y;
        if (e.x + e.w + L.shadow > x1) x1 = e.x + e.w + L.shadow; if (e.y + e.h + L.shadow > y1) y1 = e.y + e.h + L.shadow;
    }
    if (x1 <= x0 || y1 <= y0) return L;
    x0 -= 2; y0 -= 2; x1 += 2; y1 += 2;
    if (x0 < 0) x0 = 0; if (y0 < 0) y0 = 0; if (x1 > (int)W) x1 = (int)W; if (y1 > (int)H) y1 = (int)H;
    L.bx = x0; L.by = y0; L.bw = x1 - x0; L.bh = y1 - y0;
    return L;
}

// ---- mid-run, version 5: the run's cards (Boss Rush "Run picks"), small lines under the HUD, right edges on the HUD's right edge; the first (the
// score) in gold. No room below (a HUD placed at the bottom): above it. ----
constexpr int kPickLines = 14, kPickPx = 14;
constexpr float kPickDy = 60.0f, kPickGap = 6.0f;  // the first line's cell top below the HUD's top; the gap above the HUD otherwise
struct PickText { char s[kPickLines][48] = {}; int n = 0; };
inline PickText BuildPickText(const N3RushHud& h) {
    PickText t;
    if (h.version < 5 || h.mode != N3HUD_RUN) return t;
    int lines = 0;
    for (int i = 0; i < (int)sizeof h.picks && h.picks[i];) {  // not terminated: cut
        int e = i;
        while (e < (int)sizeof h.picks && h.picks[e] && h.picks[e] != '\n') ++e;
        if (lines < kPickLines) snprintf(t.s[lines], sizeof t.s[0], "%.*s", e - i, h.picks + i);
        ++lines;
        i = e < (int)sizeof h.picks && h.picks[e] ? e + 1 : e;
    }
    t.n = lines > kPickLines ? kPickLines : lines;
    if (lines > kPickLines) snprintf(t.s[kPickLines - 1], sizeof t.s[0], "and %d more", lines - kPickLines + 1);
    return t;
}
// places the lines (m: their sizes) into e and makes the run HUD's bitmap big enough for them
inline void PlacePicks(RunLayout& L, unsigned W, unsigned H, const Meas* m, int n, Elem* e, const RunPlace& p = RunPlace{}) {
    int all = 0, wide = 0;
    for (int i = 0; i < n; ++i) { all += m[i].h; if (m[i].w > wide) wide = m[i].w; }
    if (!all || L.bw <= 0) return;
    const int rx = RunRight(W, H, p);
    int y = RunTop(H, p) + Px(kPickDy, L.u);
    if (y < L.by + L.bh) y = L.by + L.bh;
    if (y + all + L.shadow > (int)H && L.by - Px(kPickGap, L.u) - all >= 0) y = L.by - Px(kPickGap, L.u) - all;
    int x0 = rx - wide - 2, y0 = y - 2, x1 = rx + L.shadow + 2, y1 = y + all + L.shadow + 2;
    for (int i = 0; i < n; ++i) { e[i] = {rx - m[i].w, y, m[i].w, m[i].h, m[i].w > 0}; y += m[i].h; }
    if (L.bx < x0) x0 = L.bx;
    if (L.by < y0) y0 = L.by;
    if (L.bx + L.bw > x1) x1 = L.bx + L.bw;
    if (L.by + L.bh > y1) y1 = L.by + L.bh;
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > (int)W) x1 = (int)W;
    if (y1 > (int)H) y1 = (int)H;
    L.bx = x0; L.by = y0; L.bw = x1 - x0; L.bh = y1 - y0;
}

// ---- end screen (Design B) ----
enum { kETag = 0, kETitle, kEStats, kENote, kEStyle, kEndElems };
enum { kSegPending = 0, kSegCleared = 1, kSegDied = 2 };
struct EndText {
    char tag[16] = "BOSS RUSH";
    char title[32] = "";
    char stats[128] = "";
    char note[32] = "";      // "" = no line
    char style[96] = "";     // the Style line ("" = no line; a version < 4 sender: none)
    int segs = 0;
    int seg[kMaxSegs] = {};
};
// the stats line uses U+00B7 (middle dot), UTF-8
inline bool BuildEndText(const N3RushHud& h, EndText& t) {
    t = EndText{};
    if (h.mode != N3HUD_SUMMARY) return false;
    TagText(h, t.tag);
    if (h.outcome == N3HUD_OUT_CLEARED) snprintf(t.title, sizeof t.title, "Cleared!");
    else if (h.outcome == N3HUD_OUT_DIED) snprintf(t.title, sizeof t.title, "Defeated");
    else snprintf(t.title, sizeof t.title, "%s", h.outcomeText[0] ? h.outcomeText : "Run ended");
    int deaths = 0;
    const int n = h.nSplits < 0 ? 0 : h.nSplits > N3RUSHHUD_MAX_SPLITS ? N3RUSHHUD_MAX_SPLITS : h.nSplits;
    for (int i = 0; i < n; ++i) deaths += h.split[i].state == N3HUD_SPLIT_DIED;
    char tm[24], d[24];
    Time(h.runMs, tm, sizeof tm);
    if (!deaths) snprintf(d, sizeof d, "no deaths");
    else snprintf(d, sizeof d, "%d death%s", deaths, deaths == 1 ? "" : "s");
    // 2.0.16-test6: a run played with the player's Infinite health / Can't die on says so (h.infHp, N3HUD_INFHP_* bits)
    const char* inf = (h.infHp & N3HUD_INFHP_ON) ? "   \xC2\xB7   infinite health" : (h.infHp & N3HUD_INFHP_CANTDIE) ? "   \xC2\xB7   can't die" : "";
    snprintf(t.stats, sizeof t.stats, "%d/%d bosses   \xC2\xB7   %s   \xC2\xB7   %s%s", h.cleared, h.total, tm, d, inf);
    snprintf(t.note, sizeof t.note, "%.*s", (int)sizeof h.note - 1, h.note);  // an older sender's snapshot reaches here with it zeroed (RushHudSet)
    if (h.version >= 4) snprintf(t.style, sizeof t.style, "%.*s", (int)sizeof h.style - 1, h.style);  // likewise (zeroed); not terminated: cut
    t.segs = h.total < 0 ? 0 : h.total > kMaxSegs ? kMaxSegs : h.total;
    for (int i = 0; i < t.segs; ++i)
        t.seg[i] = i < n && h.split[i].state == N3HUD_SPLIT_CLEARED ? kSegCleared : i < n && h.split[i].state == N3HUD_SPLIT_DIED ? kSegDied : kSegPending;
    return true;
}
// the title's font size: kEndTitlePx scaled, smaller when the measured title (at `px`) is wider than 90 % of the screen
inline int FitPx(int px, int measuredW, unsigned W) {
    const int maxW = (int)(W * 0.9f);
    if (measuredW <= maxW || measuredW <= 0) return px;
    const int p = (int)((long long)px * maxW / measuredW);
    return p < 8 ? 8 : p;
}
struct EndLayout {
    Elem e[kEndElems];
    int bandY0 = 0, bandY1 = 0;                  // the dark band (screen rows)
    int barX = 0, barY = 0, barW = 0, barH = 0;  // the segmented bar
    int bx = 0, by = 0, bw = 0, bh = 0;          // the bitmap: the band's rows, the width capped at kLayerMaxSide around the centre
    int cx = 0, stroke = 1, blur = 1, shadow = 1;
    float u = 1;
};
inline EndLayout PlaceEnd(unsigned W, unsigned H, const Meas* m) {
    EndLayout L;
    const float u = L.u = Unit(H);
    L.shadow = ShadowPx(u);
    L.stroke = Px((float)kTitleStroke, u); if (L.stroke < 1) L.stroke = 1;
    L.blur = Px((float)kTitleBlur, u); if (L.blur < 1) L.blur = 1;
    const int cx = L.cx = (int)W / 2, cy = Px(kEndCy, u);
    if (m[kETag].w > 0) L.e[kETag] = {cx - m[kETag].w / 2, cy + Px(kEndTagDy, u), m[kETag].w, m[kETag].h, true};
    if (m[kETitle].w > 0) L.e[kETitle] = {cx - m[kETitle].w / 2, cy + Px(kEndTitleBaseDy, u) - m[kETitle].asc, m[kETitle].w, m[kETitle].h, true};
    if (m[kEStats].w > 0) L.e[kEStats] = {cx - m[kEStats].w / 2, cy + Px(kEndStatsDy, u), m[kEStats].w, m[kEStats].h, true};
    const float styleDy = m[kEStyle].w > 0 ? kEndStyleShift : 0.0f;  // the Style line takes the place under the bar, the note goes under it
    if (m[kEStyle].w > 0) L.e[kEStyle] = {cx - m[kEStyle].w / 2, cy + Px(kEndStyleDy, u), m[kEStyle].w, m[kEStyle].h, true};
    if (m[kENote].w > 0) L.e[kENote] = {cx - m[kENote].w / 2, cy + Px(kEndNoteDy + styleDy, u), m[kENote].w, m[kENote].h, true};
    L.barW = Px(kEndBarW, u); L.barH = Px(kEndBarH, u); if (L.barH < 2) L.barH = 2;
    L.barX = cx - L.barW / 2; L.barY = cy + Px(kEndBarDy, u);
    L.bandY0 = cy - Px(kBandUp, u); L.bandY1 = cy + Px(kBandDown + styleDy, u);
    int y0 = L.bandY0, y1 = L.bandY1;
    for (const Elem& e : L.e) if (e.on) { if (e.y - L.blur < y0) y0 = e.y - L.blur; if (e.y + e.h + L.blur > y1) y1 = e.y + e.h + L.blur; }
    if (L.barY + L.barH + 2 > y1) y1 = L.barY + L.barH + 2;
    if (y0 < 0) y0 = 0; if (y1 > (int)H) y1 = (int)H;
    const int bw = (int)W < kLayerMaxSide ? (int)W : kLayerMaxSide;
    L.bx = cx - bw / 2; if (L.bx < 0) L.bx = 0;
    L.bw = bw; L.by = y0; L.bh = y1 - y0 > kLayerMaxSide ? kLayerMaxSide : y1 - y0;
    return L;
}
// the band's opacity at screen column x: 0 at the edges, 150 / 255 at the centre (mock_sm.py B_end: two horizontal ramps)
inline unsigned BandAlpha(int x, unsigned W) {
    const float h = (float)W / 2.0f;
    if (h <= 0) return 0;
    const float t = x < (int)W / 2 ? (float)x / h : (float)((int)W - x) / h;
    const float a = 150.0f * (t < 0 ? 0 : t > 1 ? 1 : t);
    return (unsigned)(a + 0.5f);
}
// 2.0.16-test11: the layer's opacity: the end card's pop-up / dismiss fade (Boss Rematch sends Style Meter's rule, shared/result_card.h);
// the run HUD and an older sender (version < 3) are drawn at full opacity
inline float LayerAlpha(const N3RushHud& h) {
    if (h.mode != N3HUD_SUMMARY || h.version < 3) return 1.0f;
    const int a = h.alphaPermille < 0 ? 0 : h.alphaPermille > 1000 ? 1000 : h.alphaPermille;
    return (float)a / 1000.0f;
}
// what changed since the last render (the drawing re-renders only then): mode, texts, sizes, the bar
inline uint64_t Key(const N3RushHud& h, unsigned W, unsigned H) {
    uint64_t k = 1469598103934665603ull;
    auto mix = [&](const void* p, size_t n) { const uint8_t* b = (const uint8_t*)p; for (size_t i = 0; i < n; ++i) { k ^= b[i]; k *= 1099511628211ull; } };
    if (h.mode == N3HUD_RUN) {
        RunText t; BuildRunText(h, t);
        const RunPlace p = PlaceOf(h); mix(&p, sizeof p);
        mix(t.tag, sizeof t.tag); mix(t.name, sizeof t.name); mix(t.num, sizeof t.num); mix(t.label, sizeof t.label); const uint8_t r = t.ramp; mix(&r, 1);
        const PickText pk = BuildPickText(h); mix(pk.s, sizeof pk.s);
    } else if (h.mode == N3HUD_SUMMARY) {
        EndText t; BuildEndText(h, t);
        mix(t.tag, sizeof t.tag); mix(t.title, sizeof t.title); mix(t.stats, sizeof t.stats); mix(t.note, sizeof t.note); mix(t.style, sizeof t.style); mix(&t.segs, sizeof t.segs); mix(t.seg, sizeof t.seg);
    }
    mix(&h.mode, sizeof h.mode); mix(&W, sizeof W); mix(&H, sizeof H);
    return k;
}

}  // namespace rushhud
