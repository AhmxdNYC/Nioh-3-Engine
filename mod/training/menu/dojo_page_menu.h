// dojo_page_menu.h - the 'Dojo practice' page of the Training tab: [Dojo] of Nioh3Training.ini (training/dojo). Included by
// training_pages.cpp after tr_sub_pages.h (EnterPage, g_msg, the colours); Training's side: TrPagesDojoGet / TrPagesDojoSet (dojo_game.h).
#pragma once
#include "../dojo/dojo_calc.h"
constexpr int uDojo = 964;  // 963 is Soul Cores' page
constexpr int kItDojoOpen = 0xF2000, kItDojo = 0xF2001;  // kItDojo + DJ_ON .. DJ_NODIE, + DJ_N = refill
bool IsDojoRow(int item) { return item >= kItDojo && item <= kItDojo + DJ_N; }
template <class Add> void DojoAddPage(Add&& add) { for (int i = 0; i <= DJ_N; ++i) add(kItDojo + i); }
const char* DojoHeld() {  // why it does nothing right now although it is ON, or nullptr
    const int p = TrPagesDojoGet(DJ_N);
    return TrPagesDojoGet(DJ_ON) <= 0 ? nullptr : p & DJ_ONLINE ? "off in online play and co-op" : p & DJ_UNSURE ? "off: cannot tell if this is online" : nullptr;
}
// A (0) / Left (-1) / Right (+1). true = one of these rows.
bool DojoChange(int item, int dir) {
    if (item == kItDojoOpen) { if (!dir) EnterPage(uDojo); return true; }
    if (!IsDojoRow(item)) return false;
    const int what = item - kItDojo;
    g_msg[0] = 0;
    if (what != DJ_N) { TrPagesDojoSet(what, DjStep(what, TrPagesDojoGet(what), dir)); return true; }
    if (dir) return true;  // action row: A only
    snprintf(g_msg, sizeof g_msg, TrPagesDojoSet(DJ_N, 1) > 0 ? "Every enemy refilled." : !TrPagesDojoGet(DJ_ON) ? "Turn Dojo practice ON first." : DojoHeld() ? "Dojo practice stays off in online play and co-op." : "Works in a Dojo mission or in Training Practice.");
    return true;
}
bool DojoRowText(int item, bool sel, const char* mk, char* buf, size_t n, uint32_t* color) {
    const bool on = TrPagesDojoGet(DJ_ON) > 0;
    if (item == kItDojoOpen) { snprintf(buf, n, "%s Dojo practice (%s)   A: open", mk, !on ? "OFF" : DojoHeld() ? DojoHeld() : "ON"); *color = sel ? cWhite : on && !DojoHeld() ? cGreen : cGray; return true; }
    if (!IsDojoRow(item)) return false;
    static const char* const label[DJ_N] = {"Dojo practice:", "Enemy health:", "Enemy start health:", "Enemies don't die:"};
    const int what = item - kItDojo, v = TrPagesDojoGet(what);
    if (what == DJ_N) snprintf(buf, n, "%s Refill all enemies now   press A", mk);
    else if (what == DJ_HP || what == DJ_START) snprintf(buf, n, "%s %-22s %4d %%   A / Left / Right", mk, label[what], v);
    else if (what == DJ_ON && DojoHeld()) snprintf(buf, n, "%s %-22s ON (%s)", mk, label[what], DojoHeld());
    else snprintf(buf, n, "%s %-22s %s   A / Left / Right", mk, label[what], v ? "ON" : "OFF");
    *color = sel ? cWhite : what != DJ_ON && !on ? cDim : cGray;
    return true;
}
const char* DojoFooter(int item) {
    if (item == kItDojoOpen) return "Health of every enemy in the game's Dojo missions and in Training Practice.";
    switch (IsDojoRow(item) ? item - kItDojo : -1) {
    case DJ_ON: return "ON: the settings below apply to every enemy, with or without a health bar, in the Dojo missions and in Training Practice. Not online or in co-op. Saved.";
    case DJ_HP: return "How much enemies can take: 200% = your hits cost them half. The damage number on screen stays the game's. Also counts for allies. Saved.";
    case DJ_START: return "Lowers each enemy once: new ones, and those already here when you turn the page ON. A boss's own Health and Ki page wins. Saved.";
    case DJ_NODIE: return "Hits never kill. Enemies refill to their start health when you stop hitting. Off in lessons (Novice Dojos). Poison and burn can still kill. Saved.";
    case DJ_N: return "Fill the health of every living enemy now.";
    default: return nullptr;
    }
}
const char* DojoGroup(int item) { return !IsDojoRow(item) ? nullptr : item == kItDojo ? "Dojo missions and Training Practice" : item == kItDojo + DJ_N ? "Now" : "Every enemy"; }
bool DojoDefaults() {
    bool ok = true;
    for (int i = 0; i < DJ_N; ++i) if (TrPagesDojoSet(i, DjDefault(i)) != DjDefault(i)) ok = false;
    return ok;
}
