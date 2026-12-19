// rushhud_test.cpp - Boss Rush HUD rows and layout (overlay/rushhud_calc.h): every position fits 720p..4K (and ultrawide / 16:10)
// inside its zone, clear of the game HUD and the top-right corner note, at a readable size; the rows say what the run is doing.
#include <cstdio>
#include <cstring>
#include "../../overlay/rushhud_calc.h"

static int g_fail = 0, g_checks = 0;
#define CHECK(c) do { ++g_checks; if (!(c)) { ++g_fail; std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)

static N3RushHud Base(int mode) {
    N3RushHud h{};
    h.size = sizeof h; h.version = N3RUSHHUD_VERSION; h.mode = mode;
    h.cur = 2; h.total = 10; h.cleared = 2; h.runMs = 754300; h.bossMs = 63400; h.phase = N3HUD_FIGHTING;
    h.speedPct = 130;
    std::snprintf(h.diff, sizeof h.diff, "Nightmare");
    std::snprintf(h.boss, sizeof h.boss, "Takeda Shingen, the Tiger of Kai (long)");
    std::snprintf(h.speedEvent, sizeof h.speedEvent, "Overdrive");
    std::snprintf(h.outcomeText, sizeof h.outcomeText, "Cleared");
    h.nSplits = 10;
    for (int i = 0; i < N3RUSHHUD_MAX_SPLITS; ++i) {
        std::snprintf(h.split[i].name, sizeof h.split[i].name, "Boss number %d with a rather long name", i + 1);
        h.split[i].ms = 60000u + (uint32_t)i * 1234u;
        h.split[i].state = i < 2 ? N3HUD_SPLIT_CLEARED : i == 2 ? N3HUD_SPLIT_CURRENT : N3HUD_SPLIT_PENDING;
    }
    return h;
}
static bool Has(const rushhud::Row* r, int n, const char* text) {
    for (int i = 0; i < n; ++i) if (std::strstr(r[i].l, text) || std::strstr(r[i].r, text)) return true;
    return false;
}

static void Fits(unsigned W, unsigned H, int pos, const N3RushHud& h, const char* what) {
    rushhud::Row rows[rushhud::kMaxRows];
    const int cap = rushhud::Capacity(W, H, pos);
    const int n = rushhud::BuildRows(h, rows, cap);
    const rushhud::Layout L = rushhud::Place(W, H, pos, n, rushhud::Cols(rows, n));
    const rushhud::Zone z = rushhud::ZoneFor(pos);
    const bool ok = n > 0 && L.rows == n && L.x >= 0 && L.y >= 0 && L.x + L.w <= (float)W && L.y + L.h <= (float)H &&
                    L.x >= z.x0 * W - 0.5f && L.x + L.w <= z.x1 * W + 0.5f && L.y >= z.y0 * H - 0.5f && L.y + L.h <= z.y1 * H + 0.5f &&
                    L.scale >= 1.0f && L.cols >= 24;
    CHECK(ok);
    for (const rushhud::Zone& a : rushhud::kAvoid) CHECK(!rushhud::Overlaps(L, W, H, a));
    for (int i = 0; i < L.rows; ++i) {  // every row's text stays inside the panel
        const int rl = (int)std::strlen(rows[i].r), k = rushhud::ClipLeft(rows[i], L.cols);
        CHECK(k + (rl ? rl + 2 : 0) <= L.cols || k == 0);
        CHECK(L.pad + (float)L.cols * rushhud::kGlyphW * L.scale <= L.w - L.pad + 0.5f);
    }
    if (!ok) std::printf("  %ux%u pos %d %s: n %d rows %d x %.0f y %.0f w %.0f h %.0f s %.2f cols %d\n", W, H, pos, what, n, L.rows, L.x, L.y, L.w, L.h, L.scale, L.cols);
}

