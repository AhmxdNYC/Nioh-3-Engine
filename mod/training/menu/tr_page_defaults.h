// tr_page_defaults.h - 'Reset to defaults' of Training's own pages (#83530, moved from Boss Rematch's page_defaults_menu.h, F-tr).
// Only this page's own controls; never a trip, a fight, a refill or a delete. Included by tr_pages.h inside the Training menu
// namespace (TrainingExport, PstSet, BvSet, SlotChr, MoveBoss, ...); Nioh3Training/tests/tr_page_defaults_test.cpp includes it
// with stubs and runs every page offline.
#pragma once
constexpr int kItPageDefaults = -69;
bool PageHasDefaults(int page) {
    return page == uDojo || page == uFightRules ||  // G-br: Death and loot (moved from Boss Rematch)
           page == uPlayer || page == uBossVitals || page == uBoss || page == uMoveCat || page == uPlayerStats || page == uBossKi ||
           (page == uPracticeHub && TrainingExport("Nioh3Training_PracticeFreeze")) ||
           (page == uTools && SpawnedCount() && TrainingExport("Nioh3Training_StanceTimer"));
}

// ---- 'Reset to defaults' (#83530): only this page's own controls; never a trip, a fight, a refill or a delete ----
template <size_t N> bool ResetPracticeStats(const int (&ids)[N]) {
    if (!PstAvailable()) return true;
    bool ok = true;
    for (int id : ids) if (PstSet(id, PstDefault(id)) < 0) ok = false;
    return ok;
}
bool ResetPageDefaults() {
    const int page = g_uiPages.page;
    if (!PageHasDefaults(page)) return false;
    bool ok = true;
    if (page == uDojo) ok = DojoDefaults();
    else if (page == uFightRules) {  // G-br: Boss Rematch's old page defaults: death animation OFF, final blow ON, loot OFF, No grapple OFF, 6 s / 1 s
        using Death = void (*)(int, int, int, int);
        using NoFin = void (*)(int, int);
        using Tuning = int (*)(int, int, int);
        if (const auto set = (Death)TrainingExport("Nioh3Training_SetDeathCfg")) set(0, 1, 0, 1);
        if (const auto set = (NoFin)TrainingExport("Nioh3Training_SetNoFinisher")) set(0, 1);
        if (const auto set = (Tuning)TrainingExport("Nioh3Training_SetTuning")) {
            if (set(0, 6000, 1) < 0) ok = false;
            if (set(1, 1000, 1) < 0) ok = false;
        }
    } else if (page == uPlayer) {  // TASK #137249: Player keeps Health; the stats reset on their own page
        using Set = int (*)(int, int);
        if (const auto set = (Set)TrainingExport("Nioh3Training_SetPlayerCantDie")) ok = set(0, 1) >= 0;
        using S1 = int (*)(int);
        // rule 13: no DPS timer here; the DPS Meter's own tab owns it (mod/dpsmeter/manifest.ini 'Timed test', TimerSec default 0)
        if (const auto bif = (S1)TrainingExport("Nioh3Training_BifSet")) bif(0);  // human 2026-12-15
        if (const auto kp = (S1)TrainingExport("Nioh3Training_KptSet")) kp(0);  // human 2026-12-15
    } else if (page == uPlayerStats) {
        const int ids[] = {PS_PLAYER_INF_KI, PS_PLAYER_INF_NIN, PS_PLAYER_INF_SOUL, PS_DMG_DEALT, PS_SOUL_DMG, PS_SOUL_DMG_TF, PS_KI_DEALT, PS_PLAYER_SPEED};
        ok = ResetPracticeStats(ids);
    } else if (page == uBossKi) {
        const int ids[] = {PS_DMG_TAKEN, PS_BOSS_KI_DRAIN, PS_ONE_HIT_KI, PS_HOLD_KI_BREAK, PS_HOLD_KI_V2, PS_KI_FLOOR, PS_KI_LOG, PS_BOSS_NUMBERS, PS_BOSS_SPEED};
        ok = ResetPracticeStats(ids);
    } else if (page == uPracticeHub) {
        ok = PfzCall(0) >= 0;  // release freeze only; never Step frame or Reset fight
    } else if (page == uTools) {
        g_stSec = 3;
        using Timer = int (*)(int, int);
        if (const auto timer = (Timer)TrainingExport("Nioh3Training_StanceTimer")) timer(0, 0);  // unarmed shipped state
    } else if (page == uBossVitals) {
        if (BvAvailable()) {
            if (BvSet(g_bvSlot, BV_INF_HP, 0) < 0) ok = false;
            if (BvSet(g_bvSlot, BV_INF_KI, 0) < 0) ok = false;
            if (BvSet(g_bvSlot, BV_HP_PCT, 100) < 0) ok = false;
            if (BvSet(g_bvSlot, BV_KI_PCT, 100) < 0) ok = false;
        }
    } else if (page == uBoss) {
        const uint32_t chr = SlotChr(g_bossSlot);
        if (!chr) { BossGone(); return false; }
        using SlotSet = int (*)(int, int);
        using GapSet = int (*)(uint32_t, int, int);
        using LastSet = int (*)(uint32_t, int);
        using ModeFn = int (*)();
        const auto mode = (ModeFn)TrainingExport("Nioh3Training_SessionMode");
        const bool bossMatch = InBossMatch() || (mode && mode() == 1);  // a Boss Match boss fights; a Training boss waits
        if (const auto set = (LastSet)TrainingExport("Nioh3Training_SetRepeatLast")) set(chr, 0);  // -1 means successfully stopped
        if (const auto set = (SlotSet)TrainingExport("Nioh3Training_SetSlotStance")) if (set(g_bossSlot, bossMatch ? 0 : 1) <= 0) ok = false;
        if (const auto set = (SlotSet)TrainingExport("Nioh3Training_SetSlotAggro")) if (set(g_bossSlot, 0) < 0) ok = false;
        if (const auto set = (GapSet)TrainingExport("Nioh3Training_SetRepeatGapChr")) if (set(chr, 1000, 1) < 0) ok = false;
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
            if (sequence ? !SeqHead(chr, m.id) : N3MoveCat(&m) != g_moveCat) continue;
            if (MoveRepeating(m) && repeat) if (repeat(chr, m.id, 0) <= 0) ok = false;
            if (!sequence && allow && MoveAllowed(m) == 0) if (allow(chr, m.id, 1, 1) <= 0) ok = false;
        }
    }
    snprintf(g_msg, sizeof g_msg, ok ? "Page defaults restored. Session-only controls stay session-only." :
        "Some page defaults could not be applied; check that the boss is still active.");
    return ok;
}
