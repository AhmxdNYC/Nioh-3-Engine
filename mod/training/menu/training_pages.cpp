// training_pages.cpp - Training's own menu tabs, "Training" and "Player" (tools plan S27 / S28, batch F; user rules 2, 12, 13).
// The one C++ translation unit of Nioh3Training.asi, linked next to src/training.c (build.bat / build.sh). It draws the two tabs
// through the Page Provider runtime (common/page_kit.h -> "page.Training" and "page.Training.Player"); the menu host (Menu & Overlay)
// shows them in the slots players already know. Every row talks to Training through its own exports (GetProcAddress on this module) or its
// C side (tr_pages_bridge.h), never to another mod.
// Catalogue: common/boss_catalog.h, from the Bosses tool's service (common/boss_catalog_svc.h). Arena trips: the Trips tool (shared/abi/trips_abi.h).
#include <atomic>
#include <set>
#include <string>
#include <vector>
#include <windows.h>
#include "../../n3engine/src/core_api.h"  // first: shared/abi/n3svc.h defines N3SvcGet only after it
#include "../../common/page_kit.h"
#include "../../common/boss_catalog.h"
#include "../../shared/abi/trips_abi.h"
#include "../../shared/abi/gamestate_abi.h"
#include "../../common/gear_gate.h"
#include "../../common/trips_state.h"
#include "../../shared/session_ctx.h"
#include "../../common/boss_catalog_svc.h"
#include "../../common/boss_favs.h"
#include "../../common/leave_row.h"
#include "../../common/fight_options.h"
#include "../../common/boss_rhythm.h"
#include "../../common/arena_points.h"
#include "../../common/boss_moves.h"
#include "../../common/move_catalog.h"
#include "move_cats.h"
#include "tr_pages_calc.h"
#include "enemy_page_calc.h"
#include "../moves/move_states.h"

// ---- training.c (menu/tr_pages_bridge.h) ----
extern "C" {
void TrPagesLog(const char* fmt, ...);
int TrPagesMissionEra(uint32_t id);
int TrPagesBlockChr(uint32_t chr);
int TrPagesOwnsDlc(int bit);
int TrPagesSummonState(void);
const char* TrPagesSummonGate(void);
int TrPagesStuckArena(void);
int TrPagesGateTake(void);
int TrPagesGateAgain(void);
int TrPagesWon(void);
int TrPagesPracticeBlock(void);
void TrPagesEndStuck(void);
int TrPagesMoveRows(uint32_t chr, MstRow* out, int cap);  // moves/move_states_game.h
int TrPagesMoveMatch(uint32_t chr, int want);
int TrPagesMovesTake(void);               // boss_ai/boss_moves_key.h
int TrPagesMovesKey(int on);
int TrPagesDojoGet(int what);             // training/dojo/dojo_game.h
int TrPagesDojoSet(int what, int value);
int TrPagesRhythmState(void);             // training/practice_rhythm.h
int TrPagesRhythmSend(const N3RushCfg* c);
int TrPagesRhythmCfg(int what, int v);
int TrPagesEnemyOpen(void);              // training/enemies/enemy_game.h
int TrPagesEnemyVersion(void);
int TrPagesEnemyRegular(void);
unsigned TrPagesEnemyRow(int i, char* name, int cap, int* flags, unsigned* hp);
int TrPagesEnemySummon(int i, int slot);
int TrPagesEnemyNote(char* out, int cap);
int TrPagesEnemySpawn(int i, int n);
int TrPagesEnemyAdded(void);
int TrPagesEnemyClear(void);
}

// Training's version as players read it in the title line.
#define TR_PAGES_VERSION "1.5.7"

