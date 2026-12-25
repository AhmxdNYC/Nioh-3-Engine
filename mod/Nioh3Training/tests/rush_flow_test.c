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
    // C2: the release rule, the test2 replay and the arrival checks moved to tools/trips/tests/trips_calc_test.c (Trips' TpArenaRelease / TpTravelArrive)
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
    // (its button, its boxes and a rush fight at a left-over object: tools/trips/tests/trips_gate_test.c)
    {
        char* fl = Slurp("../training/training_rush_flow.h"); char* gt = Slurp("../training/training_gate.h");
        CHECK(fl && gt);
        const char* tick = Body(fl, "static void RushClearTick(DWORD now) {");
        CHECK(strstr(tick, "g_rf.over = 1;") != 0);          // the Return object ...
        CHECK(strstr(tick, "&g_rh.want") == 0 && strstr(tick, "g_rh_quiet") == 0);  // ... and no return home (test7's is gone)
        CHECK(strstr(tick, "g_rf.session = 0") != 0 && strstr(tick, "g_tr.tWin = 0") != 0);  // run over, no respawn on win
        CHECK(strstr(tick, "Summon") == 0 && strstr(tick, "TrainRetry") == 0 && strstr(tick, "Warp") == 0 && strstr(tick, "g_practice") == 0);  // no boss / teleport / practice
        CHECK(strstr(gt, "return g_tr.active && !g_rf.session && (g_rf.over || GateIdle());") != 0);  // what the Trips tool waits for
        CHECK(strstr(fl, "g_rf.sessionNext = 0; g_rf.over = 0;") != 0);                // the next run starts without it
        { char* se = Slurp("../training/training_session.h"); CHECK(se != 0);  // Fight again is the Trips tool's: one way in, two halves, and the refill is not here
          const char* again = Body(se, "static void TrainRetry(const char* why) {"); const char* ask = strstr(again, "if (!g_rf.session && TripsFightAgain(\"Training\", why)) return;");
          CHECK(ask && strstr(again, "TrainAgainClose(why); TrainAgainStart(why);") > ask && strstr(se, "TripsRefill") == 0); }
        const char* dt = Body(fl, "static void RushDefeatTick(DWORD now) {");  // test10 (user 01:46): a death keeps the player in the arena
        CHECK(strstr(dt, "&g_rh.want") == 0 && strstr(dt, "g_rh_quiet") == 0);                       // no return home
        CHECK(strstr(dt, "TrainLost();") != 0 && strstr(dt, "g_rf.over = 1;") != 0);           // Boss Match's loss + the Return object
        CHECK(strstr(dt, "PlayerRecoverFull();") != 0 && strstr(dt, "RDA_CLEANUP") != 0);             // healed and cleaned up at black
        CHECK(strstr(dt, "g_rf.session = 0;") != 0 && strstr(dt, "FadeWant(0,") != 0);
        char* ss = Slurp("../training/training_session.h");
        const char* lost = Body(ss, "static void TrainLost(void) {");
        CHECK(strstr(lost, "TrainClear2(\"player beaten\", 1)") != 0 && strstr(lost, "PlayerRecoverFull()") != 0 && strstr(lost, "g_tr.lost = 1") != 0);  // boss removed, healed
        CHECK(strstr(lost, "TrainRetry") == 0 && strstr(lost, "FallbackSpawn") == 0);                // no respawn
        free(ss);
        const char* end = Body(fl, "static void RushFlowEndHost(const char* b) {");  // C1 slice 2: the session part of RushFlowEnd (the trip part is the Trips tool's)
        CHECK(strstr(end, "g_rf.clearAt = GetTickCount() | 1") != 0 && strstr(end, "g_rf.endAt = GetTickCount() | 1") != 0);
        // End run, a boss that could not start, a death the game played: the boss goes; never while a trip runs, never a second time
        CHECK(RushEndStep(0, 5000, 1, 0, 0, 0, 1) == REN_WAIT && RushEndStep(1000, 1000, 1, 0, 0, 0, 1) == REN_FADE && RushEndStep(1000, 1000, 1, 0, 0, 0, 0) == REN_STOP);
        CHECK(RushEndStep(1000, 1100, 1, 1, 0, 0, 1) == REN_DROP && RushEndStep(1000, 1100, 1, 0, 1, 0, 1) == REN_DROP);   // the defeat / a return does it
        CHECK(RushEndStep(1000, 60000, 1, 0, 0, 1, 1) == REN_WAIT && RushEndStep(1000, 60016, 1, 0, 0, 0, 1) == REN_FADE);  // ended during the trip: once it is there
        CHECK(RushEndStep(1000, 3999, 0, 0, 0, 0, 1) == REN_WAIT && RushEndStep(1000, 4000, 0, 0, 0, 0, 1) == REN_DROP && RushEndStep(1000, 181000, 0, 0, 0, 1, 1) == REN_DROP);
        free(fl); free(gt);
    }
    printf("rush flow: %d checks, %d failed\n", checks, fails);
    return fails ? 1 : 0;
}
