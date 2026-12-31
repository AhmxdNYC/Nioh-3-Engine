// match_fight_ctx_game.h - Training's fight recorder ("Fights" report, training_session.h FightMark*) takes the boss fight events other
// mods publish as Core ctx keys (shared/match_fight_ctx_calc.h; today Boss Rematch's BossBattleMode / BossBattleModeEnd / native
// clear hooks). Audit #12 (G-br): Boss Rematch no longer calls Nioh3Training_FightMark / _FightMarkEx / _FightToken /
// _FightConfirmWin / _SessionActive; the checks it made before calling them run here, where the recorder lives. Neither mod looks
// the other up: Boss Rematch off = no events; Training off = nothing recorded (rules 3 / 12 / 13).
// Included once at the end of report_ctx_game.h (Nioh3Training_FightMark* / _SessionActive and g_rows are defined above it);
// MfCtxTick runs from ReportCtxTick every pump frame (before its 1 s throttle).
#include "../shared/match_fight_ctx_calc.h"
#ifndef MF_BOSSES_GET
#define MF_BOSSES_GET() ((const N3BossesApi*)N3ToolGet(N3_BOSSES_SVC, 8, N3_BOSSES_DLL))
#endif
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
    const N3BossesApi* b = MF_BOSSES_GET();
    if (!b || !N3_SVC_HAS(b, N3BossesApi, fight_ev_read) || !b->fight_ev_read) return;
    N3BossFightEv evs[N3_BOSSES_FIGHT_RING];
    const int32_t n = b->fight_ev_read(&g_mf.seen, evs, N3_BOSSES_FIGHT_RING);
    for (int32_t i = 0; i < n; ++i) {
        N3MfEvent e;
        e.phase = evs[i].phase; e.mode = evs[i].mode; e.row = evs[i].row;
        e.mission = evs[i].mission; e.placement = evs[i].placement;
        MfApply(&e);
    }
}
