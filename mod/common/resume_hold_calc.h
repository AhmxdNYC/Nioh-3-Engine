// resume_hold_calc.h - which of the game's saves wait while a mod's trip runs. Pure C / C++. Users: Boss Matches (bossrush/one/rematch_core.h) and
// the Trips tool (tools/trips/trips_scroll_game.h). Tests: bossrush/tests/resume_home_test.cpp, tools/trips/tests/trips_scroll_test.c.
// Resume hold (#75648). MissionStartFromSave reloads [MissionMgr+8]+28h (0xCC96 -> EmakiMissionRequest,
// any other nonzero id -> MissionRequestById) and the start at +14h. A mission load autosaves those fields
// while the trip is current. MissionRequestReturn uses +1Ch, so Return can walk home in memory while the
// file still says the trip. The trip id is the one this request just passed, not a mission list.
// N3ResumeBlocks is the disk decision. N3ResumeHold adds the game-thread result:
// 0 = not holding, 1 = keep holding, 2 = the trip is over, so the game's own autosave may run.
#pragma once
#include <stdint.h>
static inline int N3ResumeBlocks(int armed, uint32_t trip, uint32_t source, uint32_t live, int liveOk, int session) {
    if (!armed) return 0;
    if (session) return 1;
    if (!liveOk) return 1;
    return trip != source && trip != 0 && live == trip;
}
static inline int N3ResumeHold(int armed, uint32_t trip, uint32_t source, uint32_t live, int liveOk, int loading, int session, int entered) {
    if (!armed) return 0;
    if (N3ResumeBlocks(armed, trip, source, live, liveOk, session) || loading) return 1;
    if (!entered) return 0;
    return 2;
}
