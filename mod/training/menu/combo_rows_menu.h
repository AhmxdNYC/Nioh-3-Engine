// combo_rows_menu.h - the combos of ../moves/boss_combos.h on top of a boss's Move chains page, and "Start: <his phase>" on his own page.
// First made by Zack7214 in public v2.0.30. A on a combo: Repeat move on its first piece + Nioh3Training_SetRepeatCombo (moves/move_combo.h), after
// his state for it. Included by training_bosses_menu.h.
#include "../moves/boss_combos.h"
constexpr int kItComboBase = kItSeqBase + N3CAT_CAP;  // + the row of kBossCombos
constexpr int kItMstPhase = -69;                       // his page: his phase change now
static_assert(kItComboBase + BOSS_COMBO_N <= kItBossOpenBase, "combo rows run into the boss rows");
const BossCombo* ComboOf(int item) { return item >= kItComboBase && item < kItComboBase + BOSS_COMBO_N ? &kBossCombos[item - kItComboBase] : nullptr; }
bool ComboShown(const BossCombo& c, uint32_t chr) {
    return c.chr == chr && TrainingExport("Nioh3Training_SetRepeatCombo") && N3MoveFind(chr, c.ids[0]) >= 0 && (g_mstState == MST_ALL || g_mstState == c.state);
}
int ComboCount(uint32_t chr) { int k = 0; for (const BossCombo& c : kBossCombos) k += ComboShown(c, chr); return k; }
bool ComboOn(const BossCombo& c) { return !strcmp(RepeatComboName(c.chr), c.name); }
const N3Move* ComboHeadMove(uint32_t chr) {  // the first piece of the combo he repeats
    for (const BossCombo& c : kBossCombos) if (c.chr == chr && ComboOn(c)) { const int i = N3MoveFind(chr, c.ids[0]); return i < 0 ? nullptr : &kN3Moves[i]; }
    return nullptr;
}
void ComboToggle(int item, int dir) {  // like SeqToggle
    const BossCombo& c = *ComboOf(item);
    if (c.chr != MoveBoss()) { snprintf(g_msg, sizeof g_msg, "The boss changed; reopen its page."); return; }
    const bool on = ComboOn(c);
    if (dir < 0 || (dir == 0 && on)) { if (on) RepeatStop("combo row"); return; }
    if (on) return;
    const int head = N3MoveFind(c.chr, c.ids[0]);
    if (!RepeatArm(head < 0 ? nullptr : &kN3Moves[head], "combo row")) return;
    int k = 0; for (const BossCombo* p = kBossCombos; p != &c; ++p) k += p->chr == c.chr;
    using Fn = int (*)(uint32_t, int);
    const auto f = (Fn)TrainingExport("Nioh3Training_SetRepeatCombo");
    const int r = f ? f(c.chr, k) : 0;
    Log("Training menu: combo '%s' (chr %u, #%d) -> %d", c.name, c.chr, k, r);
    if (r <= 1) {
        RepeatStop("combo refused");
        snprintf(g_msg, sizeof g_msg, r == -2 ? "He attacks by himself in a combo: set Behavior to Fight normally first." : "Could not repeat this combo (see the mod log).");
        return;
    }
    snprintf(g_msg, sizeof g_msg, "Repeating %s, then waiting for Repeat delay.%s A again stops.", c.name, c.state == MST_LOW ? MstMatch(c.chr, MST_LOW) : "");
}
void ComboRow(UiAdd& add, const BossCombo& c, bool sel, const char* mk) {
    const bool on = ComboOn(c);
    add(sel ? cWhite : on ? cYellow : cGray, sel, "%s %s%s   Repeat %s", mk, c.name, c.state == MST_LOW ? "  (fire phase)" : "", on ? "ON" : "OFF");
}
// "Start: Fire phase now": his own phase change, asked for like the state of a picked move
bool PhaseRowShown(uint32_t chr) { return chr && MstPhaseRow(chr); }
void PhaseRowText(uint32_t chr, char* b, size_t n) { const MstRow* r = MstPhaseRow(chr); snprintf(b, n, "Start: %s now", r && r->phase == MST_PHASE_FREE && r->name[0] ? r->name : "his next phase"); }
const char* PhaseRowHelp(uint32_t chr) {
    const MstRow* r = MstPhaseRow(chr);
    return r && r->phase == MST_PHASE_FREE ? "He changes phase now with his own move. His health stays as it is." : "His health goes to a third and he changes phase now with his own move.";
}
bool PhaseStart(uint32_t chr) {  // true = close the menu
    const int act = TrPagesMoveMatch(chr, MST_LOW);
    Log("Training menu: start the phase change of boss %u -> %d", chr, act);
    if (act & MST_DO_PHASE) { ToastF(cGreen, 2000, "He changes phase now."); return true; }
    snprintf(g_msg, sizeof g_msg, "He is already in that phase, or not here.");
    return false;
}
