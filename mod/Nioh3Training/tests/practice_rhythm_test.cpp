// practice_rhythm_test.cpp - "Boss rhythm (Beta)" of Boss Practice: the REAL state read (training/practice_rhythm.h), rows and clock (training/menu/rhythm_menu.h)
// on stubs of Training's state and a stand-in Combat tool.
#include <windows.h>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include "../../common/boss_rhythm.h"
static int g_n, g_bad;
#define CHECK(c) do { ++g_n; if (!(c)) { ++g_bad; printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)

// ---- Training's state ----
#define N3T_SLOTS 8
static struct { int active, practice; } g_tr;
static struct { int session; } g_rf;
static uint32_t g_slot_native[N3T_SLOTS], g_slot_chr[N3T_SLOTS];
static int g_alive[N3T_SLOTS], g_stance[N3T_SLOTS], g_repeat[N3T_SLOTS], g_mod = 1, g_online, g_match, g_run, g_refuse, g_sets, g_offs;
static N3RushCfg g_got;
static int ModsSet(const char* who, const N3RushCfg* c) {
    CHECK(!strcmp(who, "Training"));
    if (!c) { ++g_offs; return 0; }
    if (g_refuse) return 0;
    ++g_sets; g_got = *c; return 1;
}
static N3CombatApi g_api; static bool g_tool = true;
static const N3CombatApi* Tcb() { g_api.mods_set = ModsSet; return g_tool ? &g_api : nullptr; }
static int TrModOn() { return g_mod; }
static int N3OnlineRead() { return g_online; }
static int TrMatchHeld() { return g_match; }
static int BrsRun() { return g_run; }
static int SlotAlive(int s) { return g_alive[s]; }
static uint32_t MvRepeatId(uint32_t chr) { return (uint32_t)g_repeat[chr - 1]; }
static int Nioh3Training_GetSlotStance(int s) { return g_stance[s]; }
static char g_ini[MAX_PATH];
static void TrIniPath(char* p) { strcpy(p, g_ini); }
static void Log(const char*, ...) {}
#include "../../training/practice_rhythm.h"
static constexpr uint32_t cWhite = 1, cGray = 2, cDim = 3, cGreen = 4;
static char g_msg[160];
#include "../../training/menu/rhythm_menu.h"

static uint64_t g_now = 100000;
static void Run(int ms) { for (int i = 0; i < ms; i += 33) RhythmTick(g_now += 33); }
static std::string Text(int item, uint32_t* c = nullptr) { char b[160] = ""; uint32_t k = 0; CHECK(RhythmRowText(item, false, ">", b, sizeof b, &k)); if (c) *c = k; return b; }
static void Fight() { g_tr = {1, 1}; g_rf = {}; g_online = g_match = g_run = 0; g_mod = 1; for (int s = 0; s < N3T_SLOTS; ++s) { g_alive[s] = s == 0; g_stance[s] = g_repeat[s] = 0; g_slot_native[s] = 0; g_slot_chr[s] = s + 1; } }
template <class F> static void Stops(int line, const char* why, F f) {  // it plays, then f: the boss is stock again within a moment, and the row says why
    Fight(); Run(300);
    const int off = g_offs; const bool on = g_rhySent;
    f(); Run(200);
    const int sets = g_sets; Run(2500);
    ++g_n; if (!on || g_offs != off + 1 || g_sets != sets || g_rhySent || Text(kItRhythm).find(why) == std::string::npos) { ++g_bad; printf("FAIL line %d: %s\n", line, Text(kItRhythm).c_str()); }
}
#define STOPS(why, ...) Stops(__LINE__, why, [] { __VA_ARGS__; })

