// rush_style_test.cpp - Boss Rush end card's Style line (bossrush/bossrush_style_calc.h): ONE final style score and ONE rank
// for the whole run. The rank is graded by the Style Meter's real rules (style_result.h SrGradeTime, what Nioh3StyleMeter_GradeRun runs,
// with the default [StyleMeter] Result* settings). Baseline, time weighting, hits, not cleared, unrated fights, off / not rating, the wait
// for the last result, no Style Meter = no line; and FillHud passing the line to the card (bossrush_hud_calc.h).
#include <cstdio>
#include <cstring>
#include <string>
#include "bossrush/bossrush_calc.h"
#include "bossrush/bossrush_hud_calc.h"
#include "shared/sm_fight_log_calc.h"
#define _Static_assert static_assert  // the meter's C headers, compiled as C++ here (test only: the Boss Rematch TUs never include them)
#include "style_meter/style_meter.h"
#include "style_meter/style_result.h"

static int checks = 0, fails = 0;
#define CHECK(c) do { ++checks; if (!(c)) { ++fails; std::printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)
using namespace brush;

// = style_fight_log.h SmGradeRun with the default settings
static int RealGrade(const N3SmRunGradeIn* in, N3SmRunGradeOut* out) {
    const SrGraded g = SrGradeTime(in->atRankMs, in->ms, in->area, SR_HOLD_PCT, SR_HOLD_MID_PCT, SR_HOLD_SSS_PCT, in->penalty, in->capHits);
    out->grade = g.grade; out->score = g.score; return 1;
}
static N3SmRunGradeIn g_lastIn;
static int SpyGrade(const N3SmRunGradeIn* in, N3SmRunGradeOut* out) { g_lastIn = *in; return RealGrade(in, out); }
static int FailGrade(const N3SmRunGradeIn*, N3SmRunGradeOut*) { return 0; }

static SmFightRing g_ring;
static N3SmFightLog g_log;
// one fight: ms long, pct[] % at each rank, its points / hits (penalty = hits x 0.125, the default ResultHitPenalty)
static void Fight(double ms, std::initializer_list<float> pct, float pts, uint32_t hits = 0, float rawAvg = 3.f) {
    float p[7] = {}; int i = 0; for (float v : pct) if (i < 7) p[i++] = v;
    int top = 0; for (int r = 0; r < 7; ++r) if (p[r] > 0) top = r;
    SmFightPush(&g_ring, top, (float)top, ms, hits, "Boss");
    SmFightPushPts(&g_ring, pts, hits * 0.125f, rawAvg, p, ms);
}
// the meter's answer, like Nioh3StyleMeter_FightLog
static const N3SmFightLog* Query(uint32_t after, int on = 1, int rating = 1, int fightOn = 0, int delay = 3000) {
    g_log.size = sizeof g_log; g_log.version = N3SMFIGHTLOG_VERSION;
    g_log.on = on; g_log.rating = rating; g_log.fightOn = fightOn; g_log.endDelayMs = delay;
    SmFightCopy(&g_ring, after, &g_log);
    return &g_log;
}
static StyleRun Start() { StyleRun s; StyleRunStart(s, Query(0xFFFFFFFFu)); return s; }
static std::string Line(const StyleRun& s, int cleared, bool runCleared = true, uint64_t since = 99999, const N3SmFightLog* log = nullptr, N3SmGradeRunFn g = RealGrade) {
    char b[sizeof(N3RushHud::style)]; StyleLine(s, log ? log : Query(s.base), g, cleared, runCleared, since, b, sizeof b); return b;
}
static const std::string D = "   \xC2\xB7   ";  // the card's separator

