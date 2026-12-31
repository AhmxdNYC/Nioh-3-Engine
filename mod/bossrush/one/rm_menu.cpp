// rm_menu.cpp - the menu's model: pages, what A / B / Left / Right do, the settings store.
#include "rm_menu.h"
#include "host.h"
#include "rm_say.h"
#include "rm_start.h"
#include "rm_rows.h"
#include "rm_attempt.h"
#include "rm_level.h"
#include "rm_waves.h"
#include "rm_fight.h"
#include "rm_scroll.h"
#include "rm_cover.h"
#include "rm_again.h"
#include "rm_arena.h"
#include "rm_reach.h"
#include "../../common/page_kit_calc.h"
#include "../../common/leave_row.h"
#include "../../common/fight_options.h"
#include "rm_menu_rows.h"
#include "rematch.h"
#include "native_entry_waves_gen.h"

namespace addon {
namespace rematch {
namespace {
void SaveUiSettings(); // page-default dispatch is defined before the persistence worker
bool g_hostedUiAction=false;

// ---- UI model (UI thread; snapshots / atomics from the game thread only) ----
int g_sel = 0, g_confirm = -9;  // g_sel = the page's row
setting_ui::Store<kConfigN> g_configValues;
}  // namespace
#include "menu/owned_rows.h"  // the rows whose value another mod keeps
namespace {
menu_nav::Trail<> g_uiPages;
int g_uiBoss = -1;
int g_listStop = 0;  // 0 = All. Stays until the game restarts (pc2 #74482). Closing the menu does not put it back on All.
rcore::ListCycle g_listCycle;
char g_msg[256] = "";  // pc #99125: 160 cut the RB24D confirm + WARNING text
}  // namespace
bool RowStaged(int row, uint16_t* n, uint16_t* thou, uint32_t* place) {
    if (row < 0 || (size_t)row >= Rows().size()) return false;
    uint16_t nn = 0;
    if (!NativeEntryWaves(Rows()[(size_t)row].missionId, &nn) || nn < 2) return false;
    if (n) *n = nn;
    if (thou || place) NativeEntryWaveFinal(Rows()[(size_t)row].missionId, thou, place);
    return true;
}
bool LeaveArenaOffered() { return (fight::g_active || StaleBossMode()) && !ReadSnap().ms28 && BrTripsReturnOffered(); }
int LeaveArena(const char* src) {
    const int rc = BrTripsLeaveArena();
    if (rc > 0) { fight::ForceEnd(src); StaleBossModeOver(); }
    Log("Rematch: leave arena (%s) -> %d", src, rc);
    return rc;
}
namespace {
void TierStep(int dir) {  // of One boss alone: a run has its own (host.h)
    HostTierStep(dir);
    if (const char* why = HostTierWhy()) snprintf(g_msg, sizeof g_msg, "Difficulty: %s. Not used now: %s.", HostTierName(), why);
    else snprintf(g_msg, sizeof g_msg, "Difficulty: %s.%s", HostTierName(), fight::g_active ? " It counts in this fight from now on; its time is not a record." : "");
}
void JourneyStep(int dir) {
    if (Live()) ScanWant();  // the next scan reads the Journeys again
    const int mx = JourneyMax(), cur = JourneyCur();
    if (!mx) {
        JourneyPick(0);
        snprintf(g_msg, sizeof g_msg, "Your Journeys are not read yet. Load your save, then try again.");
        return;
    }
    const int v = journey::Step(JourneyPicked(), dir, cur, mx);
    JourneyPick(v);
    Log("Rematch: menu Journey -> %s (on %s, unlocked up to %s)", journey::Name(v), journey::Name(cur), journey::Name(mx));
    if (v) snprintf(g_msg, sizeof g_msg, "One boss now starts on %s. Start it outside a mission. The way home returns you to %s.", journey::Name(v), journey::Name(cur));
    else if (mx == 1) snprintf(g_msg, sizeof g_msg, "This save has no other Journey unlocked yet.");
    else snprintf(g_msg, sizeof g_msg, "One boss starts on the Journey you are on (%s).", journey::Name(cur));
}
}  // namespace
int GateMode() { return NativeGateMission() || WavesGateNow() || ReachOverRow() >= 0 ? 1 : 0; }  // 1 = one of our fights owns this end gate
namespace {
// M11 (#159620): open a child page with the cursor on its first row and no message or pending confirm
void EnterPage(int page) { g_uiPages.Enter(page, g_sel); g_sel = 0; g_msg[0] = 0; g_confirm = -9; }
}  // namespace
// human #94922: a catalogue warning (known live problem) goes in front of that row's footer. Data-driven, any row.
void WarnFooter(char* footer, size_t nf, int row) {
    if (!footer || !nf || row < 0 || (size_t)row >= Rows().size() || !Rows()[(size_t)row].warning[0]) return;
    char tmp[512];
    snprintf(tmp, sizeof(tmp), "WARNING: %s %s", Rows()[(size_t)row].warning, footer);
    snprintf(footer, nf, "%s", tmp);
}
static_assert(kItFight == 0x10000, "Fight now id base matches FightNowItemId");
const char* DlcLockForItem(int item) {
    int row = -1;
    if (item >= kItShrine && item < kItShrine + kMaxRows) row = item - kItShrine;
    else if (item >= kItFight && item < kItFight + kMaxRows) row = item - kItFight;
    else if (item >= 0 && item < kItFight && (size_t)item < Rows().size()) row = item;
    return row < 0 ? nullptr : DlcLockForRow(row);
}
int& ListStopRef() { return g_listStop; }
void EnsureListCycle() {
    rcore::BuildListCycle(Rows(), g_listCycle, Config().showAll, true);
    const int n = g_listCycle.Stops();
    int& stop = ListStopRef();
    if (stop < 0 || stop >= n) stop = 0;
}
const char* ListFilterLabel() {
    EnsureListCycle();
    return g_listCycle.Label(ListStopRef());
}
bool RowInCurrentList(const Row& r) {
    const int stop = ListStopRef();
    return rcore::RowInListStop(r, g_listCycle, stop, g_listCycle.Kind(stop) == 4 && FavHas(r.id));
}
namespace {
bool FavChange(int item, int dir) {  // true = this was a list row. Right marks, Left unmarks.
    const int row = FavRowOfItem(item);
    if (row < 0 || !dir) return false;
    const Row& r = Rows()[(size_t)row];
    g_confirm = -9;
    snprintf(g_msg, sizeof g_msg, "%s", FavSet(r.id, r.name, dir).c_str());
    return true;
}
#include "trip_label_send.h"              // the next trip's loading-screen label -> the Trips tool's label()
}  // namespace

#include "menu/page_defaults_menu.h"
namespace {
// Shared final front-end gate for manual hosted confirmation and the opt-in
// local test dispatcher. UI-worker only; native work still requires Present ACK.
bool BeginHostedFight(int row,uint64_t* token,char* reason,size_t n) {
    const char* why=nullptr;
    if(!Live())why="One boss is unavailable";
    else if(row<0||(size_t)row>=Rows().size())why="unknown exact row";
    else if((why=Gates(ReadSnap(),true))!=nullptr){}
    else why=CanMatchArena(row);  // unbeaten bosses too: the progress guard decides
    if(why){snprintf(reason,n,"%s",why);return false;}
    if(!CoverBegin(row,token)){snprintf(reason,n,"transition unavailable or already active");return false;}
    snprintf(reason,n,"awaiting actual covered Present");return true;
}
}  // namespace
bool UiTestFight(const char* id,uint64_t& token,char* reason,size_t n) {
    token=0;
    int row=-1;for(size_t i=0;i<Rows().size();++i)if(!strcmp(Rows()[i].id,id)){row=(int)i;break;}
    if(!BeginHostedFight(row,&token,reason,n))return false;
    g_uiPages.page=uActions;g_uiBoss=row;g_sel=0;g_confirm=-9;
    snprintf(g_msg,sizeof(g_msg),"Preparing Fight now...");return true;
}
bool UiActHosted(){g_hostedUiAction=true;const bool result=UiAct();g_hostedUiAction=false;return result;}

std::atomic<int> g_configSaveState{0};  // 1 writing, 2 saved, 3 failed
namespace {
std::atomic<DWORD> g_configSaveError{0};
struct ConfigSaveJob { std::wstring ini; std::vector<std::wstring> entries; };
DWORD WINAPI SaveConfigThread(void* param) {
    ConfigSaveJob* job = static_cast<ConfigSaveJob*>(param);
    DWORD error = 0;
    for (size_t i = 0; i < job->entries.size(); i += 3)
        if (!WritePrivateProfileStringW(job->entries[i].c_str(), job->entries[i + 1].c_str(), job->entries[i + 2].c_str(), job->ini.c_str()))
            error = GetLastError() ? GetLastError() : ERROR_WRITE_FAULT;
    if (!WritePrivateProfileStringW(nullptr, nullptr, nullptr, job->ini.c_str()))
        error = GetLastError() ? GetLastError() : ERROR_WRITE_FAULT;
    delete job;
    g_configSaveError.store(error);
    g_configSaveState.store(error ? 3 : 2);
    return 0;
}
}  // namespace
// B8: the value of each settings row when this session started (the first Load): a startup preference that differs from it is
// "changed, restart to apply" even after the rows are re-read at a menu open (UiOpen)
std::string g_configBoot[kConfigN];
namespace {
bool g_configBootSet = false;
// B8 + B4 (audit M1): re-read the settings rows from the ini. With B4's Store::Reload (settings/store.h) rows that hold an unsaved
// in-game edit keep it and every other row takes the file's value; before B4, a plain Load (callers make sure no save is pending).
template <class S> auto ConfigReload(S& st, int) -> decltype(st.Reload(kConfigSettings, (const wchar_t*)nullptr), void()) { st.Reload(kConfigSettings, IniPath()); }
template <class S> void ConfigReload(S& st, long) { st.Load(kConfigSettings, IniPath()); }
ULONGLONG ConfigIniStamp() {
    WIN32_FILE_ATTRIBUTE_DATA d;
    const wchar_t* ini = IniPath();
    if (!ini || !ini[0] || !GetFileAttributesExW(ini, GetFileExInfoStandard, &d)) return 0;
    return ((ULONGLONG)d.ftLastWriteTime.dwHighDateTime << 32) | d.ftLastWriteTime.dwLowDateTime;
}
ULONGLONG g_configStamp = 0;
}  // namespace
void UiSettingsPrepare() {
    if (!g_configBootSet) g_configValues.Load(kConfigSettings, IniPath());
    else {
        ConfigReload(g_configValues, 0);
        // B5/B8 (audit M27): Mod Forge lists the live flags as "applies live"; an edit made while the menu was closed takes effect
        // at this re-read (menu open), not only when the menu is open during the edit (UiFill's once-a-second check).
        for (int i = 0; i < kConfigN; ++i) ApplyLiveSetting(i, false);
    }
    OwnedRead();
    g_configStamp = ConfigIniStamp();
    if (!g_configBootSet) { g_configBootSet = true; for (int i = 0; i < kConfigN; ++i) g_configBoot[i] = g_configValues.values[(size_t)i].text; }
}
namespace {
bool g_configSavePending = false;  // user #13197 auto-save: an edit made while a write was running is written once that write ends (UiFill)
void SaveUiSettings() {
    if (g_configSaveState.load() == 1) { g_configSavePending = true; return; }
    g_configSavePending = false;
    const wchar_t* ini = IniPath();
    if (!ini || !ini[0]) return;  // no ini (offline harness): edits stay in this menu
    ConfigSaveJob* job = new (std::nothrow) ConfigSaveJob;
    if (!job) { snprintf(g_msg, sizeof(g_msg), "Save failed: no memory. Preferences remain in this menu."); return; }
    job->ini = ini;
    g_configValues.Save(kConfigSettings, [&](const wchar_t* section, const wchar_t* key, const std::wstring& value) {
        job->entries.push_back(section); job->entries.push_back(key); job->entries.push_back(value);
    });
    if (job->entries.empty()) { delete job; snprintf(g_msg, sizeof(g_msg), "No edited startup preferences to save."); return; }
    g_configSaveError.store(0); g_configSaveState.store(1);
    if (HANDLE thread = CreateThread(nullptr, 0, SaveConfigThread, job, 0, nullptr)) {
        CloseHandle(thread);
    } else {
        g_configSaveError.store(GetLastError()); g_configSaveState.store(3); delete job;
    }
}
void CycleListFilter(int dir) {
    static int before[kMaxRows + 4];
    const int n0 = Items(before, kMaxRows + 4);
    int anchor = kItListFilter;
    if (g_sel >= 0 && g_sel < n0) anchor = before[g_sel];
    EnsureListCycle();
    const int nstop = g_listCycle.Stops();
    if (nstop < 1) return;
    int& stop = ListStopRef();
    stop += dir < 0 ? -1 : 1;
    if (stop >= nstop) stop = 0;
    if (stop < 0) stop = nstop - 1;
    const int n1 = Items(before, kMaxRows + 4);
    g_sel = rcore::KeepVisibleSel(before, n1, g_sel, anchor);
    g_confirm = -9;
    g_msg[0] = 0;
    Log("Rematch: boss list filter -> %s", ListFilterLabel());
}
uint64_t NavNowMs() { return GetTickCount64(); }
// UiChange helpers (split #161686)
static __forceinline bool UiChangeToggles(int item, int dir) {
    if (item == kItLevelSync) { LvSyncToggle(dir); return true; }
    if (item == kItTier) { TierStep(dir); return true; }
    if (item == kItGateStart) { GateStartToggle(); return true; }
    if (item == kItJourney) { JourneyStep(dir); return true; }
    if (item == fightopt::kItOpen) { if (!dir) { g_uiPages.Enter(fightopt::kPage, g_sel); g_sel = 0; g_confirm = -9; g_msg[0] = 0; } return true; }
    if (FightChange(item, dir, g_msg, sizeof g_msg)) { if (const int s = fightopt::CursorWish(); s >= 0) g_sel = s; return true; }
    return false;
}
}  // namespace
void UiChange(int dir) {
    static int items[kMaxRows + 4];
    const int n = Items(items, kMaxRows + 4);
    if (!n) return;
    if (g_sel >= n) g_sel = n - 1;
    const int item = items[g_sel];
    static rcore::FavHoldGuard favHold;  // #89941: a held Left must not walk down the Favorites list removing each row
    const uint64_t now = NavNowMs();
    if (dir && favHold.Swallow(now, item)) return;
    if (item == kItListFilter) { CycleListFilter(dir); return; }
    if (item == kItStagedStart) {
        StagedFinalSet(dir == 0 ? !StagedFinal() : dir > 0);
        g_msg[0] = 0;
        Log("Rematch: staged start -> %s", StagedFinal() ? "final" : "full");
        return;
    }
    if (item >= N3_RESET_ROW) return;  // A only
    if (FavChange(item, dir)) {
        const int count = Items(items, kMaxRows + 4);
        g_sel = rcore::KeepVisibleSel(items, count, g_sel, item); // follow the same row after promotion/demotion
        if (g_sel >= count || items[g_sel] != item)  // the row left this list: guard the row the cursor landed on
            favHold.Lock(now, count > 0 ? items[g_sel >= count ? count - 1 : g_sel] : 0);
        return;
    }
    if (UiChangeToggles(item, dir)) return;
    if (item > kItSettingBase) return;
    const int index = kItSettingBase - item;
    if (index >= 0 && index < kConfigN && OwnedRow(index)) {
        std::string next;
        const auto& d = kConfigSettings[index];
        if (setting_ui::Next(d, g_configValues.values[(size_t)index].text, dir, next) && OwnedSet(index, next))
            snprintf(g_msg, sizeof(g_msg), "%s: saved automatically. Applies after a restart; current session unchanged.", d.label);
        return;
    }
    if (index >= 0 && index < kConfigN && !brmenu::RemovedSwitch(kConfigSettings[index].section, kConfigSettings[index].key) &&
        g_configValues.Change(kConfigSettings, (size_t)index, dir)) {
        const auto& d = kConfigSettings[index];
        if (ApplyLiveSetting(index)) snprintf(g_msg, sizeof(g_msg), "[%s] %s: saved and applied now.", d.section, d.key);
        else snprintf(g_msg, sizeof(g_msg), "[%s] %s: saved automatically. Applies after a restart; current session unchanged.", d.section, d.key);
        SaveUiSettings();  // user #13197: no Save row, every edit is written at once
    }
}
namespace {
// #79226: what each hosted tab (1=Boss Matches, 2=Practice, 3=Player, 4=Style Meter, 5=Soul Cores, 6=Extra Weapons) looked like when it was left,
// so LB / RB back to it restores the page trail, the row, the boss and the list filters. Saved at the top of every UiOpen.
struct TabMemo { bool valid = false; menu_nav::Trail<> pages; int sel = 0, uiBoss = -1, listStop = 0; };
TabMemo g_tabMemo[8];
int TabOfPages(const menu_nav::Trail<>& t) {
    const int base = t.depth ? t.pages[0] : t.page;
    return base == uRematch ? 1 : 0;
}
void RememberTab() {
    const int tab = TabOfPages(g_uiPages);
    if (!tab) return;
    TabMemo& m = g_tabMemo[tab];
    m.valid = true; m.pages = g_uiPages; m.sel = g_sel; m.uiBoss = g_uiBoss;
    m.listStop = g_listStop;
}
}  // namespace
void UiOpen() {
    RememberTab();
    g_uiPages.Reset();
    g_uiBoss = -1;
    g_sel = 0;  // pc2 #74482: g_listStop stays across a close. It is 0 only when the game starts.
    g_confirm = -9;
    g_msg[0] = 0;
    if (Live()) ScanWant();
    // B8 (audit M1): the settings rows are re-read from the ini at every open, so a Mod Forge edit made meanwhile shows here and is never
    // written back over by a later in-game edit (a fresh Load also clears every row's 'changed'). Not while an in-game save is running.
    if (g_configSaveState.load() != 1 && !g_configSavePending) UiSettingsPrepare();
}
void UiGatePage() {  // user #13529: the gate page is a base page (no add-on root behind it): Back returns to the host's first page
    UiOpen();
    g_uiPages.page = uGate;
    g_sel = 0;
}
void UiOpenAt(int which, bool resume) {  // host first page -> Boss (1); the other tabs belong to other mods
    const int keep = g_listStop;
    const int page = g_uiPages.page;
    UiOpen();
    if (page != 0) g_listStop = keep;  // leaving and returning to the Boss tab keeps All / Multi / era / Scrolls
    g_uiPages.page = uRematch;
    if (resume && which >= 1 && which <= 7 && g_tabMemo[which].valid) {
        const TabMemo& m = g_tabMemo[which];
        g_uiPages = m.pages; g_sel = m.sel; g_uiBoss = m.uiBoss;
        g_listStop = m.listStop;
    }
}
void UiMove(int dir) {
    static int it[kMaxRows + 4];
    const int n = Items(it, kMaxRows + 4);
    g_sel = pk_move(g_sel, dir, n);  // the rule every page of ours has
    g_confirm = -9;
    g_msg[0] = 0;
}
// Native route readiness and protection, not save progress, decide the action.
const char* CanMatchArena(int row) {
    if (row < 0 || (size_t)row >= Rows().size()) return "boss row unavailable";
    if (const char* why = CanArena(row)) return why;
    if (RowStatus()[(size_t)row].load() != 2 && !ClearGuardOk()) return "progress protection unavailable";
    return nullptr;
}
namespace {
bool StartScrollRecord(int row, int item) {
    if (const char* why = Gates(ReadSnap(), true)) { snprintf(g_msg, sizeof(g_msg), "Not now: %s.", why); return false; }
    if (row < 0 || (size_t)row >= Rows().size() || Rows()[(size_t)row].route != rcore::kE) return false;
    if (const char* why = CanFight(row)) { snprintf(g_msg, sizeof(g_msg), "%s", why); return false; }
    if (g_confirm != item) {
        g_confirm = item;
        snprintf(g_msg, sizeof(g_msg), "Start %s? No item used. A confirm / B back.", Rows()[(size_t)row].name);
        return false;
    }
    g_confirm = -9;
    Post(kReqEmaki, row, "the menu");
    ToastF(cWhite, 6000, "%s...", Rows()[(size_t)row].name);
    return true;
}
// ActBossRoute helpers (split #162669)
static __forceinline void ActRouteConfirmText(bool arena, int row) {
    snprintf(g_msg, sizeof(g_msg), arena ? "Fight %s now in its arena? A confirm / B back. Solo only." : "Start at the shrine before %s? A confirm / B back. Solo only.", Rows()[(size_t)row].name);
    if (!arena && GateStartNow(row)) snprintf(g_msg, sizeof(g_msg), "Start before the gate of %s? A confirm / B back. Solo only.", Rows()[(size_t)row].name);
    if (Rows()[(size_t)row].warning[0]) {  // human #94922: say the known problem before the player confirms
        const size_t used = strlen(g_msg);
        snprintf(g_msg + used, sizeof(g_msg) - used, " WARNING: %s", Rows()[(size_t)row].warning);
    }
}
// a boss without a mission (rm_reach.h): the Trips tool saves, brings the player there and back, and has its own loading screen
bool ActReachRoute(int item, int row, const char* unavailable) {
    const Row& r = Rows()[(size_t)row];
    if (unavailable) { snprintf(g_msg, sizeof(g_msg), "%s", unavailable); return false; }
    if (g_confirm != item) {
        g_confirm = item;
        snprintf(g_msg, sizeof(g_msg), "Fight %s now? %s A confirm / B back. Solo only.", r.name, r.reason);
        return false;
    }
    g_confirm = -9;
    Post(kReqFight, row, "the menu");
    ToastF(cWhite, 6000, "On the way to %s...", r.name);
    return true;
}
bool ActBossRoute(int item) {
    if (const char* why = Gates(ReadSnap(), true)) { snprintf(g_msg, sizeof(g_msg), "Not now: %s.", why); return false; }
    const bool arena = item < kItShrine;
    const int row = item - (arena ? kItFight : kItShrine);
    if (row < 0 || (size_t)row >= Rows().size()) return false;
    if (const char* dlc = DlcLockForRow(row)) { snprintf(g_msg, sizeof(g_msg), "%s", dlc); g_confirm = -9; return false; }
    if (Rows()[(size_t)row].route == rcore::kE) {
        snprintf(g_msg, sizeof(g_msg), "A Picture Scroll has no boss arena.");
        return false;
    }
    const char* unavailable = arena ? CanMatchArena(row) : CanShrine(row);
    if (ReachRow(row)) return ActReachRoute(item, row, unavailable);
    if (!arena && RowStatus()[(size_t)row].load() != 2) {
        snprintf(g_msg, sizeof(g_msg), "Use Fight now for an unbeaten boss; shrine replay requires a cleared mission."); return false;
    }
    if (unavailable) { snprintf(g_msg, sizeof(g_msg), "%s", unavailable); return false; }
    if (g_confirm != item) {
        g_confirm = item;
        ActRouteConfirmText(arena, row);
        return false;
    }
    g_confirm = -9;
    if (arena) TripLabelSend(N3TRIP_BOSS_MATCH, row, row, true);
    if (arena && g_hostedUiAction && CoverReady()) {  // under our own loading cover; where it does not work, the plain start below
        BeginHostedFight(row, nullptr, g_msg, sizeof(g_msg));
        return false;
    }
    Post(arena ? kReqFight : kReqShrine, row, "the menu");
    if (!arena && GateStartNow(row)) { ToastF(cWhite, 6000, "To the gate of %s...", Rows()[(size_t)row].name); return true; }
    ToastF(cWhite, 6000, arena ? "Into the fight with %s..." : "To the shrine before %s...", Rows()[(size_t)row].name);
    return true;
}
}  // namespace
namespace {
bool ScrollRowItem(int item, int& row, int& kind) {
    if (item >= kItFight && item < kItFight + kMaxRows) { row = item - kItFight; kind = 0; return true; }
    if (item >= kItShrine && item < kItShrine + kMaxRows) { row = item - kItShrine; kind = 1; return true; }
    return false;
}
bool ActScrollFight(int item) {
    if (const char* why = Gates(ReadSnap(), true)) { snprintf(g_msg, sizeof(g_msg), "Not now: %s.", why); return false; }
    int row = -1, kind = 0;
    if (!ScrollRowItem(item, row, kind) || row < 0 || (size_t)row >= Rows().size()) return false;
    if (kind != 0) {
        snprintf(g_msg, sizeof(g_msg), "This Picture Scroll starts with Fight now. It has no shrine.");
        return false;
    }
    return StartScrollRecord(row, item);
}
// ---- UiAct bodies (M12 #159740: split out of UiAct, same text) ----
// user #14309: Boss X page
// user #13164 / #13197 / #13223 / #13265 / #14267
static bool UiActRootOpen() {
    g_uiPages.Enter(uRematch, g_sel);
    g_sel = 0; g_confirm = -9; g_msg[0] = 0;
    return false;
}
// UiAct: if (item == kItLeaveArena)
static bool UiActLeaveArena() {
    const int rc = LeaveArena("menu");
    if (rc == 0) { snprintf(g_msg, sizeof(g_msg), "Leave arena needs the Trips tool. It is missing or too old."); return false; }
    ToastF(cWhite, 6000, "Boss mode ended. Open the map and travel to a shrine.");
    return true;
}
// UiAct: if (item == kItReturnHome && (NativeGateMission() || WavesGateNow()))
static bool UiActReturnNative() {
    const Snap s = ReadSnap();
    const char* why = !ExitOk() ? ExitWhy() : ExitGate(s);
    if (!why) why = AttemptReturnGate();
    if (why) { snprintf(g_msg, sizeof(g_msg), "Not now: %s.", why); return false; }
    Post(kReqExit, -1, "native Proceed gate");
    ToastF(cWhite, 5000, "Leaving the mission...");
    return true;
}
// not behind the rematch gates: it is the way out of a running swap / arena session
static bool UiActReturnHome() {
    const int rc = BrTripsReturnHome();  // the Trips tool (was Nioh3Training_ReturnHome)
    Log("Rematch: menu 'Return to where I was' -> %d (info %d)", rc, ReturnInfo());
    if (rc == -1) { snprintf(g_msg, sizeof(g_msg), "Already returning..."); return false; }
    if (rc == 0) { snprintf(g_msg, sizeof(g_msg), "%s", n3cat::kReturnNothing); return false; }
    ToastF(cWhite, 5000, rc == 1 ? "Back to where you were..." : "Arena session ended (no stored spot to return to).");
    return true;
}
// UiAct: if (item == kItFightAgain && (NativeGateMission() || WavesGateNow()))
static bool UiActFightAgainNative(int item) {
    const int row = NativeGateRow();
    const Snap s = ReadSnap();
    if (const char* dlc = DlcLockMission(s.ms28) ? DlcLockMission(s.ms28) : DlcLockForRow(row)) {
        snprintf(g_msg, sizeof(g_msg), "%s", dlc); return false;
    }
    const char* why = row < 0 ? "native boss row is no longer owned" : !ExitOk() ? ExitWhy() : ExitGate(s);
    if (!why) why = AttemptReturnGate();
    if (why) { snprintf(g_msg, sizeof(g_msg), "Not now: %s.", why); return false; }
    AgainRouteSet(item == kItFightAgainNow ? kAgainDirect : kAgainShrine);  // human 2026-12-14: Fight again directly
    if (!AgainAskTrips(row, item == kItFightAgainNow ? "directly" : "through the shrine")) Post(kReqNativeAgain, row, "native Proceed gate");
    ToastF(cWhite, 5000, item == kItFightAgainNow ? "Starting the same fight..." : "Returning, then starting the same fight...");
    return true;
}
// UiAct: Fight again after a fight in place (rm_reach.h)
static bool UiActReachAgain() {
    if (const char* why = CanReach(ReachOverRow())) { snprintf(g_msg, sizeof(g_msg), "Not now: %s.", why); return false; }
    if (!ReachAgain("gate page")) { snprintf(g_msg, sizeof(g_msg), "Not now: no finished fight here."); return false; }
    ToastF(cWhite, 5000, "Starting the same fight...");
    return true;
}
// UiAct: if (item == kItPracticeReturn)
static bool UiActPracticeReturn(int item) {
    const char* why = !ExitOk() ? ExitWhy() : PracticeReturnGate(ReadSnap());
    if (why) { snprintf(g_msg, sizeof(g_msg), "Not now: %s.", why); return false; }
    if (g_confirm != item) {
        g_confirm = item;
        snprintf(g_msg, sizeof(g_msg), "Leave practice using the native mission return? A confirm / B back.");
        return false;
    }
    g_confirm = -9; Post(kReqPracticeExit, -1, "the practice menu");
    return true;
}
// UiAct: if (item == kItPracticeStart)
static bool UiActPracticeStart(int item) {
    const int row = PracticeRow();
    const char* whyPractice = row < 0 ? "Yamagata practice route missing or changed" : CanFight(row);
    if (whyPractice || RowStatus()[(size_t)row].load() != 2) {
        snprintf(g_msg, sizeof(g_msg), "%s", whyPractice ? whyPractice : "Beat Yamagata on this journey first.");
        return false;
    }
    if (g_confirm != item) {
        g_confirm = item;
        snprintf(g_msg, sizeof(g_msg), "Practice Yamagata from the shrine? Normal rewards and progression apply. A confirm / B back.");
        return false;
    }
    g_confirm = -9; Post(kReqPractice, row, "the practice menu");
    ToastF(cWhite, 8000, "Walk from the shrine into Yamagata's arena. Normal native rewards apply.");
    return true;
}
// UiAct: the plain boss match row (confirm, then queue the start)
static bool UiActStartRow(int item) {
uint32_t kind = 0;
if (const char* w = CanStart(item, kind)) {
    snprintf(g_msg, sizeof(g_msg), "%s", w);
    return false;
}
if (g_confirm != item) {
    g_confirm = item;
    snprintf(g_msg, sizeof(g_msg), "Start the boss fight: %s? A confirm / B back. Solo only. Drops: as the game's replay / scroll.", Rows()[(size_t)item].name);
    return false;
}
g_confirm = -9;
if (const char* dlc = DlcLockForRow(item)) { snprintf(g_msg, sizeof(g_msg), "%s", dlc); return false; }
Post(kind, item, "the menu");
ToastF(cWhite, 6000, "%s is next...", Rows()[(size_t)item].name);
return true;
}
}  // namespace
bool UiAct() {
    static int it[kMaxRows + 4];
    const int n = Items(it, kMaxRows + 4);
    if (!n) return false;
    if (g_sel >= n) g_sel = n - 1;
    const int item = it[g_sel];
    if (item >= N3_RESET_ROW) { g_confirm = -9; N3ResetPress(HostReset(), item - N3_RESET_ROW, g_msg, sizeof g_msg); return false; }
    if (item == kItStagedStart) { UiChange(0); return false; }
    if (item == kItLevelSync) { LvSyncToggle(0); return false; }
    if (item == kItTier) { TierStep(1); return false; }
    if (item == kItGateStart) { GateStartToggle(); return false; }
    if (item == kItJourney) { JourneyStep(1); return false; }
    if (item == fightopt::kItOpen || fightopt::Is(item)) { UiChange(0); return false; }
    if (item == kItRootRematch) return UiActRootOpen();  // user #13164 / #13265
    if (item == kItLeaveArena) return UiActLeaveArena();
    if (item == kItReturnHome && (NativeGateMission() || WavesGateNow())) return UiActReturnNative();
    if (item == kItReturnHome) return UiActReturnHome();  // not behind the rematch gates: it is the way out of a running swap / arena session
    if (item == kItFightAgainNow && !NativeGateMission() && ReachOverRow() >= 0) return UiActReachAgain();
    if (item == kItFightAgainNow && !NativeGateMission()) { snprintf(g_msg, sizeof(g_msg), "Not now: no finished fight here."); return false; }
    if (item == kItFightAgainNow || (item == kItFightAgain && (NativeGateMission() || WavesGateNow()))) return UiActFightAgainNative(item);
    if (item == kItFightAgain) { snprintf(g_msg, sizeof(g_msg), "Not now: no finished fight here."); return false; }
    if (item <= kItSettingBase) { UiChange(0); return false; }
    if (item == kItSettings || (item <= kItGroupBase && item > kItSettingBase)) {
        g_uiPages.Enter(item == kItSettings ? uSettings : uSettingFirst + kItGroupBase - item, g_sel);
        g_sel = 0; g_confirm = -9; g_msg[0] = 0;
        return false;
    }
    if (item == kItBack) return UiBack();
    if (item == kItPractice) {
        g_uiPages.Enter(uPractice, g_sel);
        g_sel = 0; g_confirm = -9; g_msg[0] = 0;
        return false;
    }
    if (item == kItListFilter) { CycleListFilter(0); return false; }
    if ((g_uiPages.page == uBosses || g_uiPages.page == uRematch) && item >= 0 && item < kItFight &&
        (size_t)item < Rows().size()) {
        if (const char* dlc = DlcLockForRow(item)) { snprintf(g_msg, sizeof(g_msg), "%s", dlc); g_confirm = -9; return false; }
    }
    if (item == kItBrowse || ((g_uiPages.page == uBosses || g_uiPages.page == uRematch) && item >= 0 && item < kItFight)) {
        if (item >= 0) g_uiBoss = item;
        g_uiPages.Enter(item == kItBrowse ? uBosses : uActions, g_sel);
        g_sel = 0;
        g_confirm = -9;
        g_msg[0] = 0;
        return false;
    }
    if (item == kItAbort) {
        Post(kReqAbort, -1, "the menu");
        return true;
    }
    if (!Live()) {
        snprintf(g_msg, sizeof(g_msg), NoBossesTool() ? "One boss needs the Bosses tool (Mods\\Tools\\Bosses). Close the game and install the mods again with Nioh3-Setup.exe. Settings can still be changed."
                                                      : "One boss is unavailable this session. Settings can still be changed for the next launch.");
        return false;
    }
    // Return is an operation on the owned transaction, not a new start. The
    // generic start gate deliberately refuses all active native attempts.
    if (item == kItPracticeReturn) return UiActPracticeReturn(item);
    const char* why = Gates(ReadSnap(), true);
    if (why) {
        snprintf(g_msg, sizeof(g_msg), "Not now: %s.", why);
        return false;
    }
    if (item == kItPracticeStart) return UiActPracticeStart(item);
    if (item == kItOpen) {
        Post(kReqOpen, -1, "the menu");
        return true;
    }
    if (item == kItScroll) {
        if (!Config().showUnverified) {
            snprintf(g_msg, sizeof(g_msg), "Unverified: [Rematch] ShowUnverified = 1 allows it.");
            return false;
        }
        Post(kReqScroll, -1, "the menu");
        return true;
    }
    {
        int srow = -1, skind = 0;
        if (ScrollRowItem(item, srow, skind) && srow >= 0 && (size_t)srow < Rows().size() && Rows()[(size_t)srow].route == rcore::kE)
            return ActScrollFight(item);
    }
    if (item >= kItFight) return ActBossRoute(item);
    return UiActStartRow(item);
}
bool UiBack() {
    if (g_confirm != -9) {
        g_confirm = -9;
        g_msg[0] = 0;
        return false;
    }
    g_msg[0] = 0;
    return !g_uiPages.Back(g_sel);
}
int UiFill(UiRow* rows, int cap, char* footer, size_t nf) {
    UiAdd add{rows, cap, 0};
    int& k = add.k;
    TripPreload();
    if (g_configSavePending && g_configSaveState.load() != 1) SaveUiSettings();  // user #13197: edit made during a running write
    {   // B8 + B4 (audit M1): a Mod Forge (or hand) edit of Nioh3BossRematch.ini while the menu is open shows at once: the file is checked
        // once a second and re-read when it changed (never while an in-game save is running or waiting)
        static ULONGLONG lastCheck = 0;
        const ULONGLONG t = GetTickCount64();
        if (t - lastCheck >= 1000 && g_configSaveState.load() != 1 && !g_configSavePending) {
            lastCheck = t;
            const ULONGLONG st = ConfigIniStamp();
            if (st && st != g_configStamp) {
                UiSettingsPrepare();
                for (int i = 0; i < kConfigN; ++i) ApplyLiveSetting(i, false);  // a live flag edited in Forge takes effect too
            }
        }
    }
    const Snap s = ReadSnap();
    const char* gate = !Live() ? (NoBossesTool() ? "off: needs the Bosses tool; settings available" : "off; settings available") : StateNow() != kIdle ? nullptr : Gates(s, true);
    const int st = StateNow();
    add(cCyan, false, "%s (" ADDON_VERSION ") - %s", PageTitle(nullptr), st == kMenuOpen ? "active: replay menu" : st == kInReplay ? (PracticeOwned() ? "active: native practice" : FightOn() ? "active: fight now" : "active: replay")
                                                                                  : st == kEmaki ? "active: waves" : gate ? gate : "ready");
    static int it[kMaxRows + 4];
    const int n = Items(it, kMaxRows + 4);
    g_sel = pk_clamp_sel(g_sel, n);
    const bool grouped = ItemGroup(it[0]) != nullptr || (n > 1 && ItemGroup(it[1]) != nullptr);
    // user #13529: every page shows its Back row. A long list (arenas, boss moves) scrolled the last row (Back) off the panel, so the Back row is
    // pinned below the scrolled window; the list window covers the other rows. Up from the top row still wraps to it.
    const PkWindow w = pk_window(n, g_sel, cap, grouped, n > 0 && it[n - 1] == kItBack, pk_headers(it, n, ItemGroup));  // the rule every page of ours has
    const bool pinBack = w.pin_back != 0;
    const int nList = w.n_list, first = w.first;
    const char* lastGroup = nullptr;
    for (int i = first; i < nList && k < cap - 1 - (pinBack ? 1 : 0); ++i) {
        const bool sel = i == g_sel;
        const char* mk = sel ? ">" : " ";
        if (const char* grp = ItemGroup(it[i])) {  // section header (not selectable): "-- Name --"
            if (grp != lastGroup && k < cap - 2) add(cCyan, false, "-- %s --", grp);
            lastGroup = grp;
        }
        if (it[i] >= N3_RESET_ROW) { add(sel ? cWhite : cGray, sel, "%s %s   %s", mk, N3ResetLabel(HostReset(), it[i] - N3_RESET_ROW), N3ResetValue(HostReset(), it[i] - N3_RESET_ROW)); continue; }
        if (it[i] == kItStagedStart) {
            uint16_t thou = 0;
            RowStaged(g_uiBoss, nullptr, &thou, nullptr);
            char hp[40] = "";
            if (StagedFinal() && thou) {
                if (thou % 10 == 0) snprintf(hp, sizeof hp, " (%u%% health)", thou / 10u);
                else snprintf(hp, sizeof hp, " (%u.%u%% health)", thou / 10u, thou % 10u);
            }
            add(sel ? cWhite : cGray, sel, "%s Staged start: %s%s   A / Left / Right", mk, StagedFinal() ? "Final wave" : "Full climb", hp);
            continue;
        }
        UiFillRow(add, it, i, sel, mk);
    }
    if (pinBack && k < cap) add(g_sel == n - 1 ? cWhite : cGray, g_sel == n - 1, "%s Back   B / Esc / Backspace", g_sel == n - 1 ? ">" : " ");
    if (footer && nf) UiFillFooter(footer, nf, it, n);
    return k;
}

// ---- what other files may read ----
int MenuSel() { return g_sel; }
const setting_ui::Store<kConfigN>& ConfigValues() { return g_configValues; }
const menu_nav::Trail<>& Pages() { return g_uiPages; }
int UiBoss() { return g_uiBoss; }
const rcore::ListCycle& ListCycleNow() { return g_listCycle; }
const char* MenuMsg() { return g_msg; }
int ConfigSaveState() { return g_configSaveState.load(); }
const std::string* ConfigBoot() { return g_configBoot; }
}  // namespace rematch
int OneDiffer(int page) { return rematch::OnePageDiffer(page); }
int OneReset(int page) { return rematch::OnePageReset(page); }
}  // namespace addon
