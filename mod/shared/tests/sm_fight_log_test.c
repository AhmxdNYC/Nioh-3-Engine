// sm_fight_log_calc.h: Style Meter's recent fight ring (the "stylemeter" service's fight_log) - seq order, clamps, names, the "after" cut, overflow,
// each fight's points and time at each rank (Boss Rush's whole-run score).
#include <stdio.h>
#include <string.h>
#include "../sm_fight_log_calc.h"

static int fails, checks;
#define CHECK(c) do { ++checks; if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); ++fails; } } while (0)
static SmFightRing r;
static N3SmFightLog out;

int main(void) {
    out.size = sizeof out;
    CHECK(SmFightCopy(&r, 0, &out) == 0 && out.lastSeq == 0 && out.n == 0);  // nothing yet
    CHECK(SmFightPush(&r, 4, 4.62f, 83000.4, 0, "Yamata no Orochi") == 1);
    CHECK(SmFightPush(&r, 9, 9.f, -5.0, 3, 0) == 2);  // grade / score clamped, no name, bad time = 0
    CHECK(SmFightCopy(&r, 0, &out) == 2 && out.lastSeq == 2);
    CHECK(out.f[0].seq == 1 && out.f[0].grade == 4 && out.f[0].score == 4.62f && out.f[0].ms == 83000 && !strcmp(out.f[0].name, "Yamata no Orochi"));
    CHECK(out.f[1].seq == 2 && out.f[1].grade == 6 && out.f[1].score == 7.f && out.f[1].ms == 0 && out.f[1].hits == 3 && out.f[1].name[0] == 0);
    CHECK(SmFightCopy(&r, 1, &out) == 1 && out.f[0].seq == 2);  // only the newer one
    CHECK(SmFightCopy(&r, 2, &out) == 0 && out.lastSeq == 2);   // up to date
    CHECK(SmFightCopy(&r, 7, &out) == 0);                       // a baseline past the end (another session's): nothing
    CHECK(SmFightPush(&r, -3, -1.f, 1000, 0, "") == 3);
    CHECK(SmFightCopy(&r, 2, &out) == 1 && out.f[0].grade == 0 && out.f[0].score == 0.f);
    {   float nan = 0.f; nan = nan / nan;  // a NaN score is 0
        SmFightPush(&r, 2, nan, 1, 0, "x"); CHECK(SmFightCopy(&r, 3, &out) == 1 && out.f[0].score == 0.f); }
    {   char lng[200]; memset(lng, 'a', sizeof lng); lng[199] = 0;  // a long name is cut, terminated
        SmFightPush(&r, 1, 1.5f, 1, 0, lng); CHECK(SmFightCopy(&r, 4, &out) == 1 && strlen(out.f[0].name) == sizeof out.f[0].name - 1); }
    // overflow: more fights than the ring keeps since the baseline: the newest N3SMFIGHTLOG_MAX, oldest first, in seq order
    for (int i = 0; i < 300; ++i) SmFightPush(&r, i % 7, (float)(i % 7), 1000, 0, "b");
    CHECK(r.lastSeq == 305);
    CHECK(SmFightCopy(&r, 0, &out) == N3SMFIGHTLOG_MAX && out.f[0].seq == 305 - N3SMFIGHTLOG_MAX + 1 && out.f[N3SMFIGHTLOG_MAX - 1].seq == 305);
    { int ok = 1; for (int i = 1; i < out.n; ++i) ok &= out.f[i].seq == out.f[i - 1].seq + 1; CHECK(ok); }
    CHECK(SmFightCopy(&r, 300, &out) == 5 && out.f[0].seq == 301 && out.f[4].seq == 305);
    // points / penalty / time average / time at each rank of the newest fight (2.0.28 whole-run score)
    {   static SmFightRing q; const float pct[7] = {10.f, 0.f, 20.f, 30.f, 40.f, 0.f, 0.f}; float nanv = 0.f; nanv = nanv / nanv;
        SmFightPushPts(&q, 5.f, 0.f, 1.f, pct, 1000);  // no fight yet: nothing
        CHECK(q.lastSeq == 0);
        SmFightPush(&q, 3, 3.4f, 60000.0, 2, "P");
        SmFightPushPts(&q, 4321.5f, 0.25f, 3.6f, pct, 60000.0);
        CHECK(SmFightCopy(&q, 0, &out) == 1 && out.f[0].pts == 4321.5f && out.f[0].penalty == 0.25f && out.f[0].rawAvg == 3.6f);
        CHECK(out.f[0].atRankMs[0] == 6000 && out.f[0].atRankMs[2] == 12000 && out.f[0].atRankMs[3] == 18000 && out.f[0].atRankMs[4] == 24000 && out.f[0].atRankMs[6] == 0);
        SmFightPush(&q, 0, 0.f, 1000.0, 0, "N");
        SmFightPushPts(&q, -80.f, -1.f, 9.f, 0, 1000.0);  // points may be < 0; a bad penalty = 0, the average clamped, no pctAt = no time
        CHECK(SmFightCopy(&q, 1, &out) == 1 && out.f[0].pts == -80.f && out.f[0].penalty == 0.f && out.f[0].rawAvg == 7.f && out.f[0].atRankMs[0] == 0);
        SmFightPush(&q, 0, 0.f, 1000.0, 0, "M"); SmFightPushPts(&q, nanv, 0.f, 0.f, pct, 1000.0);
        CHECK(SmFightCopy(&q, 2, &out) == 1 && out.f[0].pts == 0.f);  // NaN points = 0
        CHECK(SmFightCopy(&q, 0, &out) == 3 && out.f[0].pts == 4321.5f);  // the older fights keep theirs
    }
    printf("sm_fight_log: %d checks, %d failed\n", checks, fails);
    return fails ? 1 : 0;
}
