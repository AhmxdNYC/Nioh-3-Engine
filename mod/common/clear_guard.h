// clear_guard.h - a mission our modes started for its boss is not marked as cleared in the player's save if they have not beaten it, and its script does not
// move the story or a quest on. The rules, for the game's script calls CG_CALLS. C / C++, no game access. Each user has its own hooks on them:
// Boss Matches (bossrush/one/rm_waves.cpp) and the Trips tool for Boss Rush and Training (tools/trips/trips_clear.h).
// A mission that is cleared already is never guarded: its clears go on as the game wrote them. A mission the player starts is not either: the guard
// holds one mission, and it ends when that one is left, at the title screen and when the player is put back where the trip began.
// Tests: common/tests/clear_guard_test.c.
#pragma once
#include <stdint.h>

#define CG_LEFT_MS 3000u     // another mission runs for this long outside of loads: a retry names another one, or none, for a moment
#define CG_NEVER_MS 180000u  // the mission never began
// mission: the guarded one, 0 = none. prev: the one guarded before it, which runs until the new one is loaded. clear0: its clear byte at the start
typedef struct { volatile uint32_t mission, prev; volatile long skipped; uint32_t tArm, tOther; int seen; uint8_t clear0; } CgState;
// The script calls that are skipped. The first clears the mission that runs. The story ones only ever raise the number: some boss missions do it when they
// begin (Great Tengu 2000, Kusanagi 3000), most when the boss is dead. A mission that is cleared has had its story steps, so skipping changes nothing there.
#define CG_CALLS(X) X("Mission::SetMissionClearFlag") X("Player::SetStoryProgress") X("FollowPlayer::RequestAddStoryProgress") \
    X("Quest::AddQuestProgress") X("FollowPlayer::RequestAddQuestProgress") X("Quest::SetQuestBranch")
enum { CG_NCALLS = 6 };
enum { CG_NONE = 0, CG_RUNS, CG_LEFT, CG_NEVER };

static inline int CgBeaten(int readable, uint8_t clearByte) { return readable && (clearByte & 1); }
static inline void CgEnd(CgState* s) { s->mission = s->prev = 0; s->seen = 0; s->tOther = 0; }
static inline void CgArm(CgState* s, uint32_t mission, uint8_t clear0, uint32_t now) {
    const uint32_t was = s->mission;
    if (was && was != mission && s->seen) s->prev = was;  // still in it; one that never ran leaves the one before it
    if (s->prev == mission) s->prev = 0;
    s->clear0 = clear0; s->tArm = now; s->tOther = 0; s->seen = 0; s->skipped = 0;
    s->mission = mission;
}
// the call is made while `running` runs (0 = not known): 1 = skip it
static inline int CgSkips(const CgState* s, uint32_t running) { return running && (running == s->mission || running == s->prev); }
// quiet: no load runs and none is on its way
static inline int CgStep(CgState* s, uint32_t now, int readable, uint32_t running, int quiet) {
    if (!s->mission || !readable) return CG_NONE;
    if (running == s->mission) {
        const int first = !s->seen;
        s->seen = 1; s->tOther = 0; s->prev = 0;
        return first ? CG_RUNS : CG_NONE;
    }
    if (!s->seen) {
        if (!quiet || now - s->tArm <= CG_NEVER_MS) return CG_NONE;
        if (s->prev && running == s->prev) { s->mission = s->prev; s->seen = 1; s->prev = 0; s->tOther = 0; return CG_NONE; }  // the start came to nothing: back to the one we are in
        CgEnd(s);
        return CG_NEVER;
    }
    if (!quiet) { s->tOther = 0; return CG_NONE; }
    if (!s->tOther) { s->tOther = now | 1u; return CG_NONE; }
    if (now - s->tOther < CG_LEFT_MS) return CG_NONE;
    CgEnd(s);
    return CG_LEFT;
}
