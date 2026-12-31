// tr_page_defaults.h - the defaults of Training's own pages, for "Reset this page" and "Reset this mod" (shared/abi/reset_abi.h; the rows are the page kit's).
// Only a page's own controls; never a trip, a fight, a refill or a delete. Included by tr_pages.h inside the Training menu
// namespace (TrainingExport, PstSet, BvSet, SlotChr, MoveBoss, ...); Nioh3Training/tests/tr_page_defaults_test.cpp includes it
// with stubs and runs every page offline.
#pragma once
// 1 = the boss of a match: it fights with its own health and Ki. A Training boss waits with infinite health, in a Practice session (2) also Ki.
int BossSession() {
    using ModeFn = int (*)();
    const auto mode = (ModeFn)TrainingExport("Nioh3Training_SessionMode");
    return InMatch() ? 1 : mode ? mode() : 0;
}
bool BossFights() { return BossSession() == 1; }
// Every setting of a page: f(it is not at its default, set() -> it worked). A setting this Training cannot read (-1) is left out.
// all = for "Reset this mod": without what the Fight options also show, those count there.
template <class F> void EachDefault(int page, bool all, F&& f) {
    const auto stats = [&](std::initializer_list<int> ids) { if (PstAvailable()) for (int id : ids) f(PstGet(id) != PstDefault(id), [id] { return PstSet(id, PstDefault(id)) >= 0; }); };
    const auto off = [&](const char* set, int now) {  // a switch that is saved
        using Set = int (*)(int);
        if (const auto s = (Set)TrainingExport(set); s && now >= 0) f(now != 0, [s] { return s(0) >= 0; });
    };
    if (page == uDojo) {
        for (int i = 0; i < DJ_N; ++i) f(TrPagesDojoGet(i) != DjDefault(i), [i] { return TrPagesDojoSet(i, DjDefault(i)) == DjDefault(i); });
    } else if (page == uPlayer) {  // flattened: health, player stats, and Player trainers (Stone of Penance is not a setting)
        using Set = int (*)(int, int);
        if (const auto set = (Set)TrainingExport("Nioh3Training_SetPlayerCantDie"); set && !all) f(CantDieGet() > 0, [set] { return set(0, 1) >= 0; });
        if (!all) stats({PS_PLAYER_INF_KI, PS_DMG_DEALT});
        stats({PS_PLAYER_INF_NIN, PS_PLAYER_INF_SOUL, PS_KI_DEALT, PS_PLAYER_SPEED});
        if (PstAvailable() && PstGet(PS_AP_FULL) >= 0) stats({PS_AP_FULL, PS_AP_HOLD});
        off("Nioh3Training_BifSet", BifGet());
        off("Nioh3Training_KptSet", KptGet());
    } else if (page == uPlayerStats) {
        if (!all) stats({PS_PLAYER_INF_KI, PS_DMG_DEALT});
        stats({PS_PLAYER_INF_NIN, PS_PLAYER_INF_SOUL, PS_KI_DEALT, PS_PLAYER_SPEED});
        if (PstAvailable() && PstGet(PS_AP_FULL) >= 0) stats({PS_AP_FULL, PS_AP_HOLD});
    } else if (page == uBossKi) {
        stats({PS_BOSS_KI_DRAIN, PS_ONE_HIT_KI, PS_HOLD_KI_BREAK, PS_HOLD_KI_V2, PS_KI_FLOOR, PS_KI_LOG});
    } else if (page == uPracticeHub) {  // the freeze, Step frame and Reset fight are no settings
        f(TrPagesRhythmCfg(0, -1) != 0, [] { return TrPagesRhythmCfg(0, 0) == 0; });
        f(TrPagesRhythmCfg(1, -1) != brush::kDiffVeteran, [] { return TrPagesRhythmCfg(1, brush::kDiffVeteran) == brush::kDiffVeteran; });
    } else if (page == uTools) {
        if (!all) f(g_stSec != 3, [] { g_stSec = 3; return true; });
        using Timer = int (*)(int, int);
        if (const auto timer = (Timer)TrainingExport("Nioh3Training_StanceTimer"); timer && !all) f(StanceTimerLeft(nullptr) > 0, [timer] { timer(0, 0); return true; });  // not armed
        f(TrPagesMovesKey(-1) != 0, [] { TrPagesMovesKey(0); return true; });
    } else if (page == uBossVitals) {
        const BvView v = BvRead(g_bvSlot);
        const int def[4] = {!BossFights(), BossSession() == 2, 100, 100};
        static constexpr int kWhat[4] = {BV_INF_HP, BV_INF_KI, BV_HP_PCT, BV_KI_PCT};
        for (int i = 0; v.live > 0 && i < 4; ++i) f(v.cfg[i] != def[i], [&def, i] { return BvSet(g_bvSlot, kWhat[i], def[i]) >= 0; });
    } else if (page == uBoss) {
        const uint32_t chr = SlotChr(g_bossSlot);
        if (!chr) return;
        using SlotSet = int (*)(int, int);
        using GapSet = int (*)(uint32_t, int, int);
        using LastSet = int (*)(uint32_t, int);
        const bool waits = !BossFights();
        if (const auto set = (LastSet)TrainingExport("Nioh3Training_SetRepeatLast")) f(RepeatLastGet(chr) != 0, [=] { set(chr, 0); return true; });  // -1 = it stopped
        if (const auto set = (SlotSet)TrainingExport("Nioh3Training_SetSlotStance")) f(StanceIdle(SlotStance(g_bossSlot)) != waits, [=] { return set(g_bossSlot, waits) > 0; });
        if (const auto set = (SlotSet)TrainingExport("Nioh3Training_SetSlotAggro")) f(BossAggroGet() > 0, [=] { return set(g_bossSlot, 0) >= 0; });
        if (const auto set = (GapSet)TrainingExport("Nioh3Training_SetRepeatGapChr")) f(BossGapGet() != 2000, [=] { return set(chr, 2000, 1) >= 0; });
    } else if (page == uMoveCat) {
        const uint32_t chr = MoveBoss();
        using Allow = int (*)(uint32_t, uint32_t, int, int);
        using Repeat = int (*)(uint32_t, uint32_t, int);
        const auto allow = (Allow)TrainingExport("Nioh3Training_SetMoveAllowed");
        const auto repeat = (Repeat)TrainingExport("Nioh3Training_SetMoveRepeat");
        for (int i = 0; chr && i < N3_MOVE_COUNT; ++i) {
            const N3Move& m = kN3Moves[i];
            if (m.chr != chr || N3MoveProtected(m.id)) continue;
            const bool sequence = g_moveCat == kMcSeq;
            if (sequence ? !SeqHead(chr, m.id) && RepeatIsOne(chr) : N3MoveCat(&m) != g_moveCat) continue;
            if (repeat) f(MoveRepeating(m), [&] { return repeat(chr, m.id, 0) > 0; });
            if (!sequence && allow) f(MoveAllowed(m) == 0, [&] { return allow(chr, m.id, 1, 1) > 0; });
        }
    }
}
// page 0 = the saved settings of every page; a boss's own pages (his behaviour, health, moves) are his, not Training's
template <class F> void ResetPages(int page, F&& f) {
    if (page) EachDefault(page, false, f);
    else for (int p : {uPracticeHub, uDojo, uPlayer, uBossKi, uTools}) EachDefault(p, true, f);
}
int32_t ResetDiffer(int32_t page) {
    const pk::Quiet q;
    if (page == uFight) return fightopt::Differ(FoSet());
    int n = 0, k = 0;
    ResetPages(page, [&](bool differs, auto&&) { ++n; k += differs; });
    return n ? k : -1;
}
int32_t ResetSet(int32_t page) {
    const pk::Quiet q;
    if (page == uFight) return fightopt::Reset(FoSet());
    int no = 0;
    ResetPages(page, [&](bool differs, auto&& set) { if (differs && !set()) ++no; });
    return no;
}
