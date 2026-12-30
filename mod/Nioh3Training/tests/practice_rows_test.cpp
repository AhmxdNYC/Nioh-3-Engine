// practice_rows_test.cpp - 'Train in a boss arena' / 'Train here' (training/menu/tr_practice_rows.h with training/practice_state.h, both REAL) in every
// state a player can be in: always listed, dimmed with the reason only while a Boss Rush or boss fight is going.
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
static int g_n, g_bad;
#define CHECK(c) do { ++g_n; if (!(c)) { ++g_bad; printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)

// ---- Training's state, the fields the header reads ----
#include "../../training/rush_flow_calc.h"
static struct Tr { int active, practice, lost; uint32_t tWin, tRespawn; } g_tr;
static struct Rf { int session, sessionNext; RushDefeat defeat; uint32_t clearAt, endAt; } g_rf;
static struct { int active; } g_sp;
static struct { int active, spawned; } g_ar;
static bool g_slot, g_native, g_match, g_noHere;
static int AnySlotAlive() { return g_slot; }
static int NativeSlotsActive() { return g_native; }
#include "../../training/practice_state.h"

namespace {
constexpr uint32_t cWhite = 1, cDim = 3, cGreen = 4;
constexpr int kItTrainHereOpen = -46, kItArenas = -47;
char g_msg[160];
const char *g_summonWhy, *g_arenasWhy;
const char* SummonWhy() { return g_summonWhy; }
const char* ArenasWhy() { return g_arenasWhy; }
bool InMatch() { return g_match; }
void* TrainingExport(const char*) { return g_noHere ? nullptr : (void*)&g_noHere; }
#include "../../training/menu/tr_practice_rows.h"
std::vector<int> Rows() { std::vector<int> v; PracticeRowsAdd([&](int i) { v.push_back(i); }); return v; }
std::string Text(int item, uint32_t* c) { char b[112] = ""; return PracticeRowText(item, false, " ", b, sizeof b, c) ? b : "?"; }
void World() { g_tr = {}; g_rf = {}; g_sp = {}; g_ar = {}; g_slot = g_native = g_match = false; g_msg[0] = 0; }
void Free(int line) {  // both listed, arena first, lit, and a pick goes through
    ++g_n; uint32_t a = 0, h = 0; g_msg[0] = 0;
    const bool ok = Rows() == std::vector<int>{kItArenas, kItTrainHereOpen} && Text(kItArenas, &a) == "  Train in a boss arena   >" && Text(kItTrainHereOpen, &h) == "  Practice Boss Here (1 Boss)   >" &&
                    a == cGreen && h == cGreen && !PracticeRefused() && !g_msg[0] && strstr(PracticeFooter(kItArenas), "stands still");
    if (!ok) { ++g_bad; printf("FAIL line %d: not free\n", line); }
}
void Blocked(int line, const char* tail, const char* why) {  // still listed, dimmed, says why; the pick is refused with the same words
    ++g_n; uint32_t a = 0, h = 0; g_msg[0] = 0;
    const bool ok = Rows() == std::vector<int>{kItArenas, kItTrainHereOpen} && Text(kItArenas, &a) == std::string("  Train in a boss arena") + tail && Text(kItTrainHereOpen, &h) == std::string("  Practice Boss Here (1 Boss)") + tail &&
                    a == cDim && h == cDim && PracticeRefused() && strstr(g_msg, why) && strstr(PracticeFooter(kItTrainHereOpen), why);
    if (!ok) { ++g_bad; printf("FAIL line %d: not blocked (%s)\n", line, g_msg); }
}
#define FREE() Free(__LINE__)
#define RUSH() Blocked(__LINE__, "   (after the Boss Rush)", "end the run")
#define FIGHT() Blocked(__LINE__, "   (after the boss fight)", "leave it")
}  // namespace

int main() {
    World(); FREE();                                                                    // the open world
    World(); g_slot = true; FREE();                                                     // a boss summoned there
    World(); g_tr.active = g_tr.practice = 1; g_slot = true; FREE();                    // the own practice session: swap to another boss
    World(); g_tr.active = g_tr.practice = 1; g_tr.tRespawn = 5; FREE();                // ... between two rounds
    World(); g_tr.active = 1; g_tr.lost = 1; FREE();                                    // 2026-12-23 01:17: died in a Boss Rush, still in its arena
    World(); g_tr.active = 1; FREE();                                                   // a cleared Boss Rush (RushClearTick: tWin 0, no boss)
    World(); g_tr.active = 1; g_tr.tWin = 9; g_slot = true; FREE();                     // won, the body still lies there
    World(); g_tr.active = 1; g_tr.lost = 1; g_slot = true; FREE();                     // lost, then an enemy added by hand
    World(); g_tr.active = 1; g_rf.session = 1; g_slot = true; RUSH();                  // a rush fight
    World(); g_tr.active = 1; g_rf.session = 1; g_tr.tWin = 9; RUSH();                  // its boss is dead, the next one is on its way
    World(); g_rf.sessionNext = 1; RUSH();                                              // the trip to the next fight
    World(); g_tr.active = 1; g_rf.session = 1; g_rf.defeat.phase = RD_NONE + 1; RUSH();  // the defeat is shown
    World(); g_tr.active = 1; g_rf.clearAt = 77; RUSH();                                // the clear card
    World(); g_rf.endAt = 77; RUSH();
    World(); g_tr.active = 1; g_slot = true; FIGHT();                                   // a boss match fight Training holds
    World(); g_tr.active = 1; g_ar.active = 1; FIGHT(); g_ar.spawned = 1; FREE();       // ... its boss is loading / was there and is gone
    World(); g_tr.active = 1; g_sp.active = 1; FIGHT();
    World(); g_native = true; FIGHT();                                                  // a mission's own boss
    World(); g_match = true; FIGHT();                                                   // session.match_held, whoever runs it
    g_match = false; FREE();
    World(); g_noHere = true; CHECK(Rows() == std::vector<int>{kItArenas}); g_noHere = false;
    {   // what the game version or a tool does not give is said in the row; a running fight goes first
        World(); uint32_t a = 0, h = 0; g_summonWhy = "not on this game version"; g_arenasWhy = "still loading";
        CHECK(Text(kItTrainHereOpen, &h) == "  Practice Boss Here (1 Boss)   (not on this game version)" && Text(kItArenas, &a) == "  Train in a boss arena   (still loading)" && a == cDim && h == cDim);
        g_match = true; CHECK(Text(kItTrainHereOpen, &h) == "  Practice Boss Here (1 Boss)   (after the boss fight)"); g_match = false; g_summonWhy = g_arenasWhy = nullptr; FREE(); }
    { uint32_t c = 0; CHECK(Text(7, &c) == "?" && !PracticeFooter(7)); char b[112]; CHECK(PracticeRowText(kItArenas, true, ">", b, sizeof b, &c) && c == cWhite); }
    for (int i : {kItArenas, kItTrainHereOpen}) CHECK(strlen(PracticeFooter(i)) < 160);
    printf("practice_rows_test: %d checks, %d failed\n", g_n, g_bad);
    return g_bad != 0;
}
