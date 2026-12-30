// report_ctx_game.h - Training publishes its report state as Core ctx keys (shared/report_ctx.h), so EngineFix's crash / snapshot
// report reads ctx and never Training's exports (2.0.28 layers audit, rules 12 / 13). Every N3_REPORT_REFRESH_MS from PstTick (next
// to AssistCtxTick; AcCore is assist_ctx_game.h's). No v4 Core = nothing published = the report says "not running".
// Included once from training.c after training_field.h (Nioh3Training_Version / _SessionMode / _SessionActive / _SlotCount /
// _SlotChr / _BossVitalsGet are all defined above it).
#include "../shared/report_ctx.h"
#include "../common/session_hold.h"
#include "match_fight_ctx_game.h"  // G-br (audit #12): boss fight events from Core ctx into the Fights recorder (every frame)
// Session state (mode / active / fight_held) goes through the GameState tool (v3, shared/abi/gamestate_abi.h; Tool=1), which also
// mirrors the ctx keys for Menu & Trips. From the pump (training_pump.h), every N3SESS_REFRESH_MS.
static void TrSessionCtxTick(void) {
    static ULONGLONG last;
    const ULONGLONG now = GetTickCount64();
    if (last && now - last < N3SESS_REFRESH_MS) return;
    last = now;
    const Nioh3CoreApi* c = N3ToolCore();
    const N3GameStateApi* gs = (const N3GameStateApi*)N3SvcGet(c, N3_GAMESTATE_SVC, 3);
    const int active = Nioh3Training_SessionActive();
    if (gs && N3_SVC_HAS(gs, N3GameStateApi, session_set) && gs->session_set)
        gs->session_set(Nioh3Training_SessionMode(), active, active || TrRosterPending() ? 1 : 0);
    else if (c) {
        static int noGsLog;
        if (!noGsLog) { noGsLog = 1; Log("GameState service unavailable: session broker off"); }
    }
    if (c) N3SessionHold(c, "Training", active || TrRosterPending());  // the Trips tool's "session": nobody adds enemies to a practice
}
static void ReportCtxSlot(const Nioh3CoreApi* c, int s, const char* what, int64_t v) {
    char key[48];
    snprintf(key, sizeof key, N3_REPORT_TR_SLOT_FMT, s, what);
    c->ctx_set(key, v);
}
static void ReportCtxTick(void) {
    MfCtxTick();  // every frame, before the report throttle
    static ULONGLONG last;
    const ULONGLONG now = GetTickCount64();
    if (last && now - last < N3_REPORT_REFRESH_MS) return;
    last = now;
    const Nioh3CoreApi* c = AcCore();
    if (!c) return;
    c->ctx_set(N3_REPORT_TR_VERSION, Nioh3Training_Version());
    c->ctx_set(N3_REPORT_TR_MODE, Nioh3Training_SessionMode());
    c->ctx_set(N3_REPORT_TR_ACTIVE, Nioh3Training_SessionActive());
    int n = Nioh3Training_SlotCount();
    if (n > N3_REPORT_TR_SLOT_MAX) n = N3_REPORT_TR_SLOT_MAX;
    c->ctx_set(N3_REPORT_TR_SLOTS, n);
    for (int s = 0; s < n; ++s) {
        const uint32_t chr = Nioh3Training_SlotChr(s);
        uint64_t hc = 0, hm = 0;
        float kc = 0, km = 0;
        int cfg[4] = {0, 0, 100, 100};
        const int live = chr ? Nioh3Training_BossVitalsGet(s, &hc, &hm, &kc, &km, cfg) : -2;
        ReportCtxSlot(c, s, "chr", chr);
        ReportCtxSlot(c, s, "live", live);
        ReportCtxSlot(c, s, "hp", (int64_t)hc);
        ReportCtxSlot(c, s, "hpmax", (int64_t)hm);
        ReportCtxSlot(c, s, "ki", (int64_t)kc);
        ReportCtxSlot(c, s, "kimax", (int64_t)km);
        ReportCtxSlot(c, s, "cfg", (int64_t)((cfg[0] & 1) | (cfg[1] & 1) << 1 | (int64_t)(cfg[2] & 0xFFF) << 8 | (int64_t)(cfg[3] & 0xFFF) << 20));
    }
    c->ctx_set(N3_REPORT_TR_BEAT, (int64_t)now);  // last: a reader that sees this beat sees the values above
}
