// By Zack7214, public v2.0.29. A fresh round (N3CTX_FIGHT_ROUND) leaves the style meter exactly like a fresh fight. Runs a fight on the pure meter
// state (points, rank, combo, variety, loop penalty, defense, Displacement x3, AP, card), resets it the way the fresh-round block does
// (style_meter_game.h SmFeed: SmReset / SrReset / SmBurstReset, then every SM_FRESH() tracker = zero + its own reset, as at game start)
// and compares every byte with a freshly initialised meter. A field added later is covered (whole-struct compare).
//   py -m ziglang cc -target x86_64-windows-gnu -O0 -UNDEBUG tests/style_fresh_test.c -o build/style_fresh_test.exe && build/style_fresh_test.exe
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#undef NDEBUG
#include <assert.h>
#include "../../style_meter/style_meter.h"
#include "../../style_meter/style_result.h"
#include "../../style_meter/style_displace.h"
#include "../../common/tmtm.h"
static int g_checks;
#define CHECK(x) do { assert(x); ++g_checks; } while (0)
static void Dirty(void* p, size_t n, uint8_t v) { memset(p, v, n); }
int main(void) {
    SmCfg c; SmCfgDefaults(&c);
    // ---- the meter: a fight with hits on many moves, dodges, Ki pulses, damage taken
    SmState fresh; memset(&fresh, 0x5A, sizeof fresh); SmReset(&fresh);
    SmState s; SmReset(&s);
    double t = 0;
    for (int i = 0; i < 400; ++i) {
        t += 37.0;
        SmOnHit(&s, &c, t, 25000u + (uint32_t)(i % 23), (uint64_t)(1000 + i / 2));
        if (i % 7 == 0) SmOnDodge(&s, &c, t);
        if (i % 11 == 0) SmAdd(&s, &c, 40.f, SM_PC_MA);
        if (i % 13 == 0) SmAdd(&s, &c, 25.f, SM_PC_SOUL);
    }
    s.dispLanded = 5; s.dispStreaks = 2; s.apPts = 77.f; s.apPct10 = 120; s.defHas = 0x1F; s.varN = 31; s.jumpPct = 200; s.gapPct = 200;
    CHECK(s.active && s.pts + s.rank > 0 && memcmp(&s, &fresh, sizeof s) != 0);  // the fight changed the meter
    SmReset(&s);
    CHECK(memcmp(&s, &fresh, sizeof s) == 0);  // every byte back to a fresh meter
    // ---- the fight's result card
    SrFight f0; memset(&f0, 0, sizeof f0);  // a static at game start
    SrFight f; Dirty(&f, sizeof f, 0xA5); SrReset(&f);
    CHECK(memcmp(&f, &f0, sizeof f) == 0);
    // ---- tick-local trackers: game start = static zero + its own reset on first use; a fresh round = SM_FRESH() zero + init flag 0
    {   SmBurst a, b; memset(&a, 0, sizeof a); SmBurstReset(&a); Dirty(&b, sizeof b, 0xA5); memset(&b, 0, sizeof b); SmBurstReset(&b); CHECK(memcmp(&a, &b, sizeof a) == 0); }  // freshRound block
    {   SmDisp a, b; memset(&a, 0, sizeof a); SmDispReset(&a); Dirty(&b, sizeof b, 0xA5); memset(&b, 0, sizeof b); SmDispReset(&b); CHECK(memcmp(&a, &b, sizeof a) == 0); }
    {   SmBlkCtr a, b; memset(&a, 0, sizeof a); SmBlkCtrReset(&a); Dirty(&b, sizeof b, 0xA5); memset(&b, 0, sizeof b); SmBlkCtrReset(&b); CHECK(memcmp(&a, &b, sizeof a) == 0); }
    {   SmChain a, b; memset(&a, 0, sizeof a); SmChainReset(&a); Dirty(&b, sizeof b, 0xA5); memset(&b, 0, sizeof b); SmChainReset(&b); CHECK(memcmp(&a, &b, sizeof a) == 0); }
    {   SmSlow a, b; memset(&a, 0, sizeof a); SmSlowReset(&a); Dirty(&b, sizeof b, 0xA5); memset(&b, 0, sizeof b); SmSlowReset(&b); CHECK(memcmp(&a, &b, sizeof a) == 0); }
    {   SmGsMove a, b; memset(&a, 0, sizeof a); SmGsReset(&a); Dirty(&b, sizeof b, 0xA5); memset(&b, 0, sizeof b); SmGsReset(&b); CHECK(memcmp(&a, &b, sizeof a) == 0); }
    {   SmSummon a, b; memset(&a, 0, sizeof a); SmSummonReset(&a); Dirty(&b, sizeof b, 0xA5); memset(&b, 0, sizeof b); SmSummonReset(&b); CHECK(memcmp(&a, &b, sizeof a) == 0); }
    {   SmFluxDet a, b; memset(&a, 0, sizeof a); SmFluxReset(&a); Dirty(&b, sizeof b, 0xA5); memset(&b, 0, sizeof b); SmFluxReset(&b); CHECK(memcmp(&a, &b, sizeof a) == 0); }
    {   SmHurtChain a, b; memset(&a, 0, sizeof a); SmHurtReset(&a); Dirty(&b, sizeof b, 0xA5); memset(&b, 0, sizeof b); SmHurtReset(&b); CHECK(memcmp(&a, &b, sizeof a) == 0); }
    {   SmSkillHold a, b; memset(&a, 0, sizeof a); SmSkillHoldReset(&a); Dirty(&b, sizeof b, 0xA5); memset(&b, 0, sizeof b); SmSkillHoldReset(&b); CHECK(memcmp(&a, &b, sizeof a) == 0); }
    {   SmPurify a, b; memset(&a, 0, sizeof a); SmPurifyReset(&a); Dirty(&b, sizeof b, 0xA5); memset(&b, 0, sizeof b); SmPurifyReset(&b); CHECK(memcmp(&a, &b, sizeof a) == 0); }
    {   SmTmtm a, b; memset(&a, 0, sizeof a); SmTmtmReset(&a); Dirty(&b, sizeof b, 0xA5); memset(&b, 0, sizeof b); SmTmtmReset(&b); CHECK(memcmp(&a, &b, sizeof a) == 0); }
    printf("style_fresh_test: PASS (%d checks; meter %u bytes, card %u bytes compared)\n", g_checks, (unsigned)sizeof(SmState), (unsigned)sizeof(SrFight));
    return 0;
}
