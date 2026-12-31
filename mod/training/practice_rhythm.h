// practice_rhythm.h - "Boss rhythm (Beta)" of Boss Practice, Training's side: its two settings, whether it may play now, and the way to the Combat tool.
// Included by menu/tr_pages_bridge.h; the rows and the clock: menu/rhythm_menu.h. Rules: practice_rhythm_calc.h. Menu worker only.
#pragma once
#include "practice_rhythm_calc.h"
int TrPagesRhythmState(void) {
    PrhIn i; memset(&i, 0, sizeof i);
    const N3CombatApi* t = Tcb();
    i.modOn = TrModOn(); i.tool = t && t->mods_set;
    if (!i.modOn || !i.tool) return PrhState(&i);
    i.online = N3OnlineRead() != 0;
    i.active = g_tr.active != 0; i.practice = g_tr.practice != 0; i.rush = g_rf.session != 0; i.match = TrMatchHeld(); i.run = BrsRun();
    for (int s = 0; s < N3T_SLOTS; ++s) {
        if (!SlotAlive(s)) continue;
        ++i.bosses;
        if (g_slot_native[s]) ++i.natives;
        if (MvRepeatId(g_slot_chr[s])) ++i.repeats;
        else if (Nioh3Training_GetSlotStance(s) > 0) ++i.idle;
    }
    return PrhState(&i);
}
// c NULL = the boss is his own again. 1 = the tool took it; 0 = no tool, or another mode's fight holds it
int TrPagesRhythmSend(const N3RushCfg* c) { const N3CombatApi* t = Tcb(); return t && t->mods_set ? t->mods_set("Training", c) != 0 : 0; }
// [Practice] BossRhythm / BossRhythmDifficulty. v < 0 reads, else sets and saves
int TrPagesRhythmCfg(int what, int v) {
    static const char* const key[2] = {"BossRhythm", "BossRhythmDifficulty"};
    static int val[2] = {-1, -1};
    if (what < 0 || what > 1) return -1;
    if (val[what] >= 0 && v < 0) return val[what];
    char ini[MAX_PATH], s[16]; TrIniPath(ini);
    if (v < 0) { const int r = (int)GetPrivateProfileIntA("Practice", key[what], what, ini); return val[what] = r < 0 ? what : r; }
    val[what] = v; snprintf(s, sizeof s, "%d", v);
    Log("BOSS RHYTHM %s = %d (menu%s)", key[what], v, WritePrivateProfileStringA("Practice", key[what], s, ini) ? ", saved" : ", NOT saved");
    return v;
}
