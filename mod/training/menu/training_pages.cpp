// training_pages.cpp - Training's own menu tabs, "Training" and "Player" (tools plan S27 / S28, batch F; user rules 2, 12, 13).
// The one C++ translation unit of Nioh3Training.asi, linked next to src/training.c (build.bat / build.sh). It draws the two tabs
// through the Page Provider runtime (common/page_kit.h -> "page.Training" and "page.Training.Player"); the menu host (EngineFix)
// shows them in the slots players already know, with the same pages, rows, texts and footers Boss Rematch drew for them until
// batch F. Every row talks to Training through its own exports (GetProcAddress on this module) or its C side (tr_pages_bridge.h),
// never to another mod: Boss Rematch off leaves both tabs complete. Boss Rematch's own rows that touch Training settings (Death and
// loot, Yamagata replay, the Boss Match trips, the Return gate) stay in Boss Rematch's tab.
// Catalogue: common/boss_catalog.h, read from the Bosses tool's folder. Arena trips: the Trips tool (shared/abi/trips_abi.h).
#include <atomic>
#include <set>
#include <string>
#include <vector>
#include <windows.h>
#include "../../n3engine/src/core_api.h"  // first: shared/abi/n3svc.h defines N3SvcGet only after it
#include "../../common/page_kit.h"
#include "../../common/boss_catalog.h"
#include "../../shared/abi/trips_abi.h"
#include "../../shared/n3modules.h"
#include "../../common/boss_moves.h"
#include "../../common/move_catalog.h"
#include "move_cats.h"
#include "tr_pages_calc.h"

// ---- training.c (menu/tr_pages_bridge.h) ----
extern "C" {
void TrPagesLog(const char* fmt, ...);
int TrPagesMissionEra(uint32_t id);
int TrPagesOwnsDlc(int bit);
const char* TrPagesDir(void);
int TrPagesStuckArena(void);
uint64_t TrPagesMissionMgr(void);
int TrPagesDlc2(void);
const char* TrPagesCarnageWhy(void);
int TrPagesRd(uint64_t a, void* d, size_t n);
uint64_t TrPagesScan(const char* pat);
int TrPagesCarnageTemplate(uint64_t fn, uint32_t seed, int floor);
int TrPagesCarnageCall(uint64_t fn, uint8_t* blk, const uint32_t* params);
}

// Training's version as players read it in the title line (the same text Boss Rematch's ADDON_VERSION showed on these tabs).
#define TR_PAGES_VERSION "1.5.6"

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
constexpr int kItBack = -5, kItClose = -6, kItReturnHome = -23, kItLeaveArena = -49, kItListFilter = -68, kItOpen = -1;
// Rows that live on Boss Rematch's own pages; their ids stay reserved here so no Training row reuses them.
constexpr int kItIdleHold = -30, kItRepGap = -34, kItRepNow = -51, kItRepSel = -52, kItAggro = -53, kItResetPos = -54, kItShowTw = -55;
constexpr int kItCantDie = -56;
constexpr int kItMoveBase = 0x30000;
constexpr int uPlayer = 909;

HMODULE SelfModule() {
    static HMODULE m = nullptr;
    if (!m) GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCWSTR)&SelfModule, &m);
    return m;
}
// Training's own exports (the rows below called them from Boss Rematch until batch F; the calls stay as they were)
void* TrainingExport(const char* name) { return SelfModule() ? (void*)GetProcAddress(SelfModule(), name) : nullptr; }
int ReturnInfo() {  // Nioh3Training_ReturnInfo bits: 1 spot stored, 2 boss defeated, 4 no boss, 8 swap running, 16 returning; -1 = no export
    using Fn = int (*)();
    const auto f = (Fn)TrainingExport("Nioh3Training_ReturnInfo");
    return f ? f() : -1;
}
int OwnsDlcBit(int bit) { return TrPagesOwnsDlc(bit); }
const Nioh3CoreApi* Core() { return pk::detail::S().core; }
const N3TripsApi* Trips() { return (const N3TripsApi*)N3SvcGet(Core(), N3_TRIPS_SVC, 1); }
bool CwRd(uint64_t a, void* d, size_t n) { return TrPagesRd(a, d, n) != 0; }  // SEH-guarded read (C side)