int main() {
    const unsigned res[][2] = {{1280, 720}, {1366, 768}, {1600, 900}, {1920, 1080}, {1920, 1200}, {2560, 1080}, {2560, 1440}, {3440, 1440}, {3840, 1600}, {3840, 2160}, {1280, 800}};
    for (auto& r : res)
        for (int pos = 0; pos < N3HUD_POS_COUNT; ++pos) {
            N3RushHud run = Base(N3HUD_RUN);
            Fits(r[0], r[1], pos, run, "run fighting");
            run.phase = N3HUD_QUEUED; run.nextSecs = -1;
            std::snprintf(run.status, sizeof run.status, "Waiting: the player is in a game menu or a cutscene and cannot travel now (gate)");
            run.cur = 9;
            Fits(r[0], r[1], pos, run, "run queued + status + splits");
            N3RushHud sum = Base(N3HUD_SUMMARY);
            sum.nSplits = N3RUSHHUD_MAX_SPLITS;
            std::snprintf(sum.status, sizeof sum.status, "Died to Boss number 7 with a rather long name after 1:02.3");
            Fits(r[0], r[1], pos, sum, "summary 96");
            sum.nSplits = 3; sum.status[0] = 0;
            Fits(r[0], r[1], pos, sum, "summary 3");
        }
    // readable: 1x (8x16 glyphs) at 720p, larger with the height
    CHECK(rushhud::ScaleFor(720) == 1.0f && rushhud::ScaleFor(1080) == 1.25f && rushhud::ScaleFor(2160) == 2.5f);
    CHECK(rushhud::Capacity(1280, 720, N3HUD_POS_LEFT) >= 12 && rushhud::Capacity(1280, 720, N3HUD_POS_TOP) >= 5);

    // time text
    char b[20];
    CHECK(!std::strcmp(rushhud::Time(0, b, sizeof b), "0:00.0"));
    CHECK(!std::strcmp(rushhud::Time(83400, b, sizeof b), "1:23.4"));
    CHECK(!std::strcmp(rushhud::Time(723000, b, sizeof b), "12:03.0"));
    CHECK(!std::strcmp(rushhud::Time(3723000, b, sizeof b), "1:02:03"));

    // run rows: progress, run timer, difficulty, live speed event, current boss + its timer, last splits
    rushhud::Row rows[rushhud::kMaxRows];
    N3RushHud h = Base(N3HUD_RUN);
    int n = rushhud::BuildRows(h, rows, rushhud::kMaxRows);
    CHECK(n == 5);
    CHECK(!std::strcmp(rows[0].l, "BOSS RUSH  3/10") && !std::strcmp(rows[0].r, "12:34.3"));
    CHECK(!std::strcmp(rows[1].l, "Nightmare") && !std::strcmp(rows[1].r, "130% Overdrive") && rows[1].rc == rushhud::cRed);
    CHECK(!std::strncmp(rows[2].l, "Takeda", 6) && !std::strcmp(rows[2].r, "1:03.4"));
    CHECK(Has(rows, n, " 1. Boss number 1") && Has(rows, n, " 2. Boss number 2") && !Has(rows, n, " 3. Boss"));
    h.speedEvent[0] = 0; h.speedPct = 100;
    n = rushhud::BuildRows(h, rows, rushhud::kMaxRows);
    CHECK(rows[1].r[0] == 0);
    // Next: <boss> in N, now, waiting (+ why)
    h.phase = N3HUD_QUEUED; h.nextSecs = 5;
    n = rushhud::BuildRows(h, rows, rushhud::kMaxRows);
    CHECK(!std::strncmp(rows[2].l, "Next: Takeda", 12) && !std::strcmp(rows[2].r, "in 5"));
    h.nextSecs = 0;
    rushhud::BuildRows(h, rows, rushhud::kMaxRows);
    CHECK(!std::strcmp(rows[2].r, "now"));
    h.nextSecs = -1; std::snprintf(h.status, sizeof h.status, "game menu open");
    n = rushhud::BuildRows(h, rows, rushhud::kMaxRows);
    CHECK(!std::strcmp(rows[2].r, "waiting") && !std::strcmp(rows[3].l, "game menu open") && n == 6);
    h.phase = N3HUD_STARTING;
    rushhud::BuildRows(h, rows, rushhud::kMaxRows);
    CHECK(!std::strcmp(rows[2].r, "starting"));
    // only the last kRunSplits splits
    h.cur = 8; h.phase = N3HUD_FIGHTING;
    for (int i = 0; i < 8; ++i) h.split[i].state = N3HUD_SPLIT_CLEARED;
    n = rushhud::BuildRows(h, rows, rushhud::kMaxRows);
    CHECK(n == 3 + rushhud::kRunSplits && Has(rows, n, " 6. ") && Has(rows, n, " 8. ") && !Has(rows, n, " 5. "));

    // summary card: outcome, total time, k/N, every split (died / not reached), why; "+N more" when the zone is short
    N3RushHud s = Base(N3HUD_SUMMARY);
    s.outcome = N3HUD_OUT_DIED; std::snprintf(s.outcomeText, sizeof s.outcomeText, "Died");
    s.split[2].state = N3HUD_SPLIT_DIED; s.nSplits = 4;
    std::snprintf(s.status, sizeof s.status, "died to Boss number 3");
    n = rushhud::BuildRows(s, rows, rushhud::kMaxRows);
    CHECK(n == 2 + 4 + 1);
    CHECK(!std::strcmp(rows[0].l, "BOSS RUSH  Died") && rows[0].lc == rushhud::cOrange && !std::strcmp(rows[1].r, "2/10 bosses"));
    CHECK(!std::strcmp(rows[4].r, "died") && rows[4].rc == rushhud::cRed && !std::strcmp(rows[5].r, "-") && !std::strcmp(rows[6].l, "died to Boss number 3"));
    s.nSplits = 40;
    n = rushhud::BuildRows(s, rows, 8);
    CHECK(n == 8 && Has(rows, n, "+36 more") && !std::strcmp(rows[7].l, "died to Boss number 3"));
    s.mode = N3HUD_HIDE;
    CHECK(rushhud::BuildRows(s, rows, rushhud::kMaxRows) == 0);

    std::printf("rushhud_test: %d checks, %d failed\n", g_checks, g_fail);
    return g_fail ? 1 : 0;
}
