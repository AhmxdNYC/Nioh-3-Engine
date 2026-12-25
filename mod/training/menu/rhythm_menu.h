// rhythm_menu.h - Boss Practice's rows "Boss rhythm (Beta)" and its difficulty, and what sends them: the practice boss then fights as in Boss Rush's One boss
// (common/boss_rhythm.h -> the Combat tool's mods_set, once a second; the tool lets go by itself when nobody does). Training's side: ../practice_rhythm.h.
// Included by training_pages.cpp. Test: Nioh3Training/tests/practice_rhythm_test.cpp.
#pragma once
#include "../../common/boss_rhythm.h"
#include "../practice_rhythm_calc.h"
constexpr int kItRhythm = 0xF4300, kItRhythmDiff = 0xF4301;
bool g_rhySent = false, g_rhyHeld = false;  // the Combat tool has our boss; another mode's fight holds it
bool RhythmOn() { return TrPagesRhythmCfg(0, -1) > 0; }
int RhythmTier() { return brush::OneTierClamp(TrPagesRhythmCfg(1, -1)); }
// ~30 times a second, also with the menu closed
void RhythmTick(uint64_t now) {
    static uint64_t looked = 0, sentAt = 0;
    static uint32_t seed = 0;
    static int sentTier = 0;
    if (now - looked < 100) return;
    looked = now;
    const int tier = RhythmTier();
    if (!RhythmOn() || !rhythm::Has(true, tier) || TrPagesRhythmState() != PRH_FIGHT) {
        if (g_rhySent) { TrPagesRhythmSend(nullptr); Log("BOSS RHYTHM: off, the boss is his own again"); }
        g_rhySent = g_rhyHeld = false;
        return;
    }
    if ((g_rhySent || g_rhyHeld) && tier == sentTier && now - sentAt < 1000) return;
    if (!g_rhySent && !g_rhyHeld) seed = (seed ? seed : (uint32_t)now | 1u) * 1664525u + 1013904223u;  // another rhythm for each fight
    const N3RushCfg c = rhythm::CfgOf(tier, true, seed);
    const bool ok = TrPagesRhythmSend(&c) != 0;
    if (ok != g_rhySent || tier != sentTier) Log("BOSS RHYTHM: %s (%s)", ok ? "the practice boss has it" : "another fight holds the Combat tool", brush::DiffName(tier));
    g_rhySent = ok; g_rhyHeld = !ok; sentTier = tier; sentAt = now;
}
template <class Add> void RhythmAddRows(Add&& add) { add(kItRhythm); add(kItRhythmDiff); }
bool IsRhythmRow(int item) { return item == kItRhythm || item == kItRhythmDiff; }
// A (0) / Left (-1) / Right (+1). true = one of these rows
bool RhythmChange(int item, int dir) {
    if (!IsRhythmRow(item)) return false;
    g_msg[0] = 0;
    if (item == kItRhythm) TrPagesRhythmCfg(0, dir ? dir > 0 : !RhythmOn());
    else if (!RhythmOn()) snprintf(g_msg, sizeof g_msg, "Turn %s on first.", rhythm::kName);
    else TrPagesRhythmCfg(1, brush::OneTierNext(RhythmTier(), dir));
    return true;
}
const char* RhythmWaits() {  // why it is on and does nothing now
    if (!rhythm::Has(true, RhythmTier())) return "Default: the game's own fight";
    switch (TrPagesRhythmState()) {
    case PRH_FIGHT: return g_rhyHeld ? "another mode is running" : nullptr;
    case PRH_NO_BOSS: return "waits for a boss";
    case PRH_IDLE: return "waits: a boss stands still";
    case PRH_REPEAT: return "waits: a boss repeats a move";
    case PRH_OTHER: return "another mode is running";
    case PRH_ONLINE: return "off in online play and co-op";
    case PRH_NO_TOOL: return "needs the Combat tool";
    default: return "Training is off";
    }
}
bool RhythmRowText(int item, bool sel, const char* mk, char* buf, size_t n, uint32_t* color) {
    if (!IsRhythmRow(item)) return false;
    const bool on = RhythmOn();
    if (item == kItRhythm) {
        const char* w = on ? RhythmWaits() : nullptr;
        snprintf(buf, n, "%s %s: %s%s%s%s", mk, rhythm::kName, on ? "ON" : "OFF", w ? "   (" : "", w ? w : "", w ? ")" : "");
        *color = sel ? cWhite : on && !w ? cGreen : cGray;
    } else {
        snprintf(buf, n, "%s %s: < %s >", mk, "Rhythm difficulty", brush::DiffName(RhythmTier()));
        *color = !on ? cDim : sel ? cWhite : cGray;
    }
    return true;
}
const char* RhythmHelp(int item) {
    if (item == kItRhythm) return N3_RHYTHM_BETA "The practice boss fights with Boss Rush's rhythm, openings, cancels, damage and speed. Only while he fights back: it waits while a boss stands still or repeats a move.";
    return item == kItRhythmDiff ? "Default = the game's own fight. Veteran, Demon, Nightmare: the same boss as in Boss Rush's One boss, each one faster, harder hitting and with more cancels." : nullptr;
}
bool RhythmDefaults() { return TrPagesRhythmCfg(0, 0) == 0 && TrPagesRhythmCfg(1, brush::kDiffVeteran) == brush::kDiffVeteran; }
