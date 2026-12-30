// tr_practice_rows.h - 'Train in a boss arena' and 'Train here': on the Training page always, and on the Return object's page. Never hidden (they
// were, inside any arena: a finished Boss Rush leaves the player in one). While a Boss Rush or another boss fight is going they are dimmed and say why.
// Part of training_pages.cpp (needs TrainingExport, SummonWhy, ArenasWhy, InMatch, g_msg); tests/practice_rows_test.cpp runs it with stubs.
#pragma once
#include "../practice_calc.h"
bool IsPracticeRow(int item) { return item == kItTrainHereOpen || item == kItArenas; }
int PracticeBlockNow() { return InMatch() ? PB_MATCH : TrPagesPracticeBlock(); }
const char* PracticeWhy() {  // what to do first; nullptr = go
    const int b = PracticeBlockNow();
    return b == PB_RUSH ? "A Boss Rush is running. Finish it or end the run, then pick this." : b == PB_MATCH ? "A boss fight is running. Finish it or leave it, then pick this." : nullptr;
}
const char* PracticeToolWhy(int item) { return item == kItArenas ? ArenasWhy() : SummonWhy(); }  // what no waiting for a fight's end helps; the arena list still opens (its rows say it one by one)
template <class Add> void PracticeRowsAdd(Add&& add) {
    add(kItArenas);
    if (TrainingExport("Nioh3Training_TrainHere")) add(kItTrainHereOpen);
}
bool PracticeRowText(int item, bool sel, const char* mk, char* buf, size_t n, uint32_t* color) {
    if (!IsPracticeRow(item)) return false;
    const int b = PracticeBlockNow();
    const char* const tool = PracticeToolWhy(item);
    const char* name = item == kItArenas ? "Train in a boss arena" : "Practice Boss Here (1 Boss)";
    if (b) snprintf(buf, n, "%s %s   (after the %s)", mk, name, b == PB_RUSH ? "Boss Rush" : "boss fight");
    else if (tool) snprintf(buf, n, "%s %s   (%s)", mk, name, tool);
    else snprintf(buf, n, "%s %s   >", mk, name);
    *color = b || tool ? cDim : sel ? cWhite : cGreen;
    return true;
}
const char* PracticeFooter(int item) {
    if (!IsPracticeRow(item)) return nullptr;
    if (const char* why = PracticeWhy()) return why;
    return item == kItArenas ? "Travel to a boss arena where the boss stands still until you pick moves in Active bosses. Death retries in place."
                             : "Summons one practice boss right where you stand, standing still for move drills. Death retries in place.";
}
bool PracticeRefused() {  // asked again at the pick itself: a fight can begin while the list is open
    const char* why = PracticeWhy();
    if (why) snprintf(g_msg, sizeof g_msg, "%s", why);
    return why != nullptr;
}
