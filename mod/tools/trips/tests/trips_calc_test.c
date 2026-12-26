// trips_calc_test.c - tools/trips/trips_calc.h, offline. Exit 0 = PASS.
#include <stdio.h>
#include "../trips_scroll_calc.h"
#include "../trips_calc.h"
#include "../trips_again_calc.h"
static int g_n, g_f;
#define CHECK(c) do { ++g_n; if (!(c)) { ++g_f; printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); } } while (0)
static int near(float a, float b) { return fabsf(a - b) < 0.05f; }
// ---- moved from Nioh3Training/tests/rush_flow_test.c (C2): the release / arrival replay of 2.0.16-test2 (Training's one-release names
// RushArenaRelease / RushTravelArrive are gone; host edit: these aliases keep the moved lines verbatim)
#define RushArenaRelease TpArenaRelease
#define RushTravelArrive TpTravelArrive
enum { RUSH_ARRIVE_NONE = TP_ARRIVE_NONE, RUSH_ARRIVE_ARENA_ONLY = TP_ARRIVE_ARENA_ONLY, RUSH_ARRIVE_WITH_BOSS = TP_ARRIVE_WITH_BOSS };
// the old owner_wait rule (2.0.16-test2, training_arena.h): noBoss released whenever no duplicate, the hold was ignored
static int OldRelease(int noBoss, int duplicate, int holding, int spawned, uint32_t sinceSpawnMs) {
    (void)holding;
    if (noBoss && !duplicate) return 1;
    return spawned && sinceSpawnMs >= 200;
}
// One ArenaTick sample of the trip: ms after 23:06:39.663 (ARENA start), the arena cells / load cover clear (XArenaClear), spawned.
typedef struct { uint32_t ms; int clear; } Sample;

