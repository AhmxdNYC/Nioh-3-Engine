// move_combo_hold.h - a combo under Stand still (move_combo.h): is that boss's slot hold on, off for one round (his own AI plays the combo), on again.
// First made by Zack7214 in public v2.0.30. Included by training_ki_break.h after move_toggle.h; the hold itself: training_gate.h SphTick.
#pragma once
static inline int MvCmbAiHeld(uint32_t chr) {
    if (!chr) return 0;
    for (int s = 0; s < N3T_SLOTS; ++s)
        if (g_slot_chr[s] == chr && g_sph[s].phase && g_sph[s].ms == SPH_TRAINING && !g_sph[s].chase && !InterlockedCompareExchange(&g_slot_fight[s], 0, 0)) return 1;
    return 0;
}
// user 2026-12-25 16:0x (move_combo.h): a combo under Stand still lifts that slot's hold (Fight normally, his own AI) and gives it back after
static inline int MvCmbLiftHold(uint32_t chr) {
    if (!chr) return 0;
    for (int s = 0; s < N3T_SLOTS; ++s)
        if (g_slot_chr[s] == chr && g_sph[s].phase && g_sph[s].ms == SPH_TRAINING && !g_sph[s].chase && !InterlockedCompareExchange(&g_slot_fight[s], 0, 0)) {
            InterlockedExchange(&g_slot_fight[s], 1);
            return s + 1;
        }
    return 0;
}
static inline void MvCmbRestoreHold(int s1) {
    const int s = s1 - 1;
    if (s < 0 || s >= N3T_SLOTS) return;
    InterlockedExchange(&g_slot_fight[s], 0); InterlockedExchange(&g_slot_rehold[s], 1);
    Log("COMBO slot %c: Stand still again (the combo repeat stopped)", 'A' + s);
}
