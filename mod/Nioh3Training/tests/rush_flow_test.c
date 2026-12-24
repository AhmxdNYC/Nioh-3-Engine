// Boss Rush flow decisions in Training (src: training/rush_flow_calc.h). Pure, offline:
//   py -m ziglang cc -target x86_64-windows-gnu tests/rush_flow_test.c -o build/rush_flow_test.exe && build/rush_flow_test.exe
// Replays the 2.0.16-test2 live session (Nioh3Training.log 23:06:34 - 23:07:05) through the release / arrival / cover rules:
// the old rule released control + faded in at 23:06:39.972 while the cross-world hold had just begun (GAMESTATE[2] 1 until 47.484),
// and the first boss came with a second cover at 23:06:58.085. The new rules hold until the arena is in and place the boss on arrival.
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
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

static char* Slurp(const char* path) {  // source-contract checks (run from mod/Nioh3Training)
    FILE* f = fopen(path, "rb"); if (!f) return 0;
    fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
    char* b = (char*)malloc((size_t)n + 1); if (!b) { fclose(f); return 0; }
    b[fread(b, 1, (size_t)n, f)] = 0; fclose(f); return b;
}
static const char* Body(const char* src, const char* head) {  // the function body that starts at head (up to the next "\n}\n")
    static char out[8192]; const char* a = src ? strstr(src, head) : 0; if (!a) return "";
    const char* e = strstr(a, "\n}\n"); size_t n = e ? (size_t)(e - a) : strlen(a); if (n >= sizeof out) n = sizeof out - 1;
    memcpy(out, a, n); out[n] = 0; return out;
}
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
    // ---- 2.0.16-test3 23:34:24: the defeat. Log: 24.585 'INFHP ... lethal hit floor ... (HP 999)', 24.588 'player beaten (HP 1 / 2658)',
    // 24.589 'RecoverFull: HP 2658 / 2658' + 'DESPAWN #0 ... native delete' (boss HP 39119 / 39165): the boss vanished 1 ms after the
    // hit, with the player at full HP on screen = "the boss died by itself". Replay with 16 ms ticks from the loss at t = 24588. ----
    {
        const uint32_t loss = 24588;
        RushDefeat d; RushDefeatBegin(&d, loss);
        uint32_t fadeAt = 0, cleanAt = 0; long alpha = 0;
        for (uint32_t t = loss; t < loss + 6000 && !cleanAt; t += 16) {
            if (fadeAt) alpha = (long)((t - fadeAt) * 255 / 250 > 255 ? 255 : (t - fadeAt) * 255 / 250);  // FadeOutMs 250 (Training ini)
            const int a = RushDefeatStep(&d, t, 1, alpha);
            if (a == RDA_FADE_OUT) fadeAt = t;
            if (a == RDA_CLEANUP) cleanAt = t;
        }
        CHECK(fadeAt >= loss + RUSH_DEFEAT_SHOW_MS && fadeAt < loss + RUSH_DEFEAT_SHOW_MS + 16);  // the boss stays, the player at 1 HP, 1.5 s
        CHECK(cleanAt >= fadeAt + 250 && cleanAt < fadeAt + 250 + 32);                           // removed + healed only at black
        CHECK(cleanAt - loss > 1);                                                               // test3: 1 ms after the hit, on screen
        CHECK(d.phase == RD_NONE && RushDefeatStep(&d, cleanAt + 5000, 1, 255) == RDA_NONE);     // once
        // no fade overlay: removed after the show time, no fade step
        RushDefeat n; RushDefeatBegin(&n, 0);
        CHECK(RushDefeatStep(&n, 1499, 0, 0) == RDA_NONE && RushDefeatStep(&n, 1500, 0, 0) == RDA_CLEANUP && n.phase == RD_NONE);
        // the fade never reaches black: cleaned up after RUSH_DEFEAT_FADE_WAIT_MS anyway
        RushDefeat w; RushDefeatBegin(&w, 0);
        CHECK(RushDefeatStep(&w, 1500, 1, 0) == RDA_FADE_OUT && RushDefeatStep(&w, 1500 + 899, 1, 10) == RDA_NONE && RushDefeatStep(&w, 1500 + 900, 1, 10) == RDA_CLEANUP);
        RushDefeat z = {0, 0, 0};
        CHECK(RushDefeatStep(&z, 99999, 1, 255) == RDA_NONE);  // no defeat: nothing
    }
    // ---- 2.0.16-test6: after the defeat's black, back where the run started (test5 00:36:55.963 faded back in inside the arena) ----
    CHECK(RushDefeatAfterBlack(1, 0) == RDB_ARENA);    // test10: stays in the arena as a Boss Match loss, with the Return object
    CHECK(RushDefeatAfterBlack(0, 0) == RDB_STAY);     // no spot: TrainStop + fade back in here, no object
    CHECK(RushDefeatAfterBlack(1, 1) == RDB_STAY);     // a return already running: not a second one
    // ---- 2.0.16-test7: a cleared run goes home the same way, after the kill + card show ----
    CHECK(RushClearStep(0, 99999, 1, 0) == RCR_WAIT);                              // not cleared
    CHECK(RushClearStep(1000, 1000 + RUSH_CLEAR_SHOW_MS - 1, 1, 0) == RCR_WAIT);    // still showing the kill / card
    CHECK(RushClearStep(1000, 1000 + RUSH_CLEAR_SHOW_MS, 1, 0) == RCR_GATE);        // test10: then the Return object (no return home)
    CHECK(RushClearStep(1000, 1000 + RUSH_CLEAR_SHOW_MS, 0, 0) == RCR_DROP);        // no stored spot: stays
    CHECK(RushClearStep(1000, 1000 + RUSH_CLEAR_SHOW_MS, 1, 1) == RCR_DROP);        // a return already running: no second one
    CHECK(RushClearStep(0xFFFFF000u, 0xFFFFF000u + RUSH_CLEAR_SHOW_MS, 1, 0) == RCR_GATE);  // tick wrap
    // ---- trace phase names ----
    CHECK(RushTracePhaseName(RT_HOLD)[0] == 'h' && RushTracePhaseName(RT_RELEASED)[0] == 'c' && RushTracePhaseName(RT_COUNT)[0] == '?' && RushTracePhaseName(-1)[0] == '?');
    // 2.0.16-test10 (user 01:41): a cleared run stays in the arena with the Boss Match / Training Return object
    CHECK(RCR_GATE != RCR_WAIT && RCR_GATE != RCR_DROP);
    CHECK(RushGateSwallow(1, 0xB1, 0xB1, 100.0f) && RushGateSwallow(1, 0xB1, 0xB1, 599.0f));  // a rush fight at a left-over object: no mission end
    CHECK(!RushGateSwallow(0, 0xB1, 0xB1, 100.0f));                                          // after the clear (session over): the gate page handles it
    CHECK(!RushGateSwallow(1, 0, 0xB1, 100.0f) && !RushGateSwallow(1, 0xB1, 0xE0, 100.0f));   // no object / another world (a load removed it)
    CHECK(!RushGateSwallow(1, 0xB1, 0xB1, 600.0f) && !RushGateSwallow(1, 0xB1, 0xB1, -1.0f)); // far away / position unreadable: as before
    {
        char* fl = Slurp("../training/training_rush_flow.h"); char* gt = Slurp("../training/training_gate.h"); char* dl = Slurp("../training/training_dialogs.h");
        CHECK(fl && gt && dl);
        const char* tick = Body(fl, "static void RushClearTick(DWORD now) {");
        CHECK(strstr(tick, "GateRushCleared(now)") != 0);          // the Return object ...
        CHECK(strstr(tick, "&g_rh.want") == 0 && strstr(tick, "g_rh_quiet") == 0);  // ... and no return home (test7's is gone)
        CHECK(strstr(tick, "g_rf.session = 0") != 0 && strstr(tick, "g_tr.tWin = 0") != 0);  // run over, no respawn on win
        CHECK(strstr(tick, "Summon") == 0 && strstr(tick, "TrainRetry") == 0 && strstr(tick, "Warp") == 0 && strstr(tick, "g_practice") == 0);  // no boss / teleport / practice
        const char* gate = Body(gt, "static int GateRushCleared(DWORD now) {");
        CHECK(strstr(gate, "GateSpawn(\"Boss Rush cleared\")") != 0 && strstr(gate, "g_gate.session = 1") != 0);  // Boss Match's own spawn, this session's gate
        CHECK(strstr(gt, "if (g_tr.active && g_rf.session) return;") != 0);  // GateTick: rush fights still have none
        CHECK(strstr(dl, "RushGateSwallow(g_tr.active && g_rf.session") != 0);
        const char* dt = Body(fl, "static void RushDefeatTick(DWORD now) {");  // test10 (user 01:46): a death keeps the player in the arena
        CHECK(strstr(dt, "&g_rh.want") == 0 && strstr(dt, "g_rh_quiet") == 0);                       // no return home
        CHECK(strstr(dt, "TrainLost();") != 0 && strstr(dt, "GateRushCleared(now)") != 0);           // Boss Match's loss + the Return object
        CHECK(strstr(dt, "PlayerRecoverFull();") != 0 && strstr(dt, "RDA_CLEANUP") != 0);             // healed and cleaned up at black
        CHECK(strstr(dt, "g_rf.session = 0;") != 0 && strstr(dt, "FadeWant(0,") != 0);
        char* ss = Slurp("../training/training_session.h");
        const char* lost = Body(ss, "static void TrainLost(void) {");
        CHECK(strstr(lost, "TrainClear2(\"player beaten\", 1)") != 0 && strstr(lost, "PlayerRecoverFull()") != 0 && strstr(lost, "g_tr.lost = 1") != 0);  // boss removed, healed
        CHECK(strstr(lost, "TrainRetry") == 0 && strstr(lost, "FallbackSpawn") == 0);                // no respawn
        free(ss);
        const char* end = Body(fl, "N3T_API void Nioh3Training_RushFlowEnd(const char* why) {");
        CHECK(strstr(end, "g_rf.clearAt = GetTickCount() | 1") != 0);
        free(fl); free(gt); free(dl);
    }
    printf("rush flow: %d checks, %d failed\n", checks, fails);
    return fails ? 1 : 0;
}
