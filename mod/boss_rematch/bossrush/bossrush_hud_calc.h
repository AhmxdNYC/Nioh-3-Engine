// bossrush_hud_calc.h - Boss Rush HUD snapshot: the run (bossrush_run_calc.h) -> N3RushHud (../shared/rush_hud_abi.h), which EngineFix
// draws into the game's frame (overlay/osd/rushhud.h). Also the HUD position keys of the saved settings. Pure: tests/boss_rush_test.cpp.
// The driver (bossrush_driver.h RushPublish) sends it through Nioh3EngineFix_RushHud every tick.
#pragma once
#include <cstdio>
#include <cstring>
#include <string>
#include "bossrush_run_calc.h"
#include "../../shared/rush_hud_abi.h"

namespace brush {

constexpr uint64_t kSummaryShowMs = 15000;  // the end-of-run card stays this long
constexpr uint64_t kSummaryAfterReturnMs = 6000;  // and at least this long after the return home (2.0.16-test6: a defeat sends the player back)
// while Training's return home runs (ReturnInfo bit 16) a live card is kept: it ends kSummaryAfterReturnMs after the player is back,
// never before its own kSummaryShowMs. A card already over stays over.
inline uint64_t SummaryHold(uint64_t until, uint64_t now, bool returning) {
    if (!returning || !until || now >= until) return until;
    return until - now < kSummaryAfterReturnMs ? now + kSummaryAfterReturnMs : until;
}

// ---- position (settings hud_pos=left|right|top) ----
inline const char* HudPosKey(int p) { return p == N3HUD_POS_RIGHT ? "right" : p == N3HUD_POS_TOP ? "top" : "left"; }
inline const char* HudPosName(int p) { return p == N3HUD_POS_RIGHT ? "Right" : p == N3HUD_POS_TOP ? "Top centre" : "Left"; }
inline int HudPosParse(const std::string& v, int def) {
    for (int p = 0; p < N3HUD_POS_COUNT; ++p) if (v == HudPosKey(p)) return p;
    return def;
}
inline int HudPosStep(int p, int dir) { return ((p + (dir < 0 ? N3HUD_POS_COUNT - 1 : 1)) % N3HUD_POS_COUNT + N3HUD_POS_COUNT) % N3HUD_POS_COUNT; }

// ---- the snapshot ----
struct HudInputs {
    bool on = true;              // settings: HUD on
    int pos = N3HUD_POS_LEFT;    // settings: where
    uint64_t summaryUntil = 0;   // the end-of-run card shows until then
    const char* wait = "";       // the gate the queued boss waits on ("" = none)
    int speedPct = 0;            // Training's live boss speed (0 = unknown)
    const char* speedEvent = ""; // its event name ("" = none)
    const char* note = "";       // the end card's small line ("New best!", bossrush_records.h; "" = none)
};
inline int HudSplitState(const Run& r, int i) {
    const Entry& x = r.e[(size_t)i];
    if (x.cleared) return N3HUD_SPLIT_CLEARED;
    if (x.deaths) return N3HUD_SPLIT_DIED;
    if (r.Active() && i == r.cur) return N3HUD_SPLIT_CURRENT;
    return N3HUD_SPLIT_PENDING;
}
inline int HudOutcome(Outcome o) { return o == kCleared ? N3HUD_OUT_CLEARED : o == kDiedEnd ? N3HUD_OUT_DIED : N3HUD_OUT_ENDED; }
inline int HudPhase(Phase p) { return p == kQueued ? N3HUD_QUEUED : p == kStarting ? N3HUD_STARTING : N3HUD_FIGHTING; }
// 2.0.16-test8: Style Meter keeps its per-fight result cards while this is true: the run is live, or it is over and its end card is still
// up (SummaryHold keeps that through the return home). The HUD's on / off setting does not matter.
inline bool RushCardHold(const Run& r, uint64_t now, uint64_t summaryUntil) { return r.Active() || (r.phase == kDone && now < summaryUntil); }
// fills h; false = nothing to show (HUD off, no run, or the card's time is over): send mode HIDE
inline bool FillHud(const Run& r, uint64_t now, const HudInputs& in, N3RushHud& h) {
    memset(&h, 0, sizeof h);
    h.size = sizeof h; h.version = N3RUSHHUD_VERSION; h.mode = N3HUD_HIDE;
    h.pos = in.pos >= 0 && in.pos < N3HUD_POS_COUNT ? in.pos : N3HUD_POS_LEFT;
    const bool summary = r.phase == kDone && now < in.summaryUntil && r.Total() > 0;
    if (!in.on || (!r.Active() && !summary)) return false;
    h.mode = summary ? N3HUD_SUMMARY : N3HUD_RUN;
    h.cur = r.cur; h.total = r.Total(); h.cleared = r.Cleared();
    h.infHp = r.infHp;
    h.runMs = (uint32_t)r.Elapsed(now); h.bossMs = (uint32_t)r.Segment(now);
    snprintf(h.diff, sizeof h.diff, "%s", r.diff.c_str());
    if (const Entry* e = r.Current()) snprintf(h.boss, sizeof h.boss, "%s", e->name.c_str());
    h.nSplits = r.Total() < N3RUSHHUD_MAX_SPLITS ? r.Total() : N3RUSHHUD_MAX_SPLITS;
    for (int i = 0; i < h.nSplits; ++i) {
        snprintf(h.split[i].name, sizeof h.split[i].name, "%s", r.e[(size_t)i].name.c_str());
        h.split[i].ms = (uint32_t)r.e[(size_t)i].splitMs;
        h.split[i].state = HudSplitState(r, i);
    }
    if (summary) {
        h.outcome = HudOutcome(r.outcome);
        snprintf(h.outcomeText, sizeof h.outcomeText, "%s", OutcomeText(r.outcome));
        if (r.outcome != kCleared) snprintf(h.status, sizeof h.status, "%s", r.why);
        snprintf(h.note, sizeof h.note, "%s", in.note ? in.note : "");
        return true;
    }
    h.phase = HudPhase(r.phase);
    const int secs = NextInSecs(r, now);
    const bool waiting = r.phase == kQueued && !secs && in.wait && in.wait[0];
    h.nextSecs = secs > 0 ? secs : waiting ? -1 : 0;
    if (waiting) snprintf(h.status, sizeof h.status, "%s", in.wait);
    if (r.phase == kFighting) {
        h.speedPct = in.speedPct;
        snprintf(h.speedEvent, sizeof h.speedEvent, "%s", in.speedEvent ? in.speedEvent : "");
    }
    return true;
}

}  // namespace brush
