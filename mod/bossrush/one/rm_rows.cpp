// rm_rows.cpp - the boss list: the catalogue rows, what this save has cleared, DLC locks, the hidden duels' un-hide.
#include "rm_rows.h"
#include "../../common/boss_catalog_svc.h"
#include "../../common/arena_points.h"
#include "rm_say.h"
#include "rm_start.h"
#include "rm_attempt.h"
#include "rm_calls.h"
#include "rm_level.h"

namespace addon {
namespace rematch {
namespace {
std::vector<Row> g_rows;
std::atomic<uint8_t> g_status[kMaxRows];  // 0 unknown, 1 not beaten, 2 beaten, 3 getter failed
std::atomic<uint32_t> g_scanGen{0};
std::atomic<int> g_scanNote{0};
std::atomic<bool> g_wantScan{false};
}  // namespace
void ScanWant() { g_wantScan.store(true); }
bool ScanTake() { return g_wantScan.exchange(false); }

const char* RowName(int row) { return row >= 0 && (size_t)row < g_rows.size() ? g_rows[(size_t)row].name : ""; }
namespace {
// ---- mission records + hidden duel un-hide (game thread) ----
// The live mission table, the mission-record hash walk and the HasDLC bitset scan: common/dlc_read.h (one copy with Training and the
// Bosses tool; same bodies as before). G_DATA = the data-manager root (Site "g:DataDb").
uint64_t FindMissionRecord(uint16_t id) { return N3MissionRec(at::DataDb(), (uint32_t)id); }
static void DlcResolveLog(int hits, uint64_t bitset, uint64_t trialFlag) {
    static int logged = 0;
    if (hits == 1) { Log("Rematch: HasDLC bitset %llX trial flag %llX", (unsigned long long)bitset, (unsigned long long)trialFlag); return; }
    if (!logged) {
        logged = 1;
        Log("Rematch: HasDLC bitset pattern matched %d times; DLC rows stay selectable", hits);
        PSkip_Off("BossRush", "HasDLC bitset", "DlcLock");
    }
}
}  // namespace
int OwnsDlcBit(int index) { return N3OwnsDlcBitEx(index, DlcResolveLog); }
int MissionEra(uint32_t id) {
    if (!id || id > 0xFFFF) return -1;
    if (N3MissionEra(at::DataDb(), id) == N3_ERA_MISSING) return N3_ERA_MISSING;  // this game version has no such mission
    const uint64_t rec = FindMissionRecord((uint16_t)id);
    uint8_t era = 0;
    if (!rec || !Rd(rec + 0x160, era)) return -1;
    return (int)era;
}
namespace {
uint32_t MissionIdOfRow(int row) {
    if (row < 0 || (size_t)row >= g_rows.size()) return 0;
    const Row& r = g_rows[(size_t)row];
    if (r.route == rcore::kE) return 0;  // Picture Scrolls share mission 0xCC96 (era 0), not a Keian record
    if (r.missionId) return r.missionId;
    if (r.storyMission && r.storyMission <= 0xFFFF) return r.storyMission;
    return 0;
}
}  // namespace
const char* DlcLockMission(uint32_t id) {
    const int era = MissionEra(id);
    if (era == N3_ERA_MISSING) return rcore::DlcLockMessage(era, -1, -1);
    if (era < 0) return nullptr;
    return rcore::DlcLockMessage(era, OwnsDlcBit(8), OwnsDlcBit(9));
}
const char* DlcLockForRow(int row) {
    if (row >= 0 && (size_t)row < g_rows.size() && g_rows[(size_t)row].route == rcore::kE) return N3ScrollDlcWhy(g_rows[(size_t)row].emakiIndex, OwnsDlcBit(8), OwnsDlcBit(9));
    return DlcLockMission(MissionIdOfRow(row));
}
namespace {
struct Unhide {
    uint64_t addr;
    uint32_t orig, written;
    uint16_t id;
};
Unhide g_unh[3];
std::atomic<int> g_unhN{0};
const uint16_t kHiddenIds[3] = {0xD22D, 0xB3F8, 0xFB96};
}  // namespace
int UnhideApply() {
    int n = 0;
    char note[200] = "";
    size_t nl = 0;
    for (uint16_t id : kHiddenIds) {
        const uint64_t rec = FindMissionRecord(id);
        uint32_t v = 0;
        if (!rec || !Rd(rec + 0x40, v) || !(v & 0x4000)) {
            nl += (size_t)snprintf(note + nl, sizeof(note) - nl, " %04X:skip", id);
            continue;
        }
        const uint32_t w = v & ~0x4000u;
        if (!WrBytes(rec + 0x40, &w, 4)) {
            nl += (size_t)snprintf(note + nl, sizeof(note) - nl, " %04X:write-failed", id);
            continue;
        }
        g_unh[n++] = Unhide{rec + 0x40, v, w, id};
        nl += (size_t)snprintf(note + nl, sizeof(note) - nl, " %04X:%08X->%08X", id, v, w);
    }
    g_unhN.store(n);
    Log("Rematch: HiddenDuels: %d of 3 records un-hidden (+0x40 bit 0x4000, game data, never saved):%s", n, note);
    return n;
}
void UnhideRestore(const char* why) {
    const int n = g_unhN.exchange(0);
    if (!n) return;
    char note[200] = "";
    size_t nl = 0;
    for (int i = 0; i < n; ++i) {
        Unhide& u = g_unh[i];
        uint32_t cur = 0;
        Rd(u.addr, cur);
        const uint32_t back = cur == u.written ? u.orig : (cur | (u.orig & 0x4000));
        const bool ok = WrBytes(u.addr, &back, 4);
        nl += (size_t)snprintf(note + nl, sizeof(note) - nl, " %04X:%08X->%08X%s%s", u.id, cur, back, cur == u.written ? "" : "(changed by game)",
                               ok ? "" : "(WRITE FAILED)");
    }
    Log("Rematch: HiddenDuels restored (%s):%s", why, note);
}

// ---- scan (game thread) ----
void DoScan(const Snap& s) {
    uint64_t db = 0;
    if (!s.player || s.st[2] || !Rd(at::ClearDb(), db) || !db) {
        g_scanNote.store(!s.player || s.st[2] ? 1 : 2);
        g_scanGen.fetch_add(1);
        return;
    }
    int beaten = 0;
    for (size_t i = 0; i < g_rows.size() && i < (size_t)kMaxRows; ++i) {
        const Row& r = g_rows[i];
        if (r.route == rcore::kE || r.route == rcore::kX) {
            g_status[i].store(0);
            continue;
        }
        uint8_t c = 0;
        const bool ok = CallCleared(db, r.missionId, c);
        g_status[i].store(ok ? ((c & 1) ? 2 : 1) : 3);
        beaten += ok && (c & 1);
    }
    JourneyScan(db);
    g_scanNote.store(0);
    g_scanGen.fetch_add(1);
    Log("Rematch: scan: %d catalogue missions cleared on the current journey", beaten);
}

// ---- catalogue ----
bool ReadText(const std::wstring& p, std::string& out) {
    HANDLE h = CreateFileW(p.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    char buf[8192];
    DWORD got = 0;
    while (ReadFile(h, buf, sizeof(buf), &got, nullptr) && got) out.append(buf, got);
    CloseHandle(h);
    return true;
}
namespace {
std::wstring Beside(const wchar_t* key, const wchar_t* def) {
    wchar_t v[MAX_PATH] = {};
    GetPrivateProfileStringW(L"Rematch", key, def, v, MAX_PATH, IniPath());
    std::wstring p = v;
    if (p.find(L':') == std::wstring::npos && (p.empty() || (p[0] != L'\\' && p[0] != L'/'))) p = DataPath(p.c_str());
    return p;
}
}  // namespace

std::wstring ArenaPath() { return Beside(L"Arenas", L"Nioh3BossRematch_arenas.tsv"); }
// Prepare: the boss catalogue with its verified rows and arena points; false = no usable catalogue (rows cleared)
bool PrepareCatalogue(int& nv) {
    // the Bosses tool's catalogue; [Rematch] Catalog may name a file of the player's own (an old ini names the copy that was shipped until 2.0.28)
    wchar_t own[MAX_PATH] = {};
    GetPrivateProfileStringW(L"Rematch", L"Catalog", L"", own, MAX_PATH, IniPath());
    std::string text;
    const bool mine = own[0] && ReadText(Beside(L"Catalog", L""), text) && rcore::ParseCatalogue(text, g_rows, kMaxRows) > 0;
    Log("Rematch: boss catalogue from %ls", mine ? own : L"the Bosses tool");
    if (!mine && (!n3cat::CatalogueText(N3ToolCore(), text) || rcore::ParseCatalogue(text, g_rows, kMaxRows) <= 0)) {
        Log("Rematch: off - no boss catalogue from the Bosses tool");
        g_rows.clear();
        return false;
    }
    std::string vt;
    nv = 0;
    const std::wstring vpath = Beside(L"Verified", L"Nioh3BossRematch_verified.tsv");
    if (ReadText(vpath, vt)) nv = rcore::ApplyVerified(vt, g_rows);
    std::string at;
    int na = 0;
    if (ReadText(ArenaPath(), at)) na = rcore::ApplyArenas(at, g_rows);
    if (na) Log("Rematch: %d rows take their arena point from %ls (captured)", na, ArenaPath().c_str());
    {  // ally #8093: rows still without an arena point fall back to the arena table the in-place swap uses, from the Trips tool
        const int nt = n3cat::FillArenaPoints(BrTrips(), g_rows);
        Log("Rematch: %d rows without an arena point take it from the Trips tool's arena list%s", nt, nt ? "" : " (no list: they have no Fight now in the arena)");
    }
    return true;
}
const char* NameForPlacement(uint32_t id) {
    if (!id) return "";
    for (size_t i = 0; i < g_rows.size(); ++i)
        if (g_rows[i].placement == id && g_rows[i].name[0]) return g_rows[i].name;
    return "";
}

// ---- what other files may read ----
const std::vector<Row>& Rows() { return g_rows; }
const std::atomic<uint8_t>* RowStatus() { return g_status; }
uint32_t ScanGen() { return g_scanGen.load(); }
}  // namespace rematch
}  // namespace addon
