// tr_ctx_calc.h - what Boss Rematch reads about a Training session, from the Core ctx keys Training already publishes for the crash
// report (shared/report_ctx.h report.tr.*; training/report_ctx_game.h). No Training export, no Training header (rules 3 / 12 / 13).
// Pure: the caller passes a ctx getter. Training off / not installed / stopped publishing (beat older than N3_REPORT_FRESH_MS) =
// no session, mode 0, no bosses: Boss Rematch then works alone (its Return gate shows the Boss Match rows only).
// Uses: the Return gate's page mode and title (was Nioh3Training_SessionMode), the stale fight-flag heal's "Training owns the fight"
// (was _SessionActive), the gate's 'Active bosses (N)' combo row (was _SlotCount / _SlotChr). Tests: Nioh3BossRematch/tests/tr_ctx_test.cpp.
#pragma once
#include <stdint.h>
#include <stdio.h>
#include "../shared/report_ctx.h"

struct TrCtx {
    bool fresh = false;  // Training published within N3_REPORT_FRESH_MS
    int mode = 0;        // 0 none, 1 Boss Match / native boss slots, 2 Practice (Nioh3Training_SessionMode)
    int active = 0;      // bit 0 session live, bit 1 a summoned boss alive (Nioh3Training_SessionActive)
    int bosses = 0;      // Training boss slots with a boss in them (chr != 0), at most N3_REPORT_TR_SLOT_MAX
};
// get(key, def): Core ctx_get or a test stub. now = GetTickCount64().
template <class Get> TrCtx TrCtxRead(Get&& get, uint64_t now) {
    TrCtx t;
    const int64_t beat = get(N3_REPORT_TR_BEAT, 0);
    if (beat <= 0 || (uint64_t)beat > now + 1000 || now - (uint64_t)beat > N3_REPORT_FRESH_MS) return t;
    t.fresh = true;
    const int64_t m = get(N3_REPORT_TR_MODE, 0), a = get(N3_REPORT_TR_ACTIVE, 0);
    t.mode = m == 1 || m == 2 ? (int)m : 0;
    t.active = (int)(a & 3);
    int64_t n = get(N3_REPORT_TR_SLOTS, 0);
    if (n < 0) n = 0;
    if (n > N3_REPORT_TR_SLOT_MAX) n = N3_REPORT_TR_SLOT_MAX;
    char key[48];
    for (int s = 0; s < (int)n; ++s) {
        snprintf(key, sizeof key, N3_REPORT_TR_SLOT_FMT, s, "chr");
        t.bosses += get(key, 0) != 0;
    }
    return t;
}
