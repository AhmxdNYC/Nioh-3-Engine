// match_state_test.cpp - the "match" service's state (boss_rematch/match_state_calc.h): modes, the end seen by every reader, a new match
// right after one, the window's end. Built and run by build.bat.
#include <cstdio>
#include "../../boss_rematch/match_state_calc.h"
static int g_n, g_bad;
#define CHECK(c) do { ++g_n; if (!(c)) { ++g_bad; printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)
int main() {
    CHECK(MatchModeOf(false, false, false) == N3MATCH_MODE_NONE && MatchModeOf(true, false, false) == N3MATCH_MODE_FIGHT);
    CHECK(MatchModeOf(false, true, false) == N3MATCH_MODE_FIGHT && MatchModeOf(true, true, true) == N3MATCH_MODE_PRACTICE);
    uint64_t v = 0;
    CHECK(MatchPhase(v, 5) == N3MATCH_IDLE && MatchPhase(v, 500000) == N3MATCH_IDLE);
    v = MatchNext(v, N3MATCH_MODE_NONE, 1000); CHECK(MatchPhase(v, 1000) == N3MATCH_IDLE);  // nothing ran: nothing ended
    v = MatchNext(v, N3MATCH_MODE_FIGHT, 2000); CHECK(MatchPhase(v, 900000) == N3MATCH_RUNNING && MatchMode(v) == N3MATCH_MODE_FIGHT);
    v = MatchNext(v, N3MATCH_MODE_PRACTICE, 2500); CHECK(MatchPhase(v, 2500) == N3MATCH_RUNNING && MatchMode(v) == N3MATCH_MODE_PRACTICE);
    v = MatchNext(v, N3MATCH_MODE_NONE, 10000);
    CHECK(MatchMode(v) == 0 && MatchPhase(v, 10000) == N3MATCH_ENDED && MatchPhase(v, 10000) == N3MATCH_ENDED);  // a second reader sees it too
    v = MatchNext(v, N3MATCH_MODE_NONE, 10016); CHECK(MatchPhase(v, 10000 + N3MATCH_ENDED_MS - 1) == N3MATCH_ENDED);  // later ticks do not move it
    CHECK(MatchPhase(v, 10000 + N3MATCH_ENDED_MS) == N3MATCH_IDLE);
    v = MatchNext(v, N3MATCH_MODE_FIGHT, 10100); CHECK(MatchPhase(v, 10100) == N3MATCH_RUNNING);  // Fight again at once
    printf("match_state_test: %d checks, %d failed\n", g_n, g_bad);
    return g_bad != 0;
}
