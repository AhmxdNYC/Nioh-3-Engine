// rm_level.cpp - the Journey (difficulty) of a Boss Match and Level Sync: read, pick, write before the mission load.
#include "rm_level.h"
#include "rm_say.h"
#include "rm_start.h"
#include "rm_rows.h"
#include "rm_attempt.h"
#include "rm_calls.h"
#include "rm_fight.h"

namespace addon {
namespace rematch {
namespace {
// ---- Boss Match difficulty (first made by Zack7214; rules in journey_calc.h) ----
// MissionRequestById's second argument is the Journey the mission runs on; the way home goes back to the Journey you came from, the
// game's own way. The choice is not saved: every game start begins with your current Journey.
std::atomic<int> g_mjPick{0};             // menu: 0 = the Journey you are on (nothing changes), 1..4 = that Journey
}  // namespace
void JourneyPick(int v) { g_mjPick.store(v); }
namespace {
std::atomic<int> g_mjCur{0}, g_mjMax{0};  // game thread: the Journey you are on, the highest unlocked one (0 = not known)
}  // namespace
bool CallClearedJ(uint64_t db, uint32_t id, uint8_t j, uint8_t& out) {  // j 0 = the Journey you are on
    if (!j) return CallCleared(db, id, out);
    uint8_t sel = 0;
    uint64_t inner = 0;
    alignas(16) uint8_t hdr[16];
    if (!Rd(db, sel) || !Rd(db + 8, inner) || !journey::Header(sel, inner, j, hdr)) return false;
    return CallCleared((uint64_t)(uintptr_t)hdr, id, out);
}
namespace {
bool JourneyNow(uint8_t& cur, uint32_t& mode) {
    uint64_t g = 0, ms = 0;
    return Rd(at::MissionMgr(), g) && g && Rd(g + 8, ms) && ms && Rd(ms + 0x10, cur) && Rd(ms + 0x24, mode);
}
}  // namespace
void JourneyScan(uint64_t db) {  // game thread, read only: on the list scan, and again before a start on another Journey
    uint8_t cur = 0;
    uint32_t mode = 0;
    int clears[journey::kCount + 1] = {};
    if (!JourneyNow(cur, mode) || !journey::Valid(cur)) cur = 0;
    for (uint8_t j = 1; cur && j <= journey::kCount; ++j)
        for (size_t i = 0; i < Rows().size() && i < (size_t)kMaxRows; ++i) {
            const Row& r = Rows()[i];
            uint8_t c = 0;
            if (r.route == rcore::kE || r.route == rcore::kX || !r.missionId) continue;
            if (CallClearedJ(db, r.missionId, j, c) && (c & 1)) ++clears[j];
        }
    const int mx = journey::Highest(cur, clears);
    if (mx != g_mjMax.load() || cur != g_mjCur.load())
        Log("Rematch: Journey %u (%s); missions cleared per Journey %d / %d / %d / %d -> unlocked up to %s", cur, journey::Name(cur), clears[1],
            clears[2], clears[3], clears[4], mx ? journey::Name(mx) : "unknown");
    g_mjCur.store(cur);
    g_mjMax.store(mx);
}
namespace {
// ---- Level sync (GH #130): Boss Match choice Off / On, written once before MissionRequestById ----
// Battle Scroll confirm (MissionReplayMenu_Decide) stores the flag after its request and before the load.
// Choice 0 ("Begin") does not clear a leftover 1, so this write runs for 0 and for 1.
// The level clamp does not rerun for a fight that is already loaded, so the menu does not write mid-fight.
// kLvSyncStore is the confirm's mov rax,[rip+g_ClearDb]; mov rcx,[rax+obj]; mov [rcx+disp],r13b.
// The global and the field displacement are read from that pattern. A miss logs once and leaves the byte alone.
constexpr uint32_t kLvSyncStore = 0xF203FF;
std::atomic<int> g_lvSyncWant{-1};   // menu choice ([Rematch] LevelSync): 0 off, 1 on; -1 = not read yet
std::atomic<bool> g_lvSyncOwn{false}; // a Boss Match request we wrote is still the running mission
bool g_lvSyncWrote = false;          // we wrote a 1 for this request
struct LvSyncSite {
    bool tried = false, ok = false;
    uint32_t clear = 0;
    int objOff = 0;
    int32_t disp = 0;
};
LvSyncSite g_lvSyncSite;
void LvSyncMiss() {
    static bool logged = false;
    if (!logged) { logged = true; Log("Rematch: level sync pattern missing, byte left alone"); }
}
bool LvSyncSiteOk() {
    if (g_lvSyncSite.tried) return g_lvSyncSite.ok;
    if (!g_img.base || !gamerva::g_resolve) return false;
    g_lvSyncSite.tried = true;
    // g_resolve is keyed by the v2.02 RVA. Grva() on another build returns that same relocated RVA.
    const uint32_t store = gamerva::g_resolve(kLvSyncStore);
    const uint32_t clear = gamerva::g_resolve(kClearDbGlobal);
    uint8_t b[18] = {};
    if (!store || store != Grva(kLvSyncStore) || !clear || clear != Grva(kClearDbGlobal) ||
        !Copy(b, GameAt(Grva(kLvSyncStore)), sizeof b) || b[0] != 0x48 || b[1] != 0x8B || b[2] != 0x05 ||
        b[7] != 0x48 || b[8] != 0x8B || b[9] != 0x48 || b[11] != 0x44 || b[12] != 0x88 || (b[13] & 0xC7) != 0x81) {
        LvSyncMiss();
        return false;
    }
    int32_t rip = 0, disp = 0;
    memcpy(&rip, b + 3, 4);
    memcpy(&disp, b + 14, 4);
    const uint32_t tgt = store + 7u + (uint32_t)rip;
    if (tgt != clear || b[10] <= 0 || disp <= 0 || disp > 0x2000) { LvSyncMiss(); return false; }
    g_lvSyncSite.ok = true;
    g_lvSyncSite.clear = clear;
    g_lvSyncSite.objOff = b[10];
    g_lvSyncSite.disp = disp;
    return true;
}
uint64_t LvSyncAddr() {
    if (!LvSyncSiteOk()) return 0;
    uint64_t g = 0, o = 0;
    if (!Rd(g_img.base + g_lvSyncSite.clear, g) || !g || !Rd(g + g_lvSyncSite.objOff, o) || !o) return 0;
    return o + (uint32_t)g_lvSyncSite.disp;
}
}  // namespace
bool LvSyncSupported() { return LvSyncSiteOk(); }
namespace {
int LvSyncRead() {
    uint8_t v = 0;
    const uint64_t a = LvSyncAddr();
    return a && Rd(a, v) ? (int)v : -1;
}
bool LvSyncWrite(uint8_t v, const char* why) {  // game thread
    const uint64_t a = LvSyncAddr();
    if (!a || !WrBytes(a, &v, 1)) {
        if (!g_lvSyncSite.ok) return false;  // pattern miss already logged
        Log("Rematch: level sync %s NOT written (%s): flag unreadable", v ? "ON" : "OFF", why);
        return false;
    }
    if (v) g_lvSyncWrote = true;
    Log("Rematch: level sync %s (%s)", v ? "ON" : "OFF", why);
    return true;
}
}  // namespace
int LvSyncWant() {
    int v = g_lvSyncWant.load();
    if (v < 0) { v = IniInt(L"Rematch", L"LevelSync", 0) ? 1 : 0; g_lvSyncWant.store(v); }
    return v;
}
namespace {
DWORD WINAPI LvSyncSaveThread(void* p) {
    const wchar_t* ini = IniPath();
    if (ini && ini[0]) WritePrivateProfileStringW(L"Rematch", L"LevelSync", p ? L"1" : L"0", ini);
    return 0;
}
// human 2026-12-09/10: Level Sync changed during a fight must apply to that fight, without a reload (human 2026-12-10: "flip it on/off without
// resetting the whole fight"). The game has its own live path (RE 2026-12-10, v2.02): every update 550750 compares (sync active 550938,
// three level values) with its cache at [ctx+0x1688] and on a change sets the stat refresh byte [[4745348]+0x140E] = 1; 5BD630 then
// recomputes every character's stats (376C6C on each status object) and clears it. So a toggle in a solo mission writes the flag now
// (game thread, LvSyncTick) and also sets that refresh byte (only when the watcher's own bytes at 5507AB prove the address).
std::atomic<int> g_lvApply{-1};  // menu -> game thread: write this value now (-1 none)
bool LvSyncApplyLive(int v);     // defined after the native gate helpers
}  // namespace
// The flag the game has differs from the menu choice: an in-place arena swap (no mission load) would keep the old sync, so load instead.
bool LvSyncNeedsLoad() {
    if (!LvSyncSupported()) return false;
    const int cur = LvSyncRead();
    return cur >= 0 && cur != LvSyncWant();
}
void LvSyncToggle(int dir) {  // menu: A flips, Right on, Left off. Saved. Applies at a mission load; during a Boss Match the fight reloads.
    const int old = LvSyncWant();
    const int v = dir ? (dir > 0 ? 1 : 0) : !old;
    g_lvSyncWant.store(v);
    if (HANDLE h = CreateThread(nullptr, 0, LvSyncSaveThread, v ? (void*)1 : nullptr, 0, nullptr)) CloseHandle(h);
    const bool live = v != old && LvSyncApplyLive(v);
    Log("Rematch: menu Level Sync -> %s (%s)", v ? "On" : "Off", live ? "applied to the running fight now" : "applies at the next Boss Match load");
}
void LvSyncBegin(const char* why) {  // game thread, immediately before MissionRequestById. Writes 0 and 1.
    g_lvSyncOwn.store(true);
    g_lvSyncWrote = false;
    LvSyncWrite((uint8_t)LvSyncWant(), why);
}
// The Journey this start runs on: 0 = the one you are on. Everything is read again here: another save may have been loaded since the menu.
const char* ExecDirectJourney(const Row& r, uint8_t& use) {
    use = 0;
    const int pick = g_mjPick.load();
    if (!pick) return nullptr;
    uint8_t cur = 0;
    uint32_t mode = 0;
    uint64_t db = 0;
    if (!JourneyNow(cur, mode)) return "Boss Match difficulty: your Journey could not be read; nothing started";
    if (pick == cur) return nullptr;
    if (!Rd(at::ClearDb(), db) || !db) return "Boss Match difficulty: the cleared missions could not be read; nothing started";
    JourneyScan(db);
    const int era = MissionEra(r.missionId);
    if (const char* why = journey::Refusal(pick, g_mjMax.load(), mode, era, OwnsDlcBit(8), OwnsDlcBit(9))) return why;
    use = (uint8_t)pick;
    Log("Rematch: %s: Boss Match difficulty %s (you are on %s, era %d, mode %u)", r.id, journey::Name(pick), journey::Name(cur), era, mode);
    return nullptr;
}
namespace {
bool LvSyncApplyLive(int v) {  // menu side: queue the write for the game thread (LvSyncTick)
    const Snap s = ReadSnap();
    const bool solo = s.onlineOk && !s.online;
    if (!LvSyncSupported() || !solo || !s.msOk || !s.ms28 || s.st[2] || !s.player) {
        Log("Rematch: Level Sync %s: not applied live (%s)", v ? "On" : "Off", !LvSyncSupported() ? "flag not found" : !solo ? "online or unknown session" : "no solo mission running");
        return false;
    }
    g_lvApply.store(v);
    ToastF(cWhite, 5000, "Level Sync %s: applied to this fight", v ? "On" : "Off");
    return true;
}

// Level sync upkeep: no mid-fight rewrite. The level clamp does not rerun for a fight that is already loaded.
// When the match ends outside a mission, a 1 we wrote is put back to 0 so the next non-mod load is not stuck on.
// The game's stat refresh byte: [[G 4745348]+0x140E], proven from the watcher's own bytes at 5507AB (mov rcx,[rip+G]; test rcx,rcx; jz;
// mov byte [rcx+140E],1). 0 = not proven (another game build): the watcher alone then has to see the change.
uint64_t LvSyncDirtyAddr() {
    static int ok = -1; static uint64_t glob = 0; static uint32_t off = 0;
    if (ok < 0) {
        ok = 0; uint8_t b[19] = {};
        const uint32_t at = Grva(0x5507AB);
        uint32_t disp = 0;
        if (at && Copy(b, g_img.base + at, sizeof b) && b[0] == 0x48 && b[1] == 0x8B && b[2] == 0x0D && b[7] == 0x48 && b[8] == 0x85 && b[9] == 0xC9 &&
            b[10] == 0x74 && b[11] == 0x07 && b[12] == 0xC6 && b[13] == 0x81 && b[18] == 1 &&
            (memcpy(&disp, b + 14, 4), disp >= 0x1000u && disp < 0x4000u)) {
            int32_t d = 0; memcpy(&d, b + 3, 4); glob = g_img.base + at + 7 + d; off = disp; ok = 1;
            Log("Rematch: level sync live: stat refresh byte proven (global +%X, off +0x%X)", (unsigned)(glob - g_img.base), off);
        } else Log("Rematch: level sync live: stat refresh site not proven at +%X; only the game's own watcher will refresh", at);
    }
    uint64_t o = 0;
    return ok == 1 && Rd(glob, o) && o ? o + off : 0;
}
}  // namespace
void LvSyncWriteLive(int v, const char* why) {  // game thread
    if (!LvSyncWrite((uint8_t)v, why)) return;
    g_lvSyncOwn.store(true);  // the match-end reset covers a 1 written here too
    if (const uint64_t d = LvSyncDirtyAddr()) { const uint8_t one = 1; WrBytes(d, &one, 1); }
}
void LvSyncTick(const Snap& s, ULONGLONG t) {
    static ULONGLONG chk1 = 0, chk2 = 0;
    const int ap = g_lvApply.exchange(-1);
    if (ap >= 0) {
        const bool solo = s.onlineOk && !s.online;
        if (solo && s.msOk && s.ms28 && !s.st[2] && s.player) { LvSyncWriteLive(ap, "menu, live in the running fight"); chk1 = t + 300; chk2 = t + 1500; }
        else Log("Rematch: Level Sync live write dropped (the mission changed before the game thread ran)");
    }
    if ((chk1 && t >= chk1) || (chk2 && t >= chk2)) {  // human 2026-12-10 test: does the game keep the flag and consume the refresh byte?
        const uint64_t d = LvSyncDirtyAddr(); uint8_t db = 0xFF; if (d) Rd(d, db);
        Log("Rematch: level sync live check +%s: flag %d (menu %d), stat refresh byte %d (0 = the game refreshed)", chk1 && t >= chk1 ? "0.3 s" : "1.5 s", LvSyncRead(), LvSyncWant(), (int)db);
        if (chk1 && t >= chk1) chk1 = 0; else chk2 = 0;
    }
    if (!g_lvSyncOwn.load()) return;
    static ULONGLONG nx = 0;
    if (t < nx) return;
    nx = t + 250;
    const bool live = StateNow() != kIdle;
    const bool solo = s.onlineOk && !s.online;
    if (live && solo) return;
    g_lvSyncOwn.store(false);
    if (g_lvSyncWrote && LvSyncRead() == 1 && (!solo || !s.ms28)) LvSyncWrite(0, !solo ? "online session: Boss Match sync removed" : "Boss Match ended");
    g_lvSyncWrote = false;
}

// ---- what other files may read ----
int JourneyPicked() { return g_mjPick.load(); }
int JourneyCur() { return g_mjCur.load(); }
int JourneyMax() { return g_mjMax.load(); }
}  // namespace rematch
}  // namespace addon