int main() {
    // ---- the number format ----
    {   char b[32];
        StyleThousands(0, b, sizeof b); CHECK(!std::strcmp(b, "0"));
        StyleThousands(999, b, sizeof b); CHECK(!std::strcmp(b, "999"));
        StyleThousands(1000, b, sizeof b); CHECK(!std::strcmp(b, "1,000"));
        StyleThousands(12340, b, sizeof b); CHECK(!std::strcmp(b, "12,340"));
        StyleThousands(1234567, b, sizeof b); CHECK(!std::strcmp(b, "1,234,567"));
        StyleThousands(-5, b, sizeof b); CHECK(!std::strcmp(b, "0"));
        StyleThousands(1234567, b, 4); CHECK(std::strlen(b) == 3); }  // a short buffer: cut, terminated

    // ---- fights before the run (earlier in the session) are not the run's ----
    Fight(90000, {0, 0, 0, 0, 0, 0, 100}, 9000);
    StyleRun s = Start();
    CHECK(s.armed && s.base == 1 && !s.offSeen && !s.noRateSeen);
    StyleRunTick(s, Query(0xFFFFFFFFu));

    // ---- one fight = that fight's own grade; the score = its points ----
    Fight(60000, {0, 0, 0, 0, 100}, 12340.4f);  // 60 s all at S, 0 hits
    CHECK(Line(s, 1) == "Final style score 12,340" + D + "Rank S");

    // ---- time weighting: a 10 s SSS fight and a 170 s B fight. A mean of grades would say S ((6 + 2) / 2); as one 180 s run only 5.6 %
    // of it was above B (the meter's mid share needs 30 %): B. The score is the plain sum of points.
    {   StyleRun t = Start();
        Fight(10000, {0, 0, 0, 0, 0, 0, 100}, 800);
        Fight(170000, {0, 0, 100}, 2100);
        CHECK(Line(t, 2, true, 99999, nullptr, SpyGrade) == "Final style score 2,900" + D + "Rank B");
        CHECK(g_lastIn.ms == 180000 && g_lastIn.atRankMs[6] == 10000 && g_lastIn.atRankMs[2] == 170000 && g_lastIn.penalty == 0.f && g_lastIn.capHits == 0);
        // the same two fights the other way round: the same run
        StyleRun u = Start(); Fight(170000, {0, 0, 100}, 2100); Fight(10000, {0, 0, 0, 0, 0, 0, 100}, 800);
        CHECK(Line(u, 2) == "Final style score 2,900" + D + "Rank B"); }

    // ---- the run as one fight: two 25 s SSS fights are A each (the meter's 30 s at S+ rule), the 50 s run is SSS ----
    {   StyleRun t = Start();
        Fight(25000, {0, 0, 0, 0, 0, 0, 100}, 3000); Fight(25000, {0, 0, 0, 0, 0, 0, 100}, 3100);
        CHECK(Line(t, 2) == "Final style score 6,100" + D + "Rank SSS"); }

    // ---- hits: the penalty and the cap are per fight, time-weighted, not the run's total ----
    {   StyleRun t = Start();  // 3 x 60 s at SSS, one fight with 1 hit: 0.33 hits per fight -> no cap (one 1-hit card alone would be SS at most)
        Fight(60000, {0, 0, 0, 0, 0, 0, 100}, 5000, 1); Fight(60000, {0, 0, 0, 0, 0, 0, 100}, 5000); Fight(60000, {0, 0, 0, 0, 0, 0, 100}, 5000);
        CHECK(Line(t, 3, true, 99999, nullptr, SpyGrade) == "Final style score 15,000" + D + "Rank SSS");  // 7.00 - 0.125 / 3 = 6.96: floor 6 = SSS
        CHECK(g_lastIn.capHits == 0 && g_lastIn.penalty > 0.0416f && g_lastIn.penalty < 0.0417f); }
    {   StyleRun t = Start();  // 2 x 60 s at S, 4 hits in one: 2 hits per fight on average -> the meter's 2-hit cap: A
        Fight(60000, {0, 0, 0, 0, 100}, 3000, 4); Fight(60000, {0, 0, 0, 0, 100}, 3000);
        CHECK(Line(t, 2, true, 99999, nullptr, SpyGrade) == "Final style score 6,000" + D + "Rank A");
        CHECK(g_lastIn.capHits == 2 && g_lastIn.penalty == 0.25f); }
    {   StyleRun t = Start();  // 3 hits in a 5 s fight barely count against a 175 s clean one (S 4.65 - 0.01; a 3-hit card alone is capped at A)
        Fight(5000, {0, 0, 0, 0, 100}, 100, 3); Fight(175000, {0, 0, 0, 0, 80, 20}, 7000);
        CHECK(Line(t, 2, true, 99999, nullptr, SpyGrade) == "Final style score 7,100" + D + "Rank S" && g_lastIn.capHits == 0); }

    // ---- negative points: a fight can lose more than it earned; the run's score never shows below 0 ----
    {   StyleRun t = Start(); Fight(30000, {100}, -400); Fight(30000, {100}, 150);
        CHECK(Line(t, 2) == "Final style score 0" + D + "Rank D"); }

    // ---- a failed run: the score so far, marked not cleared (the fight the player died in is dropped by the meter: not in the log) ----
    {   StyleRun t = Start(); Fight(60000, {0, 0, 0, 0, 100}, 4200);
        CHECK(Line(t, 1, false) == "Final style score 4,200" + D + "Rank S" + D + "not cleared");
        StyleRun z = Start();  // died to the first boss: nothing rated
        CHECK(Line(z, 0, false) == "Final style score: no fight rated" + D + "not cleared");
        CHECK(Line(z, 0, true) == "Final style score: no fight rated"); }

    // ---- unrated fights (a cleared boss with no result card): left out, said ----
    {   StyleRun t = Start(); Fight(60000, {0, 0, 0, 0, 100}, 4200); Fight(60000, {0, 0, 0, 0, 100}, 4200);
        CHECK(Line(t, 3, true, 3000 + kStyleGraceMs) == "Final style score 8,400" + D + "Rank S" + D + "2 of 3 fights rated");
        CHECK(Line(t, 3, false, 3000 + kStyleGraceMs) == "Final style score 8,400" + D + "Rank S" + D + "not cleared" + D + "2 of 3 fights rated");
        CHECK(Line(t, 1) == "Final style score 8,400" + D + "Rank S");  // more cards than cleared entries (a duo / 2nd form): no count
        // ---- the last result still coming: the meter's end wait, or fewer results than cleared bosses inside the wait ----
        CHECK(Line(t, 2, true, 100, Query(t.base, 1, 1, 1)) == "Final style score: rating the last fight...");
        CHECK(Line(t, 3, true, 100) == "Final style score: rating the last fight...");
        CHECK(Line(t, 3, true, 3000 + kStyleGraceMs - 1) == "Final style score: rating the last fight...");
        CHECK(Line(t, 3, true, 3000 + kStyleGraceMs, Query(t.base, 1, 1, 0, 8000)) == "Final style score: rating the last fight...");  // ResultEndDelayMs 8000
        CHECK(Line(t, 2, true, 60000, Query(t.base, 1, 1, 1)) == "Final style score 8,400" + D + "Rank S"); }  // a fight stuck "on" does not hold it forever

    // ---- the meter off at the start, at any moment of the run, or now: no score, never a partial one ----
    {   StyleRun o; StyleRunStart(o, Query(0xFFFFFFFFu, 0)); CHECK(o.armed && o.offSeen);
        CHECK(Line(o, 3) == "Style Meter was off: no final style score"); }
    {   StyleRun o = Start(); StyleRunTick(o, Query(0xFFFFFFFFu, 0)); StyleRunTick(o, Query(0xFFFFFFFFu));
        Fight(60000, {0, 0, 0, 0, 0, 0, 100}, 9999);
        CHECK(o.offSeen && Line(o, 1) == "Style Meter was off: no final style score"); }
    {   StyleRun o = Start(); CHECK(Line(o, 0, true, 99999, Query(o.base, 0)) == "Style Meter was off: no final style score"); }
    // ---- on but not rating (ResultCard off): says why ----
    {   StyleRun c; StyleRunStart(c, Query(0xFFFFFFFFu, 1, 0)); CHECK(c.noRateSeen && !c.offSeen);
        CHECK(Line(c, 2) == "No final style score (Style Meter's boss result card is off)"); }
    {   StyleRun c = Start(); StyleRunTick(c, Query(0xFFFFFFFFu, 1, 0));
        CHECK(Line(c, 2) == "No final style score (Style Meter's boss result card is off)"); }
    // ---- no Style Meter (or one without the log / the grader) at the start or at the end: no line at all ----
    {   StyleRun n; StyleRunStart(n, nullptr); StyleRunTick(n, Query(0xFFFFFFFFu)); CHECK(!n.armed && Line(n, 3).empty()); }
    {   StyleRun n = Start(); char b[96] = "x"; StyleLine(n, nullptr, RealGrade, 3, true, 99999, b, sizeof b); CHECK(!b[0]); }
    {   StyleRun n = Start(); Fight(60000, {0, 0, 0, 0, 100}, 10); CHECK(Line(n, 1, true, 99999, nullptr, nullptr).empty() && Line(n, 1, true, 99999, nullptr, FailGrade).empty()); }
    // ---- a fresh run takes a new baseline and forgets the last run's flags and fights ----
    {   StyleRun r; StyleRunStart(r, Query(0xFFFFFFFFu, 0)); StyleRunStart(r, Query(0xFFFFFFFFu)); CHECK(r.armed && !r.offSeen && r.base == g_ring.lastSeq);
        CHECK(Line(r, 0) == "Final style score: no fight rated");
        Fight(60000, {0, 0, 0, 100}, 1500); CHECK(Line(r, 1) == "Final style score 1,500" + D + "Rank A"); }
    // ---- one-shot fights only (no fight time): points count, the rank is D (the meter grades no time as D) ----
    {   StyleRun t = Start(); Fight(0, {}, 250); Fight(0, {}, 250, 2);
        CHECK(Line(t, 2, true, 99999, nullptr, SpyGrade) == "Final style score 500" + D + "Rank D" && g_lastIn.capHits == 1 && g_lastIn.penalty == 0.125f); }
    // ---- the longest line fits the card's field (N3RushHud.style) ----
    {   N3SmFightLog L{}; L.size = sizeof L; L.on = L.rating = 1; L.n = 95;
        for (int i = 0; i < 95; ++i) { L.f[i].seq = (uint32_t)i + 1; L.f[i].ms = 60000; L.f[i].atRankMs[6] = 60000; L.f[i].pts = 99999.f; }
        StyleRun a; a.armed = true; char b[sizeof(N3RushHud::style)]; StyleLine(a, &L, RealGrade, 96, false, 99999, b, sizeof b);
        CHECK(std::string(b) == "Final style score 9,499,905" + D + "Rank SSS" + D + "not cleared" + D + "95 of 96 fights rated" && std::strlen(b) < sizeof b - 1); }
    // ---- FillHud: the line goes on the end card only (not the run HUD) ----
    {   Run r; std::vector<Entry> e(2); e[0].name = "One"; e[1].name = "Two";
        CHECK(Begin(r, e, "Story", 1000));
        HudInputs in; in.style = "Final style score 1,000   \xC2\xB7   Rank S"; N3RushHud h;
        CHECK(FillHud(r, 2000, in, h) && h.mode == N3HUD_RUN && !h.style[0]);
        Finish(r, kCleared, 3000, "every boss defeated"); in.summaryUntil = 9000;
        CHECK(FillHud(r, 4000, in, h) && h.mode == N3HUD_SUMMARY && !std::strcmp(h.style, in.style) && h.version == 4);
        in.style = nullptr; CHECK(FillHud(r, 4000, in, h) && !h.style[0]); }
    std::printf("rush_style: %d checks, %d failed\n", checks, fails);
    return fails ? 1 : 0;
}
