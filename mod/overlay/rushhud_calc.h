// rushhud_calc.h - Boss Rush HUD: the rows (text + colours) built from an N3RushHud snapshot and the panel layout for a W x H back
// buffer. Pure (no Windows, no D3D): Nioh3EngineFix/tests/rushhud_test.cpp checks the rows and that the panel fits 720p..4K inside
// its zone, clear of the game HUD (top-left bars, the bottom band) and the top-right corner note. Drawn by osd/rushhud.h.
#pragma once
#include <cstdint>
#include <cstdio>
#include <cstring>
#include "../shared/rush_hud_abi.h"

namespace rushhud {

constexpr int kGlyphW = 8, kGlyphH = 16;  // osd font cell (osd/rushhud.h checks osd::kGlyphW / kGlyphH)
constexpr int kMaxRows = 24, kMinCols = 30, kMaxCols = 46, kRunSplits = 3;
// colours 0xAABBGGRR (the overlay palette, osd/layers.h)
constexpr uint32_t cWhite = 0xFFDEE9EF, cGray = 0xFF98A3AA, cGreen = 0xFFB0D98A, cYellow = 0xFF67B5E5, cOrange = 0xFF9491F2,
                   cCyan = 0xFFB8C4CE, cRed = 0xFF7070E8, cGold = 0xFF5FB9E0;

struct Row {
    char l[kMaxCols + 1] = "";
    char r[20] = "";
    uint32_t lc = cWhite, rc = cWhite;
};

// zone fractions of the back buffer: where the panel may sit for each position (kept clear of the game HUD and the corner note)
struct Zone { float x0, y0, x1, y1; };
inline Zone ZoneFor(int pos) {
    switch (pos) {
        case N3HUD_POS_RIGHT: return {0.70f, 0.22f, 0.988f, 0.74f};  // below the top-right note, above the weapon / skill HUD
        case N3HUD_POS_TOP: return {0.32f, 0.015f, 0.68f, 0.21f};    // top centre, between the status bars and the corner note
        default: return {0.012f, 0.22f, 0.30f, 0.74f};               // left: below the health / ki bars, above the item HUD
    }
}
// areas the panel must never cover (fractions): the game's status bars, its bottom HUD band, the top-right corner note
constexpr Zone kAvoid[] = {{0.0f, 0.0f, 0.31f, 0.20f}, {0.0f, 0.78f, 1.0f, 1.0f}, {0.69f, 0.0f, 1.0f, 0.16f}};

struct Layout {
    float x = 0, y = 0, w = 0, h = 0;  // panel (pixels)
    float scale = 1, pad = 4, lineH = 18, gap = 0;
    int cols = 0, rows = 0;
};
inline float ScaleFor(unsigned H) {
    const float s = 1.25f * (float)H / 1080.0f;  // 20 px glyphs at 1080p, 40 at 4K
    return s < 1.0f ? 1.0f : s;
}
inline float PadFor(float s) { return 5.0f * s; }
inline float LineFor(float s) { return (kGlyphH + 3) * s; }
// rows that fit the zone at this size
inline int Capacity(unsigned W, unsigned H, int pos) {
    (void)W;
    const Zone z = ZoneFor(pos);
    const float s = ScaleFor(H), zh = (z.y1 - z.y0) * (float)H - 2 * PadFor(s);
    int n = (int)(zh / LineFor(s));
    return n < 1 ? 1 : n > kMaxRows ? kMaxRows : n;
}
// panel for `rows` rows of `cols` columns; shrinks the text when the zone is narrower than the text (never below 1x = 8x16 px,
// then fewer columns)
inline Layout Place(unsigned W, unsigned H, int pos, int rows, int cols) {
    Layout L;
    const Zone z = ZoneFor(pos);
    cols = cols < kMinCols ? kMinCols : cols > kMaxCols ? kMaxCols : cols;
    float s = ScaleFor(H);
    const float zw = (z.x1 - z.x0) * (float)W;
    const float need = cols * kGlyphW * s + 2 * PadFor(s);
    if (need > zw) { s = s * zw / need; if (s < 1.0f) s = 1.0f; }
    const int fit = (int)((zw - 2 * PadFor(s)) / (kGlyphW * s));  // still too wide at 1x: fewer columns (left texts clip)
    if (cols > fit) cols = fit;
    const int cap = Capacity(W, H, pos);
    L.rows = rows < 0 ? 0 : rows > cap ? cap : rows;
    L.cols = cols; L.scale = s; L.pad = PadFor(s); L.lineH = LineFor(s); L.gap = 2.0f * kGlyphW * s;
    L.w = (float)cols * kGlyphW * s + 2 * L.pad;
    L.h = (float)L.rows * L.lineH + 2 * L.pad;
    if (pos == N3HUD_POS_RIGHT) L.x = z.x1 * (float)W - L.w;
    else if (pos == N3HUD_POS_TOP) L.x = ((float)W - L.w) * 0.5f;
    else L.x = z.x0 * (float)W;
    L.y = z.y0 * (float)H;
    return L;
}

// "1:23.4", "12:03.0", "1:02:03"
inline const char* Time(uint32_t ms, char* b, size_t n) {
    const uint32_t t = ms / 100, s = t / 10, m = s / 60, h = m / 60;
    if (h) snprintf(b, n, "%u:%02u:%02u", h, m % 60, s % 60);
    else snprintf(b, n, "%u:%02u.%u", m, s % 60, t % 10);
    return b;
}
inline void Put(Row& r, uint32_t lc, const char* l, uint32_t rc = cWhite, const char* rt = "") {
    snprintf(r.l, sizeof r.l, "%s", l ? l : "");
    snprintf(r.r, sizeof r.r, "%s", rt ? rt : "");
    r.lc = lc; r.rc = rc;
}
inline uint32_t SpeedColor(int pct) { return pct > 100 ? cRed : pct < 100 ? cCyan : cGray; }
inline void SplitRow(Row& r, const N3RushHudSplit& s, int index) {
    char l[64], t[20];
    snprintf(l, sizeof l, "%2d. %.38s", index + 1, s.name);
    if (s.state == N3HUD_SPLIT_CLEARED) Put(r, cWhite, l, cGreen, Time(s.ms, t, sizeof t));
    else if (s.state == N3HUD_SPLIT_DIED) Put(r, cGray, l, cRed, "died");
    else if (s.state == N3HUD_SPLIT_CURRENT) Put(r, cYellow, l, cYellow, "now");
    else Put(r, cGray, l, cGray, "-");
}
inline int RunRows(const N3RushHud& h, Row* out, int cap) {
    int n = 0;
    char l[96], t[20], t2[20];
    auto add = [&]() -> Row* { return n < cap ? &out[n++] : nullptr; };
    if (Row* r = add()) { snprintf(l, sizeof l, "BOSS RUSH  %d/%d", h.cur + 1, h.total); Put(*r, cGold, l, cWhite, Time(h.runMs, t, sizeof t)); }
    if (Row* r = add()) {
        if (h.speedPct > 0 && h.speedEvent[0]) snprintf(t2, sizeof t2, "%d%% %.10s", h.speedPct, h.speedEvent);
        else if (h.speedPct > 0 && h.speedPct != 100) snprintf(t2, sizeof t2, "speed %d%%", h.speedPct);
        else t2[0] = 0;
        Put(*r, strcmp(h.diff, "Default") ? cOrange : cGray, h.diff, SpeedColor(h.speedPct), t2);
    }
    if (Row* r = add()) {
        if (h.phase == N3HUD_QUEUED) {
            snprintf(l, sizeof l, "Next: %.36s", h.boss);
            if (h.nextSecs > 0) { snprintf(t2, sizeof t2, "in %d", h.nextSecs); Put(*r, cYellow, l, cYellow, t2); }
            else Put(*r, cYellow, l, h.nextSecs < 0 ? cGray : cYellow, h.nextSecs < 0 ? "waiting" : "now");
        } else if (h.phase == N3HUD_STARTING) {
            Put(*r, cWhite, h.boss, cGray, "starting");
        } else {
            Put(*r, cWhite, h.boss, cWhite, Time(h.bossMs, t, sizeof t));
        }
    }
    if (h.phase == N3HUD_QUEUED && h.nextSecs < 0 && h.status[0]) if (Row* r = add()) Put(*r, cGray, h.status);
    // the last few cleared splits before the current boss
    int first = h.cur - kRunSplits;
    if (first < 0) first = 0;
    for (int i = first; i < h.cur && i < h.nSplits && i < N3RUSHHUD_MAX_SPLITS; ++i)
        if (Row* r = add()) SplitRow(*r, h.split[i], i);
    return n;
}
inline int SummaryRows(const N3RushHud& h, Row* out, int cap) {
    int n = 0;
    char l[96], t[20];
    auto add = [&]() -> Row* { return n < cap ? &out[n++] : nullptr; };
    if (Row* r = add()) {
        snprintf(l, sizeof l, "BOSS RUSH  %.20s", h.outcomeText);
        Put(*r, h.outcome == N3HUD_OUT_CLEARED ? cGreen : cOrange, l, cWhite, Time(h.runMs, t, sizeof t));
    }
    if (Row* r = add()) { snprintf(t, sizeof t, "%d/%d bosses", h.cleared, h.total); Put(*r, strcmp(h.diff, "Default") ? cOrange : cGray, h.diff, cWhite, t); }
    const int splits = h.nSplits < 0 ? 0 : h.nSplits > N3RUSHHUD_MAX_SPLITS ? N3RUSHHUD_MAX_SPLITS : h.nSplits;
    const int tail = h.status[0] ? 1 : 0;
    int room = cap - n - tail;
    if (room < 0) room = 0;
    const int shown = splits <= room ? splits : room > 0 ? room - 1 : 0;  // one row for "+N more"
    for (int i = 0; i < shown; ++i) SplitRow(out[n++], h.split[i], i);
    if (shown < splits && n < cap) { snprintf(l, sizeof l, "  +%d more", splits - shown); Put(out[n++], cGray, l); }
    if (tail && n < cap) Put(out[n++], cGray, h.status);
    return n;
}
inline int BuildRows(const N3RushHud& h, Row* out, int cap) {
    if (cap > kMaxRows) cap = kMaxRows;
    if (h.mode == N3HUD_RUN) return RunRows(h, out, cap);
    if (h.mode == N3HUD_SUMMARY) return SummaryRows(h, out, cap);
    return 0;
}
// columns the rows need: left text, a two-column gap, the right text; long left texts are clipped at draw time (ClipLeft)
inline int Cols(const Row* rows, int n) {
    int c = 0;
    for (int i = 0; i < n; ++i) {
        const int rl = (int)strlen(rows[i].r), w = (int)strlen(rows[i].l) + (rl ? rl + 2 : 0);
        if (w > c) c = w;
    }
    return c;
}
// characters of the left text that fit beside the right text in `cols` columns
inline int ClipLeft(const Row& r, int cols) {
    const int rl = (int)strlen(r.r), room = cols - (rl ? rl + 2 : 0), ll = (int)strlen(r.l);
    return ll < room ? ll : room < 0 ? 0 : room;
}
inline bool Overlaps(const Layout& L, unsigned W, unsigned H, const Zone& z) {
    const float ax0 = z.x0 * W, ay0 = z.y0 * H, ax1 = z.x1 * W, ay1 = z.y1 * H;
    return L.x < ax1 && L.x + L.w > ax0 && L.y < ay1 && L.y + L.h > ay0;
}

}  // namespace rushhud
