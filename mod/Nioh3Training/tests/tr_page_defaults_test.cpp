// tr_page_defaults_test.cpp - "Reset this page" / "Reset this mod" of Training's own pages (training/menu/tr_page_defaults.h), offline. The real
// header runs against stub exports that record every call: which pages have the row, what each page counts and resets (and nothing else),
// and that a failed or missing control reports failure. Formerly part of Boss Rematch's tests/page_defaults_offline.py (F-tr).
// Build: py -m ziglang c++ -target x86_64-windows-gnu -std=c++17 tests/tr_page_defaults_test.cpp -o build/tr_page_defaults_test.exe
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <initializer_list>
#include <tuple>
#include <vector>
#include "../../n3engine/src/core_api.h"
#include "../../practice/practice_stats.h"
#include "../../boss_vitals/boss_vitals.h"
#include "../../training/dojo/dojo_calc.h"
#include "../../common/fight_options.h"
#include "../../common/bossrush_difficulty_calc.h"

namespace pk { struct Quiet { Quiet() {} }; }
namespace fixture {
constexpr int uPlayer = 909, uBossVitals = 930, uBoss = 940, uMoveCat = 915, uPlayerStats = 961, uBossKi = 962, uPracticeHub = 906,
              uTools = 905, uTrainHere = 907, uTraining = 903, uSummon = 904, uFight = fightopt::kPage;
int g_page;
char g_msg[256];
int g_bvSlot = 2, g_bossSlot = 3, g_moveCat = 1, g_stSec = 7;
std::vector<std::tuple<int, int, int, int>> calls;
bool available = true, failStat = false;
bool matchHeld = false;  // session.match_held is fresh (training_pages.cpp InMatch)
int sessionMode = 2;
uint32_t activeChr = 123;
int stats[PS_N], vitals[4];

bool PstAvailable() { return available; }
int PstGet(int id) { return stats[id]; }
int PstSet(int id, int v) { calls.emplace_back(1, id, v, 1); if (!failStat) stats[id] = v; return failStat ? -1 : v; }
bool BvAvailable() { return available; }
struct BvView { int live = 1; int cfg[4]; };
BvView BvRead(int) { BvView v; for (int i = 0; i < 4; ++i) v.cfg[i] = vitals[i]; return v; }
int BvSet(int slot, int id, int v) { calls.emplace_back(2, slot, id, v); vitals[id] = v; return v; }
uint32_t SlotChr(int) { return activeChr; }
uint32_t MoveBoss() { return activeChr; }
int SpawnedCount() { return activeChr ? 1 : 0; }
bool InMatch() { return matchHeld; }
int cantDie, bif, kpt, last, stance, aggro, gap, timerLeft, movesKey;  // what is set now
int CantDieGet() { return cantDie; }
int BifGet() { return bif; }
int KptGet() { return kpt; }
int RepeatLastGet(uint32_t) { return last; }
int SlotStance(int) { return stance; }
bool StanceIdle(int st) { return st >= 1; }
int BossAggroGet() { return aggro; }
int BossGapGet() { return gap; }
int StanceTimerLeft(int*) { return timerLeft; }
int PfzCall(int v) { calls.emplace_back(13, v, 0, 0); return v; }
int timerSet(int ms, int idle) { calls.emplace_back(14, ms, idle, 0); return 0; }
int playerSet(int v, int persist) { cantDie = v; calls.emplace_back(3, v, persist, 0); return v; }
int bifSet(int v) { bif = v; calls.emplace_back(16, v, 0, 0); return v; }
int kptSet(int v) { kpt = v; calls.emplace_back(17, v, 0, 0); return v; }
int lastSet(uint32_t chr, int v) { calls.emplace_back(7, (int)chr, v, 0); return -1; }
int stanceSet(int slot, int idle) { calls.emplace_back(8, slot, idle, 0); return 1; }
int aggroSet(int slot, int on) { calls.emplace_back(9, slot, on, 0); return on; }
int gapSet(uint32_t chr, int ms, int p) { calls.emplace_back(10, (int)chr, ms, p); return ms; }
int allowSet(uint32_t chr, uint32_t id, int on, int p) { calls.emplace_back(11, (int)chr, (int)id, on); return p == 1 ? 1 : 0; }
int repeatSet(uint32_t chr, uint32_t id, int on) { calls.emplace_back(12, (int)chr, (int)id, on); return 1; }
int sessionModeGet() { return sessionMode; }
// the shared page Fight options: a stand-in Bosses tool that carries everything
int RuleSet(int r, int v, int) { calls.emplace_back(20, r, v, 0); return failStat ? -1 : v; }
int ruleNow = 777;
fightopt::Set FoSet() {
    static N3BossesApi t{};
    t.hdr.size = sizeof t; t.rule_set = RuleSet; t.rule = [](int) { return ruleNow; }; t.rules_ready = [] { return ~(uint64_t)0; }; t.rules_fix = [](const char*, int) {};
    return {available ? &t : nullptr, -1, nullptr, false, true};
}
void* TrainingExport(const char* s) {
    if (!available) return nullptr;
#define EXP(n, f) if (!strcmp(s, "Nioh3Training_" n)) return reinterpret_cast<void*>(&f)
    EXP("SetPlayerCantDie", playerSet); EXP("BifSet", bifSet); EXP("KptSet", kptSet);
    EXP("SetRepeatLast", lastSet); EXP("SetSlotStance", stanceSet); EXP("SetSlotAggro", aggroSet); EXP("SetRepeatGapChr", gapSet);
    EXP("PracticeFreeze", PfzCall); EXP("StanceTimer", timerSet); EXP("SessionMode", sessionModeGet);
    EXP("SetMoveAllowed", allowSet); EXP("SetMoveRepeat", repeatSet);
#undef EXP
    return nullptr;
}
struct N3Move { uint32_t chr, id; int cat, allowed; bool repeat, sequence; };
N3Move kN3Moves[] = {{123, 10, 1, 0, true, false}, {123, 11, 2, 0, true, false}, {999, 12, 1, 0, true, false},
                     {123, 0, 1, 0, true, false}, {123, 13, 1, 1, false, true}};
constexpr int N3_MOVE_COUNT = 5, kMcSeq = 99;
bool N3MoveProtected(uint32_t id) { return id == 0; }
int N3MoveCat(const N3Move* m) { return m->cat; }
bool MoveRepeating(const N3Move& m) { return m.repeat; }
int MoveAllowed(const N3Move& m) { return m.allowed; }
bool RepeatIsOne(uint32_t) { return true; }
bool SeqHead(uint32_t chr, uint32_t id) { for (auto& m : kN3Moves) if (m.chr == chr && m.id == id) return m.sequence; return false; }
// Dojo practice page (training/menu/dojo_page_menu.h), the real rows on a stub of its two calls
constexpr uint32_t cWhite = 1, cGray = 2, cDim = 3, cGreen = 4;
int dojo[DJ_N + 1], dojoRefills, opened;
int TrPagesMovesKey(int v) { if (v >= 0) { calls.emplace_back(40, v, 0, 0); movesKey = v; } return movesKey; }
int TrPagesDojoGet(int what) { return dojo[what]; }
int TrPagesDojoSet(int what, int v) { calls.emplace_back(30, what, v, 0); if (what == DJ_N) return dojo[DJ_N] ? ++dojoRefills : 0; return dojo[what] = failStat ? -1 : DjClamp(what, v); }
void EnterPage(int p) { opened = p; }
#include "../../training/menu/dojo_page_menu.h"
int rhythmCfg[2];
int TrPagesRhythmCfg(int what, int v) { if (v >= 0) { calls.emplace_back(50, what, v, 0); rhythmCfg[what] = v; } return rhythmCfg[what]; }
#include "../../training/menu/tr_page_defaults.h"
}  // namespace fixture

