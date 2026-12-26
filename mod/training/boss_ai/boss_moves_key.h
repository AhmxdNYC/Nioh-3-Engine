// boss_moves_key.h - Shift + M (KeyMoveList, off until [Practice] MoveListKey = 1): the moves of the boss in front of the player, on his own page in the mod
// menu (menu/tr_pages.h uBoss; the menu pauses the fight). The game's own bosses have a slot like Training's (native_slots_game.h), so a repeat works on them too.
// First made by Zack7214 in public v2.0.29 (Boss move list). Included by boss_hotkeys_game.h; game thread, except MlkTake / MlkSet (menu).
#pragma once
static int g_cfg_mlk;
static volatile LONG g_mlk_ask;  // slot + 1, until the page takes it
static DWORD g_mlk_t; static int g_mlk_open;
static int BrsRun(void);  // boss_reset.h: a Roguelike run
static int TrMatchHeld(void);
// 1 = the menu that is open came from this key: another press closes it
static int MlkOurs(void) { if (g_mlk_open && !GateMenuOpen() && GetTickCount() - g_mlk_t > 2500) g_mlk_open = 0; return g_mlk_open; }
static int MlkSlot(void) {  // the nearest living boss, -1 = none
    float pp[4]; const int have = PlayerPos(pp); int best = -1; float bd = 0;
    for (int s = 0; s < N3T_SLOTS; ++s) {
        float at[3], d = 0;
        if (!SlotAlive(s) || !g_slot_act[s] || !g_slot_chr[s]) continue;
        if (have && GameRead(g_slot_act[s] + 0x110, at, sizeof at)) d = (at[0] - pp[0]) * (at[0] - pp[0]) + (at[2] - pp[2]) * (at[2] - pp[2]);
        if (best < 0 || d < bd) { best = s; bd = d; }
    }
    return best;
}
static const char* MlkNo(void) {  // why not here
    if (g_rf.session || (g_tr.active && !g_tr.practice) || TrMatchHeld() || BrsRun()) return "not in a Boss Rush or Roguelike run";
    return !(g_tr.active && g_tr.practice) && CdOnlineRead() ? "not in online play" : 0;
}
static void MlkPress(void) {
    if (GateMenuOpen()) {
        int (*mc)(const char*) = N3Ef()->menu_close;
        if (MlkOurs() && mc) mc("Shift + M");
        g_mlk_open = 0;
        return;
    }
    const char* no = MlkNo(); const int s = no ? -1 : MlkSlot();
    if (no) { BhkSay("Boss moves: %s", no); return; }
    if (s < 0) { BhkSay("Boss moves: no boss here"); return; }
    const N3MenuStateApi* ms = (const N3MenuStateApi*)N3ToolGet(N3_MENUSTATE_SVC, 7, 0);
    g_mlk_t = GetTickCount(); InterlockedExchange(&g_mlk_ask, s + 1);
    g_mlk_open = N3_SVC_HAS(ms, N3MenuStateApi, open_page) && ms->open_page && ms->open_page("page.Training");
    if (!g_mlk_open) { InterlockedExchange(&g_mlk_ask, 0); BhkSay("Boss moves: the mod menu cannot open right now"); }
    Log("MOVE LIST: key pressed, boss %c (%u), menu %d", 'A' + s, g_slot_chr[s], g_mlk_open);
}
static int MlkTake(void) { const int s = (int)InterlockedExchange(&g_mlk_ask, 0); return s && GetTickCount() - g_mlk_t < 2500 ? s : 0; }
static int MlkSet(int on) {  // saved
    char ini[MAX_PATH]; TrIniPath(ini);
    g_cfg_mlk = on != 0; WritePrivateProfileStringA("Practice", "MoveListKey", g_cfg_mlk ? "1" : "0", ini);
    Log("MOVE LIST: key %s (saved)", g_cfg_mlk ? "on" : "off");
    return g_cfg_mlk;
}