namespace {
using n3cat::Row;
using UiAdd = pk::Add;
constexpr uint32_t cWhite = 0xFFFFFF, cGray = 0xB4B4B4, cDim = 0x7A7A7A, cGreen = 0x6CFF6C, cYellow = 0x40E6FF, cOrange = 0x3C8CFF,
                   cCyan = 0xFFE08C, cRed = 0x5050FF;  // 0xBBGGRR (GDI COLORREF)
#define Log TrPagesLog
using pk::ToastF;
// the page state lives in page_kit (one trail / cursor / message for both tabs)
char (&g_msg)[pk::kMsgSize] = *reinterpret_cast<char (*)[pk::kMsgSize]>(pk::Msg());
int& g_sel = pk::Sel();
int& g_confirm = pk::Confirm();
menu_nav::Trail<>& g_uiPages = pk::Trail();
constexpr int kMaxRows = 512;
constexpr int kItBack = -5, kItReturnHome = -23, kItLeaveArena = -49, kItListFilter = -68, kItOpen = -1;
constexpr int kItNoBossList = 0x7E000001, kItNoBossListFix = 0x7E000002;  // in place of the arenas while the Bosses tool is missing
// Ids no other row may reuse.
constexpr int kItIdleHold = -30, kItRepGap = -34, kItRepNow = -51, kItRepSel = -52, kItAggro = -53, kItResetPos = -54, kItShowTw = -55;
constexpr int kItCantDie = -56;
constexpr int kItMoveBase = 0x30000;
constexpr int uPlayer = 909;

HMODULE SelfModule() {
    static HMODULE m = nullptr;
    if (!m) GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCWSTR)&SelfModule, &m);
    return m;
}
// Training's own exports
void* TrainingExport(const char* name) { return SelfModule() ? (void*)GetProcAddress(SelfModule(), name) : nullptr; }
int ReturnInfo() {  // Nioh3Training_ReturnInfo bits: 1 spot stored, 2 boss defeated, 4 no boss, 8 swap running, 16 returning; -1 = no export
    using Fn = int (*)();
    const auto f = (Fn)TrainingExport("Nioh3Training_ReturnInfo");
    return f ? f() : -1;
}
int OwnsDlcBit(int bit) { return TrPagesOwnsDlc(bit); }
const Nioh3CoreApi* Core() { return pk::detail::S().core; }
const N3TripsApi* Trips() { return (const N3TripsApi*)N3SvcGet(Core(), N3_TRIPS_SVC, 1); }

const N3BossesApi* FavTool() { return (const N3BossesApi*)N3SvcGet(Core(), N3_BOSSES_SVC, 1); }

// ---- the boss catalogue (the Bosses tool's data, the Trips tool's arena list) ----
std::vector<Row> g_rows;
// The Bosses tool's catalogue (its service), then the Trips tool's arena list for rows without an arena point. No tool = no rows (the
// arena and Train here lists say so, UiActRootOpen); asked again every 5 s.
void CatalogEnsure() {
    static bool done = false;
    static ULONGLONG nextTry = 0;
    if (done || GetTickCount64() < nextTry) return;
    nextTry = GetTickCount64() + 5000;
    std::string text;
    std::vector<Row> rows;
    if (!n3cat::CatalogueText(Core(), text) || n3cat::ParseCatalogue(text, rows, kMaxRows) <= 0) {
        static bool said = false;
        if (!said) Log("pages: no boss catalogue from the Bosses tool (Mods\\Tools\\Bosses missing, older, or without its table): no arena list");
        said = true;
        return;
    }
    const int nt = n3cat::FillArenaPoints(Trips(), rows);
    g_rows.swap(rows);
    done = true;
    Log("pages: boss catalogue %d rows (%d arena points from the Trips tool)", (int)g_rows.size(), nt);
}
uint32_t MissionIdOfRow(int row) {
    if (row < 0 || (size_t)row >= g_rows.size()) return 0;
    const Row& r = g_rows[(size_t)row];
    if (r.route == n3cat::kE) return 0;  // Picture Scrolls share mission 0xCC96 (era 0), not a Keian record
    if (r.missionId) return r.missionId;
    if (r.storyMission && r.storyMission <= 0xFFFF) return r.storyMission;
    return 0;
}
const char* DlcLockMission(uint32_t id) {
    const int era = id ? TrPagesMissionEra(id) : -1;
    return n3cat::DlcLockMessage(era, OwnsDlcBit(8), OwnsDlcBit(9));
}
const char* DlcLockForRow(int row) {
    if (row >= 0 && (size_t)row < g_rows.size() && g_rows[(size_t)row].route == n3cat::kE) return N3ScrollDlcWhy(g_rows[(size_t)row].emakiIndex, OwnsDlcBit(8), OwnsDlcBit(9));
    return DlcLockMission(MissionIdOfRow(row));
}
// A roster character: not in this game version, or every arena mission that uses it is a DLC the player does not own.
const char* DlcLockRoster(int i) {
    using Fn = uint32_t (*)(int, char*, int);
    const auto f = (Fn)TrainingExport("Nioh3Training_RosterEntry");
    const uint32_t chr = f ? f(i, nullptr, 0) : 0;
    const int block = chr ? TrPagesBlockChr(chr) : 0;
    return block ? N3BlockWhy(block) : nullptr;
}

#include "move_states_menu.h"
#include "tr_pages_moved.h"

