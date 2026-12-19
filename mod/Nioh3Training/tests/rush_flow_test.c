// Boss Rush flow decisions in Training (src: training/rush_flow_calc.h). Pure, offline:
//   py -m ziglang cc -target x86_64-windows-gnu tests/rush_flow_test.c -o build/rush_flow_test.exe && build/rush_flow_test.exe
// Replays the 2.0.16-test2 live session (Nioh3Training.log 23:06:34 - 23:07:05) through the release / arrival / cover rules:
// the old rule released control + faded in at 23:06:39.972 while the cross-world hold had just begun (GAMESTATE[2] 1 until 47.484),
// and the first boss came with a second cover at 23:06:58.085. The new rules hold until the arena is in and place the boss on arrival.
#include <stdint.h>
#include <stdio.h>
#include "../../training/rush_flow_calc.h"
static int checks, fails;
#define CHECK(c) do { ++checks; if (!(c)) { ++fails; printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)

// the old owner_wait rule (2.0.16-test2, training_arena.h): noBoss released whenever no duplicate, the hold was ignored
static int OldRelease(int noBoss, int duplicate, int holding, int spawned, uint32_t sinceSpawnMs) {
    (void)holding;
    if (noBoss && !duplicate) return 1;
    return spawned && sinceSpawnMs >= 200;
}
// One ArenaTick sample of the trip: ms after 23:06:39.663 (ARENA start), the arena cells / load cover clear (XArenaClear), spawned.
typedef struct { uint32_t ms; int clear; } Sample;

int main(void) {
    // ---- the release rule ----
    CHECK(!RushArenaRelease(1, 0, 1, 0, 0));           // no boss, hold running: held (the 23:06:39.972 bug)
    CHECK(RushArenaRelease(1, 0, 0, 0, 0));            // no boss, hold over: released
    CHECK(!RushArenaRelease(1, 1, 0, 0, 0));           // no boss, the arena's native boss still being deleted: held
    CHECK(!RushArenaRelease(0, 0, 1, 0, 5000));        // a boss, hold running: held
    CHECK(!RushArenaRelease(0, 0, 0, 1, 199) && RushArenaRelease(0, 0, 0, 1, 200) && !RushArenaRelease(0, 0, 0, 0, 5000));
    CHECK(OldRelease(1, 0, 1, 0, 0));                  // the old rule did release inside the hold

    // ---- replay of the test2 trip: ArenaTick from ready (+313 ms) every ~16 ms; the arena (cells + GAMESTATE[2]) clear at +7821 ms
    // (23:06:47.484 GAMESTATE bytes 0 0 0) - AreaWaitCrossMs 15000 is not reached ----
    {
        const uint32_t ready = 313, clearAt = 47484 - 39663, waitX = 15000;
        uint32_t oldRel = 0, newRel = 0;
        for (uint32_t ms = ready; ms < 20000 && (!oldRel || !newRel); ms += 16) {
            const int clear = ms >= clearAt, holding = !clear && ms - ready < waitX;
            if (!oldRel && OldRelease(1, 0, holding, 0, 0)) oldRel = ms;
            if (!newRel && RushArenaRelease(1, 0, holding, 0, 0)) newRel = ms;
        }
        CHECK(oldRel == ready);                          // log: 'CONTROL: player released' +313 ms, same ms as 'holding'
        CHECK(newRel >= clearAt && newRel < clearAt + 16);  // now: released once the game's load cover is gone
        // the fade waits for the release (FadeBaseReady: g_ar.active && !g_ar.released): it could no longer come in at +818 ms (40.481)
        CHECK(newRel > 40481 - 39663);
        // a hold that never clears still ends at AreaWaitCrossMs (no endless black)
        uint32_t toRel = 0;
        for (uint32_t ms = ready; ms < 30000 && !toRel; ms += 16) { const int holding = ms - ready < waitX; if (RushArenaRelease(1, 0, holding, 0, 0)) toRel = ms; }
        CHECK(toRel >= ready + waitX && toRel < ready + waitX + 16);
    }

    // ---- arrival: what FightNowImpl places for the pending travel ----
    CHECK(RushTravelArrive(0xEA75, 0x1CBC, 0xEA75, 0xB1, 0xB1) == RUSH_ARRIVE_WITH_BOSS);   // test3: REA75 with Yamagata Masakage
    CHECK(RushTravelArrive(0xEA75, 0, 0xEA75, 0xB1, 0xB1) == RUSH_ARRIVE_ARENA_ONLY);       // test2 (old Boss Rematch): arena only
    CHECK(RushTravelArrive(0xEA75, 0x1CBC, 0xEA75, 0xE0, 0xB1) == RUSH_ARRIVE_NONE);        // still in the old world (cross-world pending)
    CHECK(RushTravelArrive(0, 0x1CBC, 0xEA75, 0xB1, 0xB1) == RUSH_ARRIVE_NONE && RushTravelArrive(0xEA75, 0x1CBC, 0x1CBC, 0xB1, 0xB1) == RUSH_ARRIVE_NONE);

    // ---- covers: test2 showed two (trip 23:06:34.233 on -> 40.481 off, fight 58.085 on -> 59.380 off); the re-armed 'on' at 39.663
    // inside the first cover is not a second one. test3: one (the boss is placed inside the trip's cover) ----
    {
        RushCoverCount t2 = {0, 0};
        RushCoverStep(&t2, 1); RushCoverStep(&t2, 1); RushCoverStep(&t2, 0);  // 34.233 on, 39.663 on again, 40.481 off
        RushCoverStep(&t2, 1); RushCoverStep(&t2, 0);                          // 58.085 on, 59.380 off
        CHECK(t2.covers == 2);
        RushCoverCount t3 = {0, 0};
        RushCoverStep(&t3, 1); RushCoverStep(&t3, 1); RushCoverStep(&t3, 0);   // trip on, arrival re-arm, off after the boss is placed
        CHECK(t3.covers == 1);
    }
    // ---- trace phase names ----
    CHECK(RushTracePhaseName(RT_HOLD)[0] == 'h' && RushTracePhaseName(RT_RELEASED)[0] == 'c' && RushTracePhaseName(RT_COUNT)[0] == '?' && RushTracePhaseName(-1)[0] == '?');
    printf("rush flow: %d checks, %d failed\n", checks, fails);
    return fails ? 1 : 0;
}
