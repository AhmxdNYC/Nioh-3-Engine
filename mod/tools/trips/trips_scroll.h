// trips_scroll.h - the loading screen of a Picture Scroll trip (the service's scroll_cover, Boss Matches). Training attached: its entry
// cover (damage guard, the scroll closes a finished native entry). Without it the tool's own: the same screen and title, the pad hidden
// from the game and the load's "press a button" tip answered while it is up. Part of trips.c, after trips_return.h. Game thread.
#pragma once
#include "../../shared/abi/menustate_abi.h"
#include "trips_scroll_calc.h"
static TsState g_ts; static char g_ts_name[96];
static int TsHeld(void) { return g_ts.active; }
static int TsTitle(char* t, int tn, char* st, int sn) {
    if (!g_ts.active) return 0;
    if (t && tn > 0) snprintf(t, (size_t)tn, "Loading Picture Scroll");
    if (st && sn > 0) snprintf(st, (size_t)sn, "%s", g_ts_name);
    return 1;
}
static void TsPad(int on) { const N3MenuStateApi* m = (const N3MenuStateApi*)N3ToolGet(N3_MENUSTATE_SVC, 1, NULL); if (m && m->mask_buttons) m->mask_buttons(on ? 0xFFFF : 0, on ? 300 : 0); }
static void TsTip(int on) { const N3OverlayApi* o = (const N3OverlayApi*)N3ToolGet(N3_OVERLAY_SVC, 1, NULL); if (o && o->entry_tip) o->entry_tip(on); }
static void TsEnd(const char* why) {
    if (!g_ts.active) return;
    g_ts.active = 0;  // first: EntryLs(0) is refused while a cover is held
    TsTip(0); EntryLs(0, why); TsPad(0);
    Log("SCROLL cover end: %s (+%lu ms)", why, (unsigned long)(GetTickCount() - g_ts.t0));
}
static int TsTick(void) {  // 1 = up (the entry loading screen's own rules wait)
    if (!g_ts.active) return 0;
    uint64_t hp = 0, mx = 0; const uint8_t* gs = GameState();
    if (gs && !gs[2]) ActorHp(PlayerChar(), &hp, &mx);
    const int r = TsStep(&g_ts, GetTickCount(), ReturnActive() != 0, hp);
    if (r != TS_KEEP) { TsEnd(r == TS_RETURN ? "return home" : r == TS_HIT ? "the player was hit" : "90 s limit"); return 0; }
    TsPad(1);
    return 1;
}
static int TpScrollCover(const char* name, int on) {
    if (TH(ScrollCover)) return g_th.ScrollCover(name, on);
    if (!on) { TsEnd("scroll trip ready"); return 1; }
    TsEnd("a new scroll trip");
    TpCoverEnsure(1);
    if (!g_cfg_entry_ls || !p_osdLoad || ReturnActive()) return 0;  // screen off, no overlay service, or Return owns it: the game's own loading screen
    snprintf(g_ts_name, sizeof g_ts_name, "%s", name ? name : "");
    TsBegin(&g_ts, GetTickCount());
    EntryLsBegin(0);
    if (!g_el.on) { g_ts.active = 0; return 0; }
    TsPad(1); TsTip(1);
    Log("SCROLL cover begin: %s (the tool's own: Training is off)", g_ts_name);
    return 1;
}