// ---- sessions (Training's own state) ----
// 'End stuck arena session' (user 20261018): the native boss mode is on with no mission and no Training session
bool LeaveArenaOffered() { return TrPagesStuckArena() && TrainingExport("Nioh3Training_LeaveArena"); }
int LeaveArena(const char* src) {
    using Fn = int (*)();
    const auto f = (Fn)TrainingExport("Nioh3Training_LeaveArena");
    const int rc = f ? f() : 0;
    Log("Training menu: leave arena (%s) -> %d", src, rc);
    return rc;
}
// A boss match runs as its own mission (GameState v3 broker): no Training trip or swap in it.
bool InMatch() {
    const N3GameStateApi* gs = (const N3GameStateApi*)N3SvcGet(Core(), N3_GAMESTATE_SVC, 3);
    return gs && N3_SVC_HAS(gs, N3GameStateApi, match_held_on) && gs->match_held_on && gs->match_held_on() != 0;
}
// Why a boss cannot be put into the world / the Trips tool cannot go to an arena: nullptr = it can. The page's first line, its rows and a pick all say this.
const char* SummonWhy() { const int s = TrPagesSummonState(); return s > 0 ? nullptr : s < 0 ? N3_WHY_VERSION : N3_WHY_LOADING; }
const char* ArenasWhy() { return N3TripsWhy(Trips(), N3TRIPS_CAP_NATIVE); }
bool SummonRefused() {  // not while loading: such a pick waits (tr_pick_wait.h)
    const bool no = TrPagesSummonState() < 0;
    if (no) snprintf(g_msg, sizeof g_msg, "Summoning a boss: %s.", N3_WHY_VERSION);
    return no;
}
#include "tr_pick_wait.h"
void EnterPage(int page) { g_uiPages.Enter(page, g_sel); g_sel = 0; g_msg[0] = 0; g_confirm = -9; }

#include "boss_vitals_menu.h"     // user #14320: per-boss HP / Ki page (uBossVitals)
#include "practice_stats_menu.h"  // user #22389: player infinite Ki, damage multipliers, boss Ki drain
#include "tr_sub_pages.h"         // TASK #137249: Player stats / Boss damage and Ki pages
#include "dojo_page_menu.h"       // Dojo practice page (uDojo)
#include "rhythm_menu.h"          // Boss rhythm (Beta) and its difficulty
#include "training_bosses_menu.h"  // user #14309 / #14313 / #14317 / #14336: Active bosses, Boss X, timer, Sequences
#include "enemy_page_menu.h"      // the pages Regular enemies (uEnemies) and Every boss by name (uBossNames)
constexpr int kTabEnemies = 2;    // its place in kPages
static_assert(kItRepFlow != kItListFilter && kItBossLast != kItListFilter && kItStanceTimer != kItListFilter, "#126768: Training boss row ids must not reuse the arena list filter id");
constexpr int kItTeleport = 0x40000;  // kItTeleport + row = 'Training - Choose an arena' row
static_assert(kItTeleport + kMaxRows <= kItSummonA && kItTrainHere + kMaxRows <= kItTrainHereEnd, "list ids overlap");
static_assert(kMaxRows + 16 <= pk::kMaxItems, "the arena list, its filter and Back must fit into one page");
#include "tr_pages.h"  // pages, rows, footers, actions, page defaults
}  // namespace

// ---- the pages that stand in the menu ----
namespace {
const pk::Pages kPages = {
    "Training", 3, {{nullptr, "Training", uPracticeHub}, {"Player", "Player", uPlayer}, {"Enemies", "Regular enemies", uEnemies}}, kItBack,
    PgItems, PgRow, PgTitle, PgFooter, PgGroup, PgChange, PgAct, nullptr, PgOpened, PgTick, PgSaveMemo, PgLoadMemo};
}


// Started from DllMain (training_pump.h). Core.dll comes up with Nioh3Engine.asi, which may load after this ASI: wait for it (up to
// 5 min), then publish the tabs. Without Core v4 there is no tab (the mod still runs; its features need no menu).
extern "C" DWORD WINAPI TrPagesThread(LPVOID) {
    for (int i = 0; i < 1500 && !pk::detail::CoreTable(); ++i) Sleep(200);
    if (!pk::detail::CoreTable()) { TrPagesLog("pages: no Core v4 after 5 min, Training draws no tab of its own this session"); return 0; }
    const int n = pk::Start(&kPages, nullptr, TrPagesLog);
    static constexpr N3ResetOwner kOwner = {sizeof(N3ResetOwner), 0, "Training", "Training", fightopt::kKeeps, ResetDiffer, ResetSet, nullptr};
    static N3Reset fight;
    pk::ResetStart(&kOwner, TrPagesLog);
    N3ResetStart(&fight, pk::detail::S().core, &fightopt::kOwner<FoSet>);
    TrPagesLog("pages: Training tabs published: %d of 3", n);
    return 0;
}