using namespace fixture;
static int checks = 0, fails = 0;
static void check(bool b, int line) { ++checks; if (!b) { printf("FAIL line %d\n", line); ++fails; } }
#define CHECK(c) check((c), __LINE__)
static bool has(int a, int b, int c, int d) { for (auto& v : calls) if (v == std::make_tuple(a, b, c, d)) return true; return false; }
static void reset(int page) {
    g_page = page; calls.clear(); available = true; failStat = false; activeChr = 123; matchHeld = false; sessionMode = 2; g_stSec = 7;
    cantDie = bif = kpt = last = stance = aggro = gap = timerLeft = movesKey = 1; stance = 0; rhythmCfg[0] = 1; rhythmCfg[1] = 3;
    for (auto& v : stats) v = 777;
    for (auto& v : vitals) v = 777;
}
static int differ() { return ResetDiffer(g_page); }
static bool did(int n) { const int k = differ(); if (k != n) printf("page %d: %d differ\n", g_page, k); return k == n && !ResetSet(g_page); }  // n differed, all could be set

int main() {
    for (int page : {uPracticeHub, uDojo, uFight, uPlayer, uBossVitals, uBoss, uMoveCat, uPlayerStats, uBossKi, uTools}) { reset(page); CHECK(differ() > 0); }
    for (int page : {uTrainHere, uTraining, uSummon}) { reset(page); CHECK(differ() == -1 && !ResetSet(page) && calls.empty()); }
    // Player: flattened page includes health, Player stats, and Player trainers
    reset(uPlayer); CHECK(did(11));
    CHECK(has(3, 0, 1, 0) && has(16, 0, 0, 0) && has(17, 0, 0, 0) && calls.size() == 11 && stats[PS_PLAYER_INF_KI] == PstDefault(PS_PLAYER_INF_KI));
    reset(uPlayer); cantDie = 0; bif = -1; kpt = 0; for (int id : {PS_PLAYER_INF_KI, PS_PLAYER_INF_NIN, PS_PLAYER_INF_SOUL, PS_AP_FULL, PS_AP_HOLD, PS_DMG_DEALT, PS_KI_DEALT, PS_PLAYER_SPEED}) stats[id] = PstDefault(id); CHECK(did(0) && calls.empty());  // nothing to do; a trainer this Training does not have is left out
    // Player stats
    reset(uPlayerStats); CHECK(did(8) && !has(3, 0, 1, 0) && differ() == 0);
    for (int id : {PS_PLAYER_INF_KI, PS_PLAYER_INF_NIN, PS_PLAYER_INF_SOUL, PS_AP_FULL, PS_AP_HOLD, PS_DMG_DEALT, PS_KI_DEALT, PS_PLAYER_SPEED}) CHECK(stats[id] == PstDefault(id));
    CHECK(stats[PS_DMG_TAKEN] == 777 && stats[PS_FRAME_METER] == 777);
    // Boss Ki
    reset(uBossKi); CHECK(did(6) && vitals[0] == 777);
    CHECK(stats[PS_HOLD_KI_BREAK] == PstDefault(PS_HOLD_KI_BREAK) && stats[PS_BOSS_KI_DRAIN] == PstDefault(PS_BOSS_KI_DRAIN) && stats[PS_BOSS_SPEED] == 777);
    CHECK(stats[PS_PLAYER_INF_KI] == 777);
    reset(uPlayerStats); failStat = true; CHECK(ResetSet(uPlayerStats) == 8);
    reset(uBossKi); failStat = true; CHECK(ResetSet(uBossKi) == 6);
    // Active bosses: the seconds, the timer, the move list's key
    reset(uTools); CHECK(did(3) && g_stSec == 3 && calls.size() == 2 && has(14, 0, 0, 0) && has(40, 0, 0, 0));
    // Boss Practice: the rhythm's two settings; the freeze, Step frame and Reset fight are no settings
    reset(uPracticeHub); CHECK(did(2) && calls.size() == 2 && has(50, 0, 0, 0) && has(50, 1, 1, 0) && differ() == 0);
    // Boss X health and Ki
    reset(uBossVitals); CHECK(did(4) && vitals[0] == 1 && vitals[1] == 1 && vitals[2] == 100 && vitals[3] == 100);
    CHECK(stats[PS_DMG_TAKEN] == 777 && calls.size() == 4 && has(2, g_bvSlot, BV_INF_HP, 1));
    reset(uBossVitals); sessionMode = 0; CHECK(did(4) && vitals[0] == 1 && vitals[1] == 0);  // added without a session: its own Ki
    reset(uBossVitals); sessionMode = 1; CHECK(did(4) && vitals[0] == 0 && vitals[1] == 0);  // the boss of a match
    reset(uBossVitals); matchHeld = true; CHECK(did(4) && vitals[0] == 0 && vitals[1] == 0);
    // Boss X: a Training boss waits again (stance 1), a Boss Match boss fights (stance 0); repeat off, aggro off, gap 1 s
    reset(uBoss); CHECK(did(4));
    CHECK(has(7, 123, 0, 0) && has(8, 3, 1, 0) && has(9, 3, 0, 0) && has(10, 123, 2000, 1) && calls.size() == 4);
    reset(uBoss); sessionMode = 1; CHECK(did(3)); reset(uBoss); sessionMode = 1; stance = 3; CHECK(did(4) && has(8, 3, 0, 0));
    // the boss of a match that runs as its own mission fights, whoever started it
    reset(uBoss); matchHeld = true; stance = 2; CHECK(did(4) && has(8, 3, 0, 0));
    reset(uBoss); activeChr = 0; CHECK(differ() == -1 && !ResetSet(uBoss) && calls.empty());
    // one move group: repeats off, blocked moves allowed again; the protected idle move and other bosses untouched
    reset(uMoveCat); g_moveCat = 1; CHECK(did(2) && calls.size() == 2 && has(11, 123, 10, 1) && has(12, 123, 10, 0));
    reset(uMoveCat); g_moveCat = kMcSeq; kN3Moves[4].repeat = true; CHECK(did(1) && calls.size() == 1 && has(12, 123, 13, 0));
    // Fight options: every rule of the page, through the Bosses tool
    reset(uFight); CHECK(did(fightopt::kRowN) && calls.size() == (size_t)fightopt::kRowN && has(20, N3_BR_LOOT, 0, 0) && has(20, N3_BR_FINAL_BLOW, 1, 0) && has(20, N3_BR_FINAL_BLOW_MS, 6000, 0) && has(20, N3_BR_DAMAGE, 100, 0));
    reset(uFight); failStat = true; CHECK(ResetSet(uFight) == fightopt::kRowN);
    reset(uFight); available = false; CHECK(differ() == -1 && !ResetSet(uFight) && calls.empty());  // no Bosses tool: no row
    // "Reset this mod": the saved settings of all pages, not a boss's own pages, and not what the Fight options show too (they count there)
    reset(0); for (int i = 0; i < DJ_N; ++i) dojo[i] = DjDefault(i);
    CHECK(did(2 + 2 + 6 + 6 + 1) && differ() == 0 && cantDie == 1 && stats[PS_PLAYER_INF_KI] == 777 && stats[PS_DMG_DEALT] == 777 && stats[PS_KI_DEALT] == 100 && !movesKey && g_stSec == 7 && !has(14, 0, 0, 0));
    // Dojo practice: off / 100 % / 100 % / off, never a refill
    reset(uDojo); dojo[DJ_ON] = 1; dojo[DJ_HP] = 300; dojo[DJ_START] = 40; dojo[DJ_NODIE] = 1; dojo[DJ_N] = 1;
    CHECK(did(4) && !dojo[DJ_ON] && dojo[DJ_HP] == 100 && dojo[DJ_START] == 100 && !dojo[DJ_NODIE] && calls.size() == 4 && !dojoRefills);
    {   // ON, but held back in co-op (or not known): both rows and the refill row say so; OFF says only OFF
        char b[112]; uint32_t c = 0; const auto text = [&](int item) { DojoRowText(item, false, " ", b, sizeof b, &c); return std::string(b); };
        dojo[DJ_ON] = 1; dojo[DJ_N] = DJ_DOJO; CHECK(text(kItDojoOpen).find("(ON)") != std::string::npos && c == cGreen);
        dojo[DJ_N] = DJ_ONLINE; CHECK(text(kItDojoOpen).find("off in online play and co-op") != std::string::npos && c != cGreen && text(kItDojo + DJ_ON).find("ON (off in online play and co-op)") != std::string::npos);
        dojo[DJ_N] = DJ_UNSURE; CHECK(text(kItDojo + DJ_ON).find("cannot tell") != std::string::npos);
        dojo[DJ_ON] = 0; CHECK(text(kItDojoOpen).find("(OFF)") != std::string::npos); dojo[DJ_N] = 0;
    }
    reset(uDojo); dojo[DJ_ON] = 1; failStat = true; CHECK(ResetSet(uDojo) == 1);
    // its rows: every row has a text and a footer; Left / Right / A change only their own key; the refill row acts on A only
    reset(uDojo); dojo[DJ_ON] = 0; dojo[DJ_HP] = 100; dojo[DJ_START] = 100; dojo[DJ_NODIE] = 0;
    {
        std::vector<int> rows; DojoAddPage([&](int i) { rows.push_back(i); });
        CHECK(rows.size() == 5);
        char b[160]; uint32_t c = 0;
        for (int r : rows) CHECK(DojoRowText(r, false, ">", b, sizeof b, &c) && DojoFooter(r) && DojoGroup(r) && strlen(DojoFooter(r)) < 160);
        CHECK(DojoRowText(kItDojoOpen, false, ">", b, sizeof b, &c) && strstr(b, "(OFF)") && DojoChange(kItDojoOpen, 1) && !opened && DojoChange(kItDojoOpen, 0) && opened == uDojo);
        CHECK(DojoChange(kItDojo + DJ_HP, 1) && dojo[DJ_HP] == 125 && DojoChange(kItDojo + DJ_START, -1) && dojo[DJ_START] == 90 && !dojo[DJ_NODIE]);
        CHECK(DojoChange(kItDojo + DJ_ON, 0) && dojo[DJ_ON] == 1 && DojoRowText(kItDojoOpen, false, ">", b, sizeof b, &c) && strstr(b, "(ON)"));
        dojo[DJ_N] = 1; CHECK(DojoChange(kItDojo + DJ_N, 1) && !dojoRefills && DojoChange(kItDojo + DJ_N, 0) && dojoRefills == 1);
        dojo[DJ_N] = 0; CHECK(DojoChange(kItDojo + DJ_N, 0) && strstr(g_msg, "Works in"));
        CHECK(!DojoChange(kItDojo + DJ_N + 1, 0) && !DojoFooter(-5) && !DojoRowText(-5, false, "", b, sizeof b, &c));
    }
    printf("tr_page_defaults_test: %d checks, %d failed\n", checks, fails);
    return fails ? 1 : 0;
}
