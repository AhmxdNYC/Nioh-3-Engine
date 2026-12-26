// reach_test.cpp - a boss no mission of the list belongs to, once his trip is under way (bossrush/one/reach_calc.h). Built and run by build.bat.
#include <cstdio>
#include "../one/reach_calc.h"
using namespace reach;
static int g_n, g_bad; static uint64_t g_t = 1000;
#define CHECK(c) do { ++g_n; if (!(c)) { ++g_bad; printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)
static Event Pass(Run& r, const In& i, uint64_t ms) { for (uint64_t e = g_t + ms; g_t < e; g_t += 50) if (const Event v = Step(r, i, g_t)) return v; return kNothing; }
static In Home() { In i = {}; i.sessions = 3; i.losses = 2; i.refusals = 7; i.ends = 5; i.begins = 9; i.deaths = 1; i.player = true; return i; }
static Run Fight(In& i) { i = Home(); Run r; Begin(r, i); i.trip = N3TRIPS_ST_RUNNING; Pass(r, i, 100); i.trip = N3TRIPS_ST_ARRIVED; ++i.sessions; ++i.begins; CHECK(Pass(r, i, 100) == kStarted && r.st == kFighting); return r; }
int main() {
    In i = Home(); Run r;
    CHECK(Pass(r, i, 9000) == kNothing);  // nothing of ours runs
    // the save, the way: however long; then the fight
    Begin(r, i); i.trip = N3TRIPS_ST_PENDING; CHECK(Pass(r, i, 90000) == kNothing); i.trip = N3TRIPS_ST_RUNNING; i.loading = true; i.player = false; CHECK(Pass(r, i, 90000) == kNothing);
    // it does not begin: refused, he could not be placed, or nothing at all
    ++i.refusals; CHECK(Pass(r, i, 100) == kNotStarted && r.st == kOff && Pass(r, i, 9000) == kNothing);
    i = Home(); Begin(r, i); ++i.bossRefused; CHECK(Pass(r, i, 100) == kBossRefused && r.st == kOff);
    i = Home(); Begin(r, i); CHECK(Pass(r, i, kStartMs - 1000) == kNothing && Pass(r, i, 3000) == kNotStarted);
    // the last fight's "defeated" and its counters say nothing about this one
    i = Home(); i.trip = N3TRIPS_ST_BOSS_DEAD; Begin(r, i); CHECK(Pass(r, i, 100) == kNothing); ++i.ends; ++i.sessions; CHECK(Pass(r, i, 100) == kStarted && Pass(r, i, 9000) == kNothing);
    i.trip = 0; Pass(r, i, 100); i.trip = N3TRIPS_ST_BOSS_DEAD; CHECK(Pass(r, i, 100) == kWon && r.st == kOver);
    // won by the end of the boss fight; a boss with a second form is not dead yet
    r = Fight(i); ++i.ends; CHECK(Pass(r, i, 2000) == kNothing); ++i.begins; CHECK(Pass(r, i, 60000) == kNothing); ++i.ends; CHECK(Pass(r, i, 2900) == kNothing && Pass(r, i, 300) == kWon);
    // its end stays ours while the player stands there; the next trip, home, or far away ends it
    CHECK(Pass(r, i, 600000) == kNothing && r.st == kOver); { Run a = r; In j = i; j.trip = N3TRIPS_ST_RETURNING; CHECK(Pass(a, j, 100) == kGone && a.st == kOff); }
    { Run a = r; In j = i; j.trip = N3TRIPS_ST_PENDING; CHECK(Pass(a, j, 100) == kGone); } { Run a = r; In j = i; j.away = true; CHECK(Pass(a, j, 2900) == kNothing && Pass(a, j, 300) == kGone); }
    // lost: also when the win settles at the same moment
    r = Fight(i); ++i.losses; CHECK(Pass(r, i, 100) == kLost && r.st == kOver && Pass(r, i, 60000) == kNothing);
    r = Fight(i); ++i.ends; CHECK(Pass(r, i, kSettleMs - 50) == kNothing); ++i.deaths; CHECK(Pass(r, i, 100) == kLost);
    // in the middle of it: a short load is nothing; the title, the way home and the tool gone are
    r = Fight(i); i.loading = true; i.player = false; CHECK(Pass(r, i, 60000) == kNothing); i.loading = false; CHECK(Pass(r, i, 1000) == kNothing); i.player = true; CHECK(Pass(r, i, 60000) == kNothing);
    i.player = false; CHECK(Pass(r, i, 4000) == kGone); r = Fight(i); i.trip = N3TRIPS_ST_RETURNING; CHECK(Pass(r, i, 100) == kGone); r = Fight(i); i.trip = -1; CHECK(Pass(r, i, 100) == kGone);
    printf("reach_test: %d checks, %d failed\n", g_n, g_bad);
    return g_bad != 0;
}