// ---- the boss catalogue (Bosses tool's data, Training's arena table) ----
std::vector<Row> g_rows;
bool ReadFileText(const std::wstring& p, std::string& out) {
    HANDLE h = CreateFileW(p.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER sz{};
    bool ok = GetFileSizeEx(h, &sz) && sz.QuadPart < (16 << 20);
    if (ok) {
        out.resize((size_t)sz.QuadPart);
        DWORD got = 0;
        ok = out.empty() || (ReadFile(h, &out[0], (DWORD)out.size(), &got, nullptr) && got == out.size());
    }
    CloseHandle(h);
    return ok;
}
std::wstring OwnDir() {
    wchar_t w[MAX_PATH] = L"";
    MultiByteToWideChar(CP_ACP, 0, TrPagesDir(), -1, w, MAX_PATH);
    std::wstring d = w;
    if (!d.empty() && d.back() != L'\\') d += L'\\';
    return d;
}
// Mods\Tools\Bosses\Nioh3Bosses_catalog.tsv (+ Nioh3Bosses.tsv: captured arena points), then Training's own arena table for rows
// without an arena point. Retried every 5 s while the Bosses tool's folder is not there yet.
void CatalogEnsure() {
    static bool done = false;
    static ULONGLONG nextTry = 0;
    if (done || GetTickCount64() < nextTry) return;
    nextTry = GetTickCount64() + 5000;
    wchar_t dir[MAX_PATH] = L"";
    if (!N3ModDirW(L"Nioh3Bosses", dir, MAX_PATH)) return;
    std::string text;
    std::vector<Row> rows;
    if (!ReadFileText(std::wstring(dir) + L"Nioh3Bosses_catalog.tsv", text) || n3cat::ParseCatalogue(text, rows, kMaxRows) <= 0) {
        Log("pages: boss catalogue %lsNioh3Bosses_catalog.tsv not found or empty", dir);
        return;
    }
    std::string at;
    const int na = ReadFileText(std::wstring(dir) + L"Nioh3Bosses.tsv", at) ? n3cat::ApplyArenas(at, rows) : 0;
    std::string tt;
    const int nt = ReadFileText(OwnDir() + L"Nioh3Training_arenas.tsv", tt) ? n3cat::ApplyTrainingArenas(tt, rows) : 0;
    g_rows.swap(rows);
    done = true;
    Log("pages: boss catalogue %d rows (%d captured arena points, %d from Nioh3Training_arenas.tsv)", (int)g_rows.size(), na, nt);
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
    return era < 0 ? nullptr : n3cat::DlcLockMessage(era, OwnsDlcBit(8), OwnsDlcBit(9));
}
const char* DlcLockForRow(int row) { return DlcLockMission(MissionIdOfRow(row)); }
// A roster character is DLC only when every arena mission that uses it is DLC-only and the player owns none of those DLCs.
const char* DlcLockRoster(int i) {
    using Fn = int (*)(int, uint32_t*, int);
    const auto f = (Fn)TrainingExport("Nioh3Training_RosterMissions");
    if (!f) return nullptr;
    uint32_t ids[32];
    const int n = f(i, ids, 32);
    if (n <= 0 || n > 32) return nullptr;
    int eras[32];
    for (int k = 0; k < n; ++k) eras[k] = TrPagesMissionEra(ids[k]);
    return n3cat::DlcLockCore(eras, n, OwnsDlcBit(8), OwnsDlcBit(9));
}

#include "tr_carnage.h"
#include "tr_pages_moved.h"

// ---- sessions (Training's own state; Boss Rematch's fight state is never read) ----
// 'End stuck arena session' (user 20261018): the native boss mode is on with no mission and no Training session
bool LeaveArenaOffered() { return TrPagesStuckArena() && TrainingExport("Nioh3Training_LeaveArena"); }
int LeaveArena(const char* src) {
    using Fn = int (*)();
    const auto f = (Fn)TrainingExport("Nioh3Training_LeaveArena");
    const int rc = f ? f() : 0;
    Log("Training menu: leave arena (%s) -> %d", src, rc);
    return rc;
}
bool CtxOn(const char* key) { const Nioh3CoreApi* c = Core(); return c && c->ctx_get && c->ctx_get(key, 0) != 0; }
void EnterPage(int page) { g_uiPages.Enter(page, g_sel); g_sel = 0; g_msg[0] = 0; g_confirm = -9; }

#include "boss_vitals_menu.h"     // user #14320: per-boss HP / Ki page (uBossVitals)
#include "practice_stats_menu.h"  // user #22389: player infinite Ki, damage multipliers, boss Ki drain
#include "tr_sub_pages.h"         // TASK #137249: Player stats / Boss damage and Ki pages
#include "training_bosses_menu.h"  // user #14309 / #14313 / #14317 / #14336: Active bosses, Boss X, timer, Sequences
static_assert(kItRepFlow != kItListFilter && kItBossLast != kItListFilter && kItStanceTimer != kItListFilter, "#126768: Training boss row ids must not reuse the arena list filter id");
constexpr int kItTeleport = 0x40000;  // kItTeleport + row = 'Training - Choose an arena' row
static_assert(kItTeleport + kMaxRows <= kItSummonA && kItTrainHere + kMaxRows <= kItTrainHereEnd, "list ids overlap");
#include "tr_pages.h"  // pages, rows, footers, actions, page defaults
}  // namespace

// ---- the two tabs ----
namespace {
const pk::Pages kPages = {
    "Training", 2, {{nullptr, "Training", uPracticeHub}, {"Player", "Player", uPlayer}}, kItBack,
    PgItems, PgRow, PgTitle, PgFooter, PgGroup, PgChange, PgAct, nullptr, PgOpened, PgTick, PgSaveMemo, PgLoadMemo};
}

// Game thread (training_pump.h h_pump): the work a row queued for the game thread (Carnage start).
extern "C" void TrPagesGameTick(void) { CarnageTick(); }

// Started from DllMain (training_pump.h). Core.dll comes up with Nioh3Engine.asi, which may load after this ASI: wait for it (up to
// 5 min), then publish the tabs. Without Core v4 there is no tab (the mod still runs; its features need no menu).
extern "C" DWORD WINAPI TrPagesThread(LPVOID) {
    for (int i = 0; i < 1500 && !pk::detail::CoreTable(); ++i) Sleep(200);
    if (!pk::detail::CoreTable()) { TrPagesLog("pages: no Core v4 after 5 min, Training draws no tab of its own this session"); return 0; }
    const int n = pk::Start(&kPages, nullptr, TrPagesLog);
    TrPagesLog("pages: Training tabs published: %d of 2", n);
    return 0;
}
