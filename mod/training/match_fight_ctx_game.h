// match_fight_ctx_game.h - Training's fight recorder ("Fights" report, training_session.h FightMark*) takes the boss fight events other
// mods publish as Core ctx keys (shared/match_fight_ctx_calc.h; today Boss Rematch's BossBattleMode / BossBattleModeEnd / native
// clear hooks). Audit #12 (G-br): Boss Rematch no longer calls Nioh3Training_FightMark / _FightMarkEx / _FightToken /
// _FightConfirmWin / _SessionActive; the checks it made before calling them run here, where the recorder lives. Neither mod looks
// the other up: Boss Rematch off = no events; Training off = nothing recorded (rules 3 / 12 / 13).
// Included once at the end of report_ctx_game.h (Nioh3Training_FightMark* / _SessionActive and g_rows are defined above it);
// MfCtxTick runs from ReportCtxTick every pump frame (before its 1 s throttle).
#include "../shared/match_fight_ctx_calc.h"
static struct { int64_t seen; int own, mode; uint64_t tok; uint32_t mission; } g_mf = {-1, 0, 0, 0, 0};
// The recorder's row name: the catalogue row (id), else the boss placement, else the mission's arena row; "boss" when unknown.
static const char* MfName(const N3MfEvent* e) {
    char id[8];
    N3MfRowId(e->row, id);
    for (int i = 0; id[0] && i < g_nrows; ++i) if (!_stricmp(g_rows[i].id, id)) return g_rows[i].name;
    for (int i = 0; e->placement && i < g_nrows; ++i) if (g_rows[i].placement == e->placement) return g_rows[i].name;
    for (int i = 0; e->mission && i < g_nrows; ++i) if (g_rows[i].mission == e->mission) return g_rows[i].name;
    return "boss";
}
static void MfApply(const N3MfEvent* e) {
    if (e->phase == N3MF_START) {
        g_mf.own = 0;
        if (Nioh3Training_SessionActive() & 1) return;  // Practice / a Training Boss Match already opened its row
        char id[8];
        N3MfRowId(e->row, id);
        Nioh3Training_FightMarkEx(e->mode, 1, MfName(e), id);
        g_mf.own = 1; g_mf.mode = e->mode; g_mf.mission = e->mission;
        g_mf.tok = Nioh3Training_FightToken();
    } else if (e->phase == N3MF_WIN || e->phase == N3MF_QUIT) {
        if (!g_mf.own) return;  // not a row this source opened
        g_mf.own = 0;
        Nioh3Training_FightMark(g_mf.mode, e->phase, "");
    } else if (e->phase == N3MF_CONFIRM) {
        if (!g_mf.tok || e->mission != g_mf.mission) return;
        const uint64_t t = g_mf.tok;
        g_mf.tok = 0;
        Nioh3Training_FightConfirmWin(t);  // the recorder checks the token is still its open / last row
    }
}
static void MfCtxTick(void) {
    const Nioh3CoreApi* c = AcCore();
    if (!c || !c->ctx_get) return;
    const int64_t now = c->ctx_get(N3MF_SEQ, 0);
    if (g_mf.seen < 0) { g_mf.seen = now; return; }  // first look: nothing from before Training ran is replayed
    for (int64_t q = N3MfNext(g_mf.seen, now); q && q <= now; ++q) {
        char ke[32], kp[32];
        N3MfKey(ke, N3MF_EV_FMT, q); N3MfKey(kp, N3MF_PL_FMT, q);
        const N3MfEvent e = N3MfUnpack(c->ctx_get(ke, 0), c->ctx_get(kp, 0));
        MfApply(&e);
    }
    g_mf.seen = now;
}