static void RushFlowMoved(void) {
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

}
int main(void) {
    {   // trips_scroll_calc.h: the scroll screen ends on Return, a hit (never on a heal, a load or the first reading), 90 s
        TsState s; TsBegin(&s, 1000);
        CHECK(s.active && TsStep(&s, 1100, 0, 0) == TS_KEEP && TsStep(&s, 1200, 0, 500) == TS_KEEP && TsStep(&s, 1300, 0, 800) == TS_KEEP);
        CHECK(TsStep(&s, 1400, 0, 0) == TS_KEEP && TsStep(&s, 1500, 0, 300) == TS_KEEP && TsStep(&s, 1600, 0, 299) == TS_HIT);
        CHECK(TsStep(&s, 1700, 1, 299) == TS_RETURN && TsStep(&s, 1000 + TS_MAX_MS - 1, 0, 299) == TS_KEEP && TsStep(&s, 1000 + TS_MAX_MS, 0, 299) == TS_TIMEOUT);
    }
    RushFlowMoved();
    {   // row pose kept when the boss is within BossDistance
        const float p[4] = {0, 0, 0, 90}, b[3] = {0, 0, 500};
        TpPose o = TpPlacePose(p, b, 900, 1, 1);
        CHECK(o.kind == TP_POSE_ROW && near(o.b[2], 500) && near(o.face, 270));
    }
    {   // pulled in along the line (not a start row)
        const float p[4] = {0, 0, 0, 0}, b[3] = {0, 100, 2000};
        TpPose o = TpPlacePose(p, b, 900, 1, 0);
        CHECK(o.kind == TP_POSE_PULLED && near(o.b[2], 900) && near(o.b[1], 45) && near(o.pp[2], 0));
    }
    {   // anchored: start row, boss keeps its own spot, player BossDistance away facing it
        const float p[4] = {0, 0, 0, 0}, b[3] = {0, 100, 2000};
        TpPose o = TpPlacePose(p, b, 900, 1, 1);
        CHECK(o.kind == TP_POSE_ANCHORED && near(o.b[2], 2000) && near(o.pp[2], 1100) && near(o.pp[1], 150) && near(o.pp[3], 0) && near(o.face, 180));
    }
    {   // BossDistance 0 = off
        const float p[4] = {0, 0, 0, 0}, b[3] = {0, 0, 5000};
        CHECK(TpPlacePose(p, b, 0, 1, 1).kind == TP_POSE_ROW);
    }
    {   // fell: boss within reach keeps its spot; far boss brought to the player
        const float s[4] = {0, 0, 0, 0}, b1[3] = {0, 50, 1000}, b2[3] = {0, 50, 9000};
        TpPose a = TpFellPose(s, b1, 900), c = TpFellPose(s, b2, 900);
        CHECK(a.kind == TP_POSE_FELL_OWN && near(a.b[2], 1000));
        CHECK(c.kind == TP_POSE_FELL_BROUGHT && near(c.b[2], 900) && near(c.b[1], 20));
    }
    // release / arrive (moved rules, unchanged)
    CHECK(!TpArenaRelease(1, 0, 1, 0, 0) && TpArenaRelease(1, 0, 0, 0, 0) && !TpArenaRelease(1, 1, 0, 0, 0));
    CHECK(!TpArenaRelease(0, 0, 0, 1, 199) && TpArenaRelease(0, 0, 0, 1, 200) && !TpArenaRelease(0, 0, 0, 0, 999));
    CHECK(TpTravelArrive(0x10, 0, 0x10, 3, 3) == TP_ARRIVE_ARENA_ONLY && TpTravelArrive(0x10, 0x20, 0x10, 3, 3) == TP_ARRIVE_WITH_BOSS);
    CHECK(TpTravelArrive(0x10, 0x20, 0x10, 2, 3) == TP_ARRIVE_NONE && TpTravelArrive(0, 0x20, 0, 3, 3) == TP_ARRIVE_NONE);
    {   // hold step
        TpHoldIn h; memset(&h, 0, sizeof h);
        h.sinceStartMs = 100; h.stageReady = 1; h.resReady = 1; CHECK(TpHoldStep(&h) == TPH_HOLD);
        h.sinceStartMs = 400; h.ownerLive = 1; CHECK(TpHoldStep(&h) == TPH_SPAWN);
        h.ownerLive = 0; h.ownerWaitMax = 4000; h.ownerWaitMs = 100; CHECK(TpHoldStep(&h) == TPH_WAIT_OWNER);
        h.ownerWaitMs = 4000; CHECK(TpHoldStep(&h) == TPH_SPAWN);
        h.duplicate = 1; CHECK(TpHoldStep(&h) == TPH_HOLD); h.duplicate = 0;
        h.spawned = 1; h.sinceSpawnMs = 150; CHECK(TpHoldStep(&h) == TPH_HOLD);
        h.sinceSpawnMs = 250; CHECK(TpHoldStep(&h) == TPH_RELEASE);
        h.released = 1; CHECK(TpHoldStep(&h) == TPH_HOLD);
        TpHoldIn n; memset(&n, 0, sizeof n); n.noBoss = 1; n.stageReady = 1; n.sinceStartMs = 300; CHECK(TpHoldStep(&n) == TPH_RELEASE);
        n.stageReady = 0; n.sinceStartMs = 30001; CHECK(TpHoldStep(&n) == TPH_TIMEOUT);
    }
    {   // state machine: one full trip, a refusal, a second start while busy
        int s = TPS_IDLE;
        s = TpStep(s, TPE_START); CHECK(s == TPS_PENDING && TpBusy(s));
        CHECK(TpStep(s, TPE_START) == TPS_PENDING);
        s = TpStep(s, TPE_BLACK); CHECK(s == TPS_PLACING);
        s = TpStep(s, TPE_PLACED); CHECK(s == TPS_PLACING);
        s = TpStep(s, TPE_RELEASED); CHECK(s == TPS_SETTLING);
        s = TpStep(s, TPE_SETTLED); CHECK(s == TPS_ARRIVED && !TpBusy(s));
        s = TpStep(s, TPE_START); CHECK(s == TPS_PENDING);
        CHECK(TpStep(s, TPE_PLACE_FAILED) == TPS_REFUSED && TpStep(s, TPE_CANCEL) == TPS_REFUSED && TpStep(s, TPE_TIMEOUT) == TPS_REFUSED);
        CHECK(TpStep(TPS_PLACING, TPE_TIMEOUT) == TPS_ARRIVED && TpStep(TPS_PENDING, TPE_NO_COVER) == TPS_PLACING);
        CHECK(TpStep(TPS_ARRIVED, TPE_RELEASED) == TPS_ARRIVED && TpStep(TPS_IDLE, TPE_SETTLED) == TPS_IDLE);
        CHECK(!strcmp(TpStateName(TPS_SETTLING), "settling") && !strcmp(TpStateName(99), "?"));
    }
    {   // settle
        TpSettleIn i = {1, 0, 1000, 600, 600, 500, 800, 500, 60000};
        CHECK(TpSettle(&i) == TPF_IN);
        i.sinceSwap = 700; CHECK(TpSettle(&i) == TPF_WAIT); i.sinceSwap = 1000;
        i.areaPending = 1; i.sinceBase = 400; CHECK(TpSettle(&i) == TPF_WAIT); i.sinceBase = 600; CHECK(TpSettle(&i) == TPF_IN);
        i.areaWaitMs = 0; CHECK(TpSettle(&i) == TPF_WAIT);
        i.baseReady = 0; CHECK(TpSettle(&i) == TPF_WAIT);
        i.sinceSwap = 60001; CHECK(TpSettle(&i) == TPF_MAX);
    }
    // state bits keep the old ReturnInfo meaning
    CHECK(TpStateBits(TPS_PLACING, 1, 0, 0, 0) == (0x01 | 0x08));
    CHECK(TpStateBits(TPS_PENDING, 0, 0, 1, 0) == (0x08 | 0x10 | 0x20));
    CHECK(TpStateBits(TPS_ARRIVED, 0, 1, 0, 0) == (0x02 | 0x40) && TpStateBits(TPS_REFUSED, 0, 0, 0, 0) == 0x80);
    // C1 slice 2: the service's state(): the last trip settles once nothing runs and no travel is pending
    CHECK(TpSettleState(TPS_PENDING, 0, 0) == TPS_ARRIVED && TpSettleState(TPS_PENDING, 1, 0) == TPS_PENDING);
    CHECK(TpSettleState(TPS_PENDING, 0, 1) == TPS_PENDING);       // a cross-world travel still on its way: not arrived
    CHECK(TpSettleState(TPS_REFUSED, 0, 0) == TPS_REFUSED && TpSettleState(TPS_IDLE, 0, 0) == TPS_IDLE);
    // the bits: Training's ReturnInfo when attached (its boss-dead bit, not the tool's), else the tool's own boss; running / returning
    CHECK(TpSvcStateBits(TPS_IDLE, 0, 0x01 | 0x02, 1, 0) == (0x01 | 0x02));
    CHECK(TpSvcStateBits(TPS_IDLE, 0, 0, 1, 0) == 0);              // attached, Training says alive: the tool's own read is not used
    CHECK(TpSvcStateBits(TPS_IDLE, 0, -1, 1, 0) == 0x02);          // Training off: the tool's own boss is dead
    CHECK(TpSvcStateBits(TPS_PENDING, 1, -1, 0, 1) == (0x08 | 0x10 | 0x20));
    CHECK(TpSvcStateBits(TPS_ARRIVED, 0, -1, 0, 0) == 0x40 && TpSvcStateBits(TPS_REFUSED, 0, -1, 0, 0) == 0x80);
    CHECK((TpSvcStateBits(TPS_PLACING, 0, -1, 0, 0) & 0x08) == 0);  // RUNNING comes from the live inputs only, not from the stored step
    // the travel's entry: Training's when attached; else the same world, or the tool's own cross-world switch (C2)
    CHECK(TpTravelEntryKind(1, 0, 0x10, 0x20, 1, 0) == TP_ENTRY_HOST && TpTravelEntryKind(1, 1, 0x10, 0x10, 0, 0) == TP_ENTRY_HOST);
    CHECK(TpTravelEntryKind(0, 1, 0x10, 0x10, 1, 0) == TP_ENTRY_SAME_WORLD && TpTravelEntryKind(0, 1, 0x10, 0x20, 0, 0) == TP_ENTRY_NO_XWORLD);
    CHECK(TpTravelEntryKind(0, 1, -1, 0x20, 1, 0) == TP_ENTRY_NO_XWORLD && TpTravelEntryKind(0, 0, 0x10, 0x10, 1, 0) == TP_ENTRY_NO_ROW);
    CHECK(TpTravelEntryKind(0, 1, 0x10, 0x20, 1, 0) == TP_ENTRY_XWORLD);   // Training off: the tool switches worlds itself
    CHECK(TpTravelEntryKind(0, 1, 0x20, 0x20, 1, 1) == TP_ENTRY_XWORLD);   // a prewarm switch runs: this trip claims it
    CHECK(TpTravelEntryKind(0, 1, 0x20, 0x20, 0, 1) == TP_ENTRY_SAME_WORLD);  // [ArenaSwap] CrossWorld 0: never a switch
    // arrivals: one per busy -> arrived edge
    CHECK(TpArrivedEdge(TPS_PENDING, TPS_ARRIVED) && TpArrivedEdge(TPS_SETTLING, TPS_ARRIVED) && !TpArrivedEdge(TPS_ARRIVED, TPS_ARRIVED));
    CHECK(!TpArrivedEdge(TPS_IDLE, TPS_ARRIVED) && !TpArrivedEdge(TPS_PENDING, TPS_REFUSED));
    // the mission queue (0x58-byte slots): the first free slot, the request's own slot check
    {   uint8_t q[3 * 0x58]; memset(q, 0, sizeof q);
        CHECK(TpQueueFree(q, 0x58) == 0);
        uint32_t m = 0x1CBC; memcpy(q + 4, &m, 4); CHECK(TpQueueFree(q, 0x58) == 1);
        q[0x58 + 8] = 1; CHECK(TpQueueFree(q, 0x58) == 2);            // a slot with only its +8 byte set is taken too
        memcpy(q + 2 * 0x58 + 4, &m, 4); CHECK(TpQueueFree(q, 0x58) == -1);
        uint8_t s[0x68]; memset(s, 0, sizeof s); uint32_t sp = 17000009; uint64_t mode = 2;
        memcpy(s + 4, &m, 4); memcpy(s + 0xC, &sp, 4); memcpy(s + 0x14, &mode, 8);
        CHECK(TpQueueSlotOk(s, 0x1CBC, 17000009) && TpQueueSlotOk(s, 0x1CBC, 0));  // start 0: the mission's default start, any
        CHECK(!TpQueueSlotOk(s, 0x1CBD, 17000009) && !TpQueueSlotOk(s, 0x1CBC, 17000010));
        mode = 1; memcpy(s + 0x14, &mode, 8); CHECK(!TpQueueSlotOk(s, 0x1CBC, 17000009)); }
    // the tool's own native entry: load seen, ready, 3 s settle, warp; a load during the settle starts it again; 300 s timeout
    {   int saw = 0; uint32_t tr = 0;
        CHECK(TpNativeStep(1000, 1000, 0, &saw, 1, &tr, 3000, 300000) == TN_WAIT && !saw);   // ready before any load: the old spot
        CHECK(TpNativeStep(2000, 1000, 1, &saw, 0, &tr, 3000, 300000) == TN_WAIT && saw);
        CHECK(TpNativeStep(9000, 1000, 0, &saw, 0, &tr, 3000, 300000) == TN_WAIT && tr == 0);
        CHECK(TpNativeStep(10000, 1000, 0, &saw, 1, &tr, 3000, 300000) == TN_READY && tr != 0);
        CHECK(TpNativeStep(12000, 1000, 0, &saw, 1, &tr, 3000, 300000) == TN_SETTLING);
        CHECK(TpNativeStep(12500, 1000, 1, &saw, 1, &tr, 3000, 300000) == TN_WAIT && tr == 0);  // an intro load: settle again
        CHECK(TpNativeStep(13000, 1000, 0, &saw, 1, &tr, 3000, 300000) == TN_READY);
        CHECK(TpNativeStep(16001, 1000, 0, &saw, 1, &tr, 3000, 300000) == TN_WARP);
        CHECK(TpNativeStep(301001, 1000, 0, &saw, 1, &tr, 3000, 300000) == TN_TIMEOUT); }
    // "Fight again" taken over by the mod whose fight ended there: only its owner, told once, gone when the owner stops renewing it
    {   TpAgain a; memset(&a, 0, sizeof a);
        CHECK(!TpAgainLive(&a, 1000) && !TpAgainOffer(&a, "", 1, 1000) && !TpAgainOffer(&a, 0, 1, 1000));
        CHECK(TpAgainOffer(&a, "BossRush", 1, 1000) && TpAgainLive(&a, 1001) && !TpAgainOffer(&a, "Other", 1, 1002) && !TpAgainOffer(&a, "Other", 0, 1002));
        CHECK(TpAgainOffer(&a, "BossRush", 1, 1133) && TpAgainOffer(&a, "BossRush", 0, 1210) && !TpAgainLive(&a, 1212));
        CHECK(TpAgainOffer(&a, "BossRush", 1, 2000) && !TpAgainLive(&a, 5000) && TpAgainOffer(&a, "Other", 1, 5000) && !strcmp(a.owner, "Other")); }
    // Fight again, step by step
    {   TfAgain a; memset(&a, 0, sizeof a);
        CHECK(!TfAsk(&a, 0, "x", 0) && !TfAsk(&a, "", "x", 0) && TfStep(&a, 0, 1, 0) == TF_NOTHING);
        CHECK(TfAsk(&a, "Training", "x", 1000) == 1 && TfAsk(&a, "Training", "x", 1001) == 2 && !TfAsk(&a, "BossRush", "x", 1002));  // pressed twice; somebody else
        CHECK(TfStep(&a, 1, 1, 1500) == TF_NOTHING && TfStep(&a, 0, 1, 30000) == TF_HOST && TfStep(&a, 0, 1, 30001) == TF_NOTHING);  // a load runs: after it, once
        CHECK(TfAsk(&a, "Training", "x", 30500) == 2 && a.st == TF_NONE && TfAsk(&a, "Training", "x", 31100) == 1);
        CHECK(TfStep(&a, 1, 1, 31100 + TF_LOAD_MS) == TF_LATE && a.st == TF_NONE);  // a load without an end
        CHECK(TfAsk(&a, "BossRush", "y", 200000) == 1 && !TfTake(&a, "BossRush", 200000) && TfStep(&a, 0, 0, 200010) == TF_TELL && TfStep(&a, 0, 0, 200011) == TF_NOTHING);
        CHECK(!TfTake(&a, "Training", 200020) && TfTake(&a, "BossRush", 200020) && !TfTake(&a, "BossRush", 200021) && !TfBegan(&a, "Training", 200030) && TfBegan(&a, "BossRush", 200030) && !TfBegan(&a, "BossRush", 200031));
        CHECK(TfAsk(&a, "BossMatches", 0, 300000) == 1 && TfStep(&a, 0, 0, 300001) == TF_TELL && TfStep(&a, 0, 0, 300001 + TF_TAKE_MS) == TF_LATE && !TfTake(&a, "BossMatches", 310100));  // it never answers
        CHECK(TfAsk(&a, "BossMatches", 0, 400000) == 1 && TfStep(&a, 0, 0, 400001) == TF_TELL && TfTake(&a, "BossMatches", 400002) && TfAsk(&a, "BossMatches", 0, 400500) == 2 && TfAsk(&a, "BossMatches", 0, 402000) == 1); }  // it was refused there: asked anew
    CHECK(TpEndMidTravel(0x1CBC, 1) && !TpEndMidTravel(0x1CBC, 0) && !TpEndMidTravel(0, 1));
    printf("trips_calc_test: %d checks, %d failed\n", g_n, g_f);
    return g_f != 0;
}
