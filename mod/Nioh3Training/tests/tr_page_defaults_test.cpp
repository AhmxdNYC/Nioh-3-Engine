// tr_page_defaults_test.cpp - 'Reset to defaults' of Training's own pages (training/menu/tr_page_defaults.h), offline. The real
// header runs against stub exports that record every call: which pages offer the row, what each page resets (and nothing else),
// and that a failed or missing control reports failure. Formerly part of Boss Rematch's tests/page_defaults_offline.py (F-tr).
// Build: py -m ziglang c++ -target x86_64-windows-gnu -std=c++17 tests/tr_page_defaults_test.cpp -o build/tr_page_defaults_test.exe
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <tuple>
#include <vector>
#include "../../n3engine/src/core_api.h"
#include "../../shared/abi/match_abi.h"
#include "../../practice/practice_stats.h"
#include "../../boss_vitals/boss_vitals.h"
#include "../../training/dojo/dojo_calc.h"

namespace fixture {
constexpr int uPlayer = 909, uBossVitals = 930, uBoss = 940, uMoveCat = 915, uPlayerStats = 961, uBossKi = 962, uPracticeHub = 906,
              uTools = 905, uTrainHere = 907, uTraining = 903, uSummon = 904, uFightRules = 908;
struct { int page = 0; } g_uiPages;
char g_msg[256];
int g_bvSlot = 2, g_bossSlot = 3, g_moveCat = 1, g_stSec = 7;
std::vector<std::tuple<int, int, int, int>> calls;
bool available = true, failStat = false;
int matchMode = -1;  // Boss Rematch's "match" service: its mode(); -1 = no Boss Rematch
int sessionMode = 2;
uint32_t activeChr = 123;
int stats[PS_N], vitals[4];

bool PstAvailable() { return available; }
int PstSet(int id, int v) { calls.emplace_back(1, id, v, 1); stats[id] = v; return failStat ? -1 : v; }
bool BvAvailable() { return available; }
int BvSet(int slot, int id, int v) { calls.emplace_back(2, slot, id, v); vitals[id] = v; return v; }
uint32_t SlotChr(int) { return activeChr; }
uint32_t MoveBoss() { return activeChr; }
int SpawnedCount() { return activeChr ? 1 : 0; }
const N3MatchSvc kMatch = {N3_SVC_HDR(N3MatchSvc, N3_MATCH_SVC_VERSION), [] { return (int32_t)(matchMode > 0); }, [] { return (int32_t)(matchMode > 0); }, [] { return (int32_t)matchMode; }};
const void* SvcGet(const char* name, uint32_t min, uint32_t* size) {
    if (matchMode < 0 || strcmp(name, N3_MATCH_SVC) || min > N3_MATCH_SVC_VERSION) return nullptr;
    *size = kMatch.hdr.size;
    return &kMatch;
}
bool noCore = false;
const Nioh3CoreApi* Core() { static Nioh3CoreApi c; c.version = 4; c.size = sizeof c; c.svc_get = SvcGet; return noCore ? nullptr : &c; }
#include "../../training/menu/tr_match.h"
void BossGone() { snprintf(g_msg, sizeof g_msg, "gone"); }
int PfzCall(int v) { calls.emplace_back(13, v, 0, 0); return v; }
int timerSet(int ms, int idle) { calls.emplace_back(14, ms, idle, 0); return 0; }
int playerSet(int v, int persist) { calls.emplace_back(3, v, persist, 0); return v; }
int bifSet(int v) { calls.emplace_back(16, v, 0, 0); return v; }
int kptSet(int v) { calls.emplace_back(17, v, 0, 0); return v; }
int lastSet(uint32_t chr, int v) { calls.emplace_back(7, (int)chr, v, 0); return -1; }
int stanceSet(int slot, int idle) { calls.emplace_back(8, slot, idle, 0); return 1; }
int aggroSet(int slot, int on) { calls.emplace_back(9, slot, on, 0); return on; }
int gapSet(uint32_t chr, int ms, int p) { calls.emplace_back(10, (int)chr, ms, p); return ms; }
int allowSet(uint32_t chr, uint32_t id, int on, int p) { calls.emplace_back(11, (int)chr, (int)id, on); return p == 1 ? 1 : 0; }
int repeatSet(uint32_t chr, uint32_t id, int on) { calls.emplace_back(12, (int)chr, (int)id, on); return 1; }
int sessionModeGet() { return sessionMode; }
bool tuneFail = false;  // G-br: the Death and loot page (training/menu/tr_fight_rules.h)
void deathSet(int loot, int blow, int cut, int p) { calls.emplace_back(20, loot, blow, cut * 10 + p); }
void noFinSet(int on, int p) { calls.emplace_back(21, on, p, 0); }
int tuneSet(int which, int v, int p) { calls.emplace_back(22, which, v, p); return tuneFail ? -1 : v; }
void* TrainingExport(const char* s) {
    if (!available) return nullptr;
#define EXP(n, f) if (!strcmp(s, "Nioh3Training_" n)) return reinterpret_cast<void*>(&f)
    EXP("SetPlayerCantDie", playerSet); EXP("BifSet", bifSet); EXP("KptSet", kptSet);
    EXP("SetRepeatLast", lastSet); EXP("SetSlotStance", stanceSet); EXP("SetSlotAggro", aggroSet); EXP("SetRepeatGapChr", gapSet);
    EXP("PracticeFreeze", PfzCall); EXP("StanceTimer", timerSet); EXP("SessionMode", sessionModeGet);
    EXP("SetMoveAllowed", allowSet); EXP("SetMoveRepeat", repeatSet);
    EXP("SetDeathCfg", deathSet); EXP("SetNoFinisher", noFinSet); EXP("SetTuning", tuneSet);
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
bool SeqHead(uint32_t chr, uint32_t id) { for (auto& m : kN3Moves) if (m.chr == chr && m.id == id) return m.sequence; return false; }
// Dojo practice page (training/menu/dojo_page_menu.h), the real rows on a stub of its two calls
constexpr uint32_t cWhite = 1, cGray = 2, cDim = 3, cGreen = 4;
int dojo[DJ_N + 1], dojoRefills, opened;
int TrPagesDojoGet(int what) { return dojo[what]; }
int TrPagesDojoSet(int what, int v) { calls.emplace_back(30, what, v, 0); if (what == DJ_N) return dojo[DJ_N] ? ++dojoRefills : 0; return dojo[what] = failStat ? -1 : DjClamp(what, v); }
void EnterPage(int p) { opened = p; }
#include "../../training/menu/dojo_page_menu.h"
#include "../../training/menu/tr_page_defaults.h"
}  // namespace fixture

using namespace fixture;
static int checks = 0, fails = 0;
static void check(bool b, int line) { ++checks; if (!b) { printf("FAIL line %d\n", line); ++fails; } }
#define CHECK(c) check((c), __LINE__)
static bool has(int a, int b, int c, int d) { for (auto& v : calls) if (v == std::make_tuple(a, b, c, d)) return true; return false; }
static void reset(int page) {
    g_uiPages.page = page; calls.clear(); available = true; tuneFail = false; failStat = false; activeChr = 123; matchMode = -1; noCore = false; sessionMode = 2;
    for (auto& v : stats) v = 777;
    for (auto& v : vitals) v = 777;
}

int main() {
    for (int page : {uDojo, uFightRules, uPlayer, uBossVitals, uBoss, uMoveCat, uPlayerStats, uBossKi, uPracticeHub, uTools}) { reset(page); CHECK(PageHasDefaults(page)); }
    for (int page : {0, uTrainHere, uTraining, uSummon}) { reset(page); CHECK(!PageHasDefaults(page) && !ResetPageDefaults() && calls.empty()); }
    // Player: health and the Player trainers only; the stats reset on their own page
    reset(uPlayer); CHECK(ResetPageDefaults());
    CHECK(has(3, 0, 1, 0) && has(16, 0, 0, 0) && has(17, 0, 0, 0) && calls.size() == 3 && stats[PS_PLAYER_INF_KI] == 777);
    // Player stats
    reset(uPlayerStats); CHECK(ResetPageDefaults() && !has(3, 0, 1, 0));
    for (int id : {PS_PLAYER_INF_KI, PS_PLAYER_INF_NIN, PS_PLAYER_INF_SOUL, PS_DMG_DEALT, PS_KI_DEALT, PS_PLAYER_SPEED}) CHECK(stats[id] == PstDefault(id));
    CHECK(stats[PS_DMG_TAKEN] == 777 && stats[PS_FRAME_METER] == 777);
    // Boss damage and Ki
    reset(uBossKi); CHECK(ResetPageDefaults() && vitals[0] == 777);
    CHECK(stats[PS_DMG_TAKEN] == PstDefault(PS_DMG_TAKEN) && stats[PS_BOSS_KI_DRAIN] == PstDefault(PS_BOSS_KI_DRAIN) && stats[PS_BOSS_SPEED] == PstDefault(PS_BOSS_SPEED));
    CHECK(stats[PS_PLAYER_INF_KI] == 777);
    reset(uPlayerStats); failStat = true; CHECK(!ResetPageDefaults());
    reset(uBossKi); failStat = true; CHECK(!ResetPageDefaults());
    // hub: release the freeze only (never Step frame or Reset fight)
    reset(uPracticeHub); CHECK(ResetPageDefaults() && calls.size() == 1 && has(13, 0, 0, 0));
    reset(uPracticeHub); available = false; CHECK(!PageHasDefaults(uPracticeHub));
    // Active bosses: the stance timer, unarmed; only with a boss out
    reset(uTools); CHECK(ResetPageDefaults() && g_stSec == 3 && calls.size() == 1 && has(14, 0, 0, 0));
    reset(uTools); activeChr = 0; CHECK(!PageHasDefaults(uTools));
    // Boss X health and Ki
    reset(uBossVitals); CHECK(ResetPageDefaults() && vitals[0] == 0 && vitals[1] == 0 && vitals[2] == 100 && vitals[3] == 100);
    CHECK(stats[PS_DMG_TAKEN] == 777 && calls.size() == 4 && has(2, g_bvSlot, BV_INF_HP, 0));
    // Boss X: a Training boss waits again (stance 1), a Boss Match boss fights (stance 0); repeat off, aggro off, gap 1 s
    reset(uBoss); CHECK(ResetPageDefaults());
    CHECK(has(7, 123, 0, 0) && has(8, 3, 1, 0) && has(9, 3, 0, 0) && has(10, 123, 1000, 1) && calls.size() == 4);
    reset(uBoss); sessionMode = 1; CHECK(ResetPageDefaults() && has(8, 3, 0, 0));
    // Boss Rematch's fight through its service: its Boss Match boss fights, its practice boss waits; missing / idle / no Core = no match
    CHECK(!InMatch() && !InBossMatch());
    reset(uBoss); matchMode = N3MATCH_MODE_FIGHT; CHECK(InMatch() && ResetPageDefaults() && has(8, 3, 0, 0));
    reset(uBoss); matchMode = N3MATCH_MODE_PRACTICE; CHECK(InMatch() && ResetPageDefaults() && has(8, 3, 1, 0));
    reset(uBoss); matchMode = N3MATCH_MODE_NONE; CHECK(!InMatch() && ResetPageDefaults() && has(8, 3, 1, 0));
    reset(uBoss); matchMode = N3MATCH_MODE_FIGHT; noCore = true; CHECK(!InMatch() && !InBossMatch());
    reset(uBoss); activeChr = 0; CHECK(!ResetPageDefaults() && calls.empty() && !strcmp(g_msg, "gone"));
    // one move group: repeats off, blocked moves allowed again; the protected idle move and other bosses untouched
    reset(uMoveCat); g_moveCat = 1; CHECK(ResetPageDefaults() && calls.size() == 2 && has(11, 123, 10, 1) && has(12, 123, 10, 0));
    reset(uMoveCat); g_moveCat = kMcSeq; kN3Moves[4].repeat = true; CHECK(ResetPageDefaults() && calls.size() == 1 && has(12, 123, 13, 0));
    // G-br: Death and loot (moved from Boss Rematch): death animation OFF, final blow ON, loot OFF, No grapple OFF, 6 s / 1 s, saved
    reset(uFightRules); CHECK(ResetPageDefaults() && calls.size() == 4);
    CHECK(has(20, 0, 1, 1) && has(21, 0, 1, 0) && has(22, 0, 6000, 1) && has(22, 1, 1000, 1));
    reset(uFightRules); tuneFail = true; CHECK(!ResetPageDefaults());
    reset(uFightRules); available = false; CHECK(ResetPageDefaults() && calls.empty());  // an old Training: nothing to reset, no failure
    // Dojo practice: off / 100 % / 100 % / off, never a refill
    reset(uDojo); dojo[DJ_ON] = 1; dojo[DJ_HP] = 300; dojo[DJ_START] = 40; dojo[DJ_NODIE] = 1; dojo[DJ_N] = 1;
    CHECK(ResetPageDefaults() && !dojo[DJ_ON] && dojo[DJ_HP] == 100 && dojo[DJ_START] == 100 && !dojo[DJ_NODIE] && calls.size() == 4 && !dojoRefills);
    {   // ON, but held back in co-op (or not known): both rows and the refill row say so; OFF says only OFF
        char b[112]; uint32_t c = 0; const auto text = [&](int item) { DojoRowText(item, false, " ", b, sizeof b, &c); return std::string(b); };
        dojo[DJ_ON] = 1; dojo[DJ_N] = DJ_DOJO; CHECK(text(kItDojoOpen).find("(ON)") != std::string::npos && c == cGreen);
        dojo[DJ_N] = DJ_ONLINE; CHECK(text(kItDojoOpen).find("off in online play and co-op") != std::string::npos && c != cGreen && text(kItDojo + DJ_ON).find("ON (off in online play and co-op)") != std::string::npos);
        dojo[DJ_N] = DJ_UNSURE; CHECK(text(kItDojo + DJ_ON).find("cannot tell") != std::string::npos);
        dojo[DJ_ON] = 0; CHECK(text(kItDojoOpen).find("(OFF)") != std::string::npos); dojo[DJ_N] = 0;
    }
    reset(uDojo); failStat = true; CHECK(!ResetPageDefaults());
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