int main() {
    GetTempPathA(MAX_PATH, g_ini); strcat(g_ini, "practice_rhythm_test.ini"); DeleteFileA(g_ini);
    uint32_t c;
    // as shipped: off, its difficulty grey, nothing is sent
    Fight(); Run(3000);
    CHECK(!g_sets && !g_offs && Text(kItRhythm) == "> Boss rhythm (Beta): OFF" && Text(kItRhythmDiff, &c) == "> Rhythm difficulty: < Veteran >" && c == cDim);
    CHECK(RhythmChange(kItRhythmDiff, 1) && RhythmTier() == brush::kDiffVeteran && strstr(g_msg, "Turn Boss rhythm (Beta) on first"));
    CHECK(!strncmp(RhythmHelp(kItRhythm), "Beta: still being tuned.", 24) && !RhythmChange(1, 0) && !RhythmHelp(1));
    // on: exactly One boss's boss, again every second
    CHECK(RhythmChange(kItRhythm, 0) && GetPrivateProfileIntA("Practice", "BossRhythm", 0, g_ini) == 1);
    Run(5000);
    CHECK(g_sets >= 5 && g_sets <= 6 && !g_offs && Text(kItRhythm, &c) == "> Boss rhythm (Beta): ON" && c == cGreen);
    for (int t = brush::kDiffVeteran; t <= brush::kDiffNightmare; ++t) {
        const N3RushCfg one = brush::BuildRushCfgMode(brush::DiffMods(t), 0, g_got.seed, brush::kModeMixed);  // as bossrush/one_boss.h OneModsSend
        CHECK(RhythmTier() == t && !memcmp(&one, &g_got, sizeof one));
        const uint32_t seed = g_got.seed;
        if (t < brush::kDiffNightmare) { RhythmChange(kItRhythmDiff, 1); Run(150); CHECK(g_got.seed == seed); }  // the same fight goes on, at once with the new one
    }
    RhythmChange(kItRhythmDiff, 1); Run(150); CHECK(RhythmTier() == brush::kDiffDefault && g_offs == 1 && Text(kItRhythm).find("the game's own fight") != std::string::npos);
    RhythmChange(kItRhythmDiff, 1);
    // it goes when he does not fight back, and with every way out of practice
    STOPS("stands still", g_stance[0] = 2);
    STOPS("stands still", g_stance[0] = 1);
    STOPS("repeats a move", g_repeat[0] = 77);
    STOPS("repeats a move", g_repeat[0] = 77; g_stance[0] = 3);
    STOPS("stands still", g_alive[1] = 1; g_stance[1] = 2);   // one of two waits
    STOPS("waits for a boss", g_alive[0] = 0);
    STOPS("another mode", g_tr = {1, 0});                      // a boss match in Training's session
    STOPS("another mode", g_rf.session = 1);
    STOPS("another mode", g_match = 1);
    STOPS("another mode", g_run = 1);
    STOPS("another mode", g_tr = {0, 0}; g_slot_native[0] = 1);  // the game's own boss fight
    STOPS("online", g_online = 1);
    STOPS("online", g_online = -1);
    STOPS("Training is off", g_mod = 0);
    STOPS("OFF", RhythmChange(kItRhythm, -1)); RhythmChange(kItRhythm, 1);
    // a boss put into the world without a session counts, and each fight has its own seed
    Fight(); g_tr = {0, 0}; Run(300); CHECK(g_rhySent);
    const uint32_t seed = g_got.seed; g_alive[0] = 0; Run(300); g_alive[0] = 1; Run(300); CHECK(g_rhySent && g_got.seed != seed);
    // another mode still holds the tool: ours waits and asks once a second; no tool: says so
    g_alive[0] = 0; Run(300); g_refuse = 1; g_alive[0] = 1; const int sets = g_sets; Run(2500);
    CHECK(!g_rhySent && g_sets == sets && Text(kItRhythm).find("another mode") != std::string::npos);
    g_refuse = 0; Run(1100); CHECK(g_rhySent);
    g_tool = false; Run(200); CHECK(!g_rhySent && Text(kItRhythm).find("needs the Combat tool") != std::string::npos); g_tool = true;
    CHECK(RhythmDefaults() && !RhythmOn() && RhythmTier() == brush::kDiffVeteran);
    DeleteFileA(g_ini);
    printf("practice_rhythm_test: %d checks, %d failed\n", g_n, g_bad);
    return g_bad != 0;
}
