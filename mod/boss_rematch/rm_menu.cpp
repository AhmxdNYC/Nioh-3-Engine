// rm_menu.cpp - the menu's model: pages, what A / B / Left / Right do, the settings store.
#include "rm_menu.h"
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
#include "rm_menu_rows.h"
#include "rematch.h"
#include "native_entry_waves_gen.h"
#include "../common/native_entry_gates_gen.h"  // moved with the boss catalogue (common/)

namespace addon {
namespace rematch {
namespace {
void SaveUiSettings(); // page-default dispatch is defined before the persistence worker
bool g_hostedUiAction=false;

// ---- UI model (UI thread; snapshots / atomics from the game thread only) ----
int g_sel = 0, g_confirm = -9;  // g_sel -2 = top row 'Mod menu', -1 = 'Close' (#38077), >= 0 = the page's own rows
bool g_hostMenuReq = false;
setting_ui::Store<kConfigN> g_configValues;
}  // namespace
#include "menu/owned_rows.h"  // the rows whose value another mod keeps
namespace {
menu_nav::Trail<> g_uiPages;
int g_uiBoss = -1;
int g_bossSlot = -1;  // F-tr: the Boss X page is Training's tab now; stays -1 here
int g_listStop = 0;  // 0 = All. Stays until the game restarts (pc2 #74482). Closing the menu does not put it back on All.
int g_trainStop = 0;  // #79069: the Training lists have their own filter, same stops as Boss Matches
rcore::ListCycle g_listCycle;
char g_msg[256] = "";  // pc #99125: 160 cut the RB24D confirm + WARNING text
constexpr int kItMoveBase = 0x30000;  // the live move catalogue's id range (Training's Boss moves rows); kItBossTrainHere sits below it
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
    Log("Rematch: menu Boss Match difficulty -> %s (on %s, unlocked up to %s)", journey::Name(v), journey::Name(cur), journey::Name(mx));
    if (v) snprintf(g_msg, sizeof g_msg, "Boss Matches now start on %s. Start one outside a mission. The way home returns you to %s.", journey::Name(v), journey::Name(cur));
    else if (mx == 1) snprintf(g_msg, sizeof g_msg, "This save has no other Journey unlocked yet.");
    else snprintf(g_msg, sizeof g_msg, "Boss Matches start on the Journey you are on (%s).", journey::Name(cur));
}
}  // namespace
int GateMode() {  // 0 = unknown / no session (old 2-option page), 1 = Boss Rematch fight, 2 = Training
    if (NativeGateMission() || WavesGateNow()) return 1;
    return TrCtxNow().mode;  // G-br: Training's report.tr.mode ctx key (no Training export); Training off = 0
}
namespace {
// F-tr: Summon / Active bosses / Boss X / move helpers moved to Training (training/menu/tr_pages_moved.h).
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
static_assert(kItBossTrainHere + kMaxRows <= kItTeleport, "Train here rows reach Teleport");
static_assert(kItBossTrainHere > kItShrine + kMaxRows, "Train here overlaps Shrine");
static_assert(kItArenaTrain >= kItTeleport + kMaxRows && kItArenaTrain + kMaxRows <= 0x50000, "Train in this arena overlaps Teleport / the Summon ids (0x50000, Training)");
static_assert(kItFight == 0x10000, "Fight now id base matches FightNowItemId");
const char* DlcLockForItem(int item) {
    int row = -1;
    if (item >= kItArenaTrain && item < kItArenaTrain + kMaxRows) row = item - kItArenaTrain;
    else if (item >= kItTeleport && item < kItTeleport + kMaxRows) row = item - kItTeleport;
    else if (item >= kItBossTrainHere && item < kItBossTrainHere + kMaxRows) row = item - kItBossTrainHere;
    else if (item >= kItShrine && item < kItShrine + kMaxRows) row = item - kItShrine;
    else if (item >= kItFight && item < kItFight + kMaxRows) row = item - kItFight;
    else if (item >= 0 && item < kItFight && (size_t)item < Rows().size()) row = item;
    return row < 0 ? nullptr : DlcLockForRow(row);
}
bool IsTrainListPage() { return false; }  // F-tr: Training's lists are Training's tab; the Boss Rush picker is Nioh3BossRush's own
int& ListStopRef() { return IsTrainListPage() ? g_trainStop : g_listStop; }
char ListFavKind() { return IsTrainListPage() ? kFavTrain : kFavBoss; }
void EnsureListCycle() {
    rcore::BuildListCycle(Rows(), g_listCycle, Config().showAll, !IsTrainListPage());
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
    return rcore::RowInListStop(r, g_listCycle, stop, g_listCycle.Kind(stop) == 4 && FavHas(ListFavKind(), r.id));
}
namespace {
bool FavChange(int item, int dir) {  // true = this was a list row. Right marks, Left unmarks.
    const int row = FavRowOfItem(item);
    if (row < 0 || !dir) return false;
    const Row& r = Rows()[(size_t)row];
    if (!rcore::FavIdOk(r.id)) { snprintf(g_msg, sizeof g_msg, "This row has no id, so it cannot be a favorite."); return true; }
    const bool on = dir > 0;
    g_confirm = -9;
    if (FavHas(ListFavKind(), r.id) == on) { g_msg[0] = 0; return true; }
    const bool saved = FavSet(ListFavKind(), r.id, on);
    if (!saved) snprintf(g_msg, sizeof g_msg, "Favorite changed for now, but the file could not be saved.");
    else snprintf(g_msg, sizeof g_msg, on ? "%s is a favorite." : "%s removed from favorites.", r.name);
    return true;
}
// F-tr: Active bosses and Summon a boss here are Training's own tab (page.Training) now. An end gate keeps both rows (same texts);
// A asks the host to open Training's tab (UiTakeGoto = the host's cross-tab jump) and closes. Listed only while Training publishes it:
// part of the declared Boss Rematch + Training combo (with 'Train in this arena' / 'Train here'), never a "needs Training" row.
std::atomic<const char*> g_gotoReq{nullptr};  // set by the UI worker, taken by the host's page adapter
#include "trip_label_send.h"              // the next trip's loading-screen label -> the Trips tool's label()
}  // namespace

#include "menu/page_defaults_menu.h"
namespace {
// Shared final front-end gate for manual hosted confirmation and the opt-in
// local test dispatcher. UI-worker only; native work still requires Present ACK.
bool BeginHostedFight(int row,uint64_t* token,char* reason,size_t n) {
    const char* why=nullptr;
    if(!Live())why="Boss Matches unavailable";
    else if(row<0||(size_t)row>=Rows().size())why="unknown exact row";
    else if((why=Gates(ReadSnap(),true))!=nullptr){}
    else if(RowStatus()[(size_t)row].load()!=2)why="not beaten on this journey";
    else why=CanArena(row);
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
    if (item == kItJourney) { JourneyStep(dir); return true; }
    if (SubOpenChange(item, dir)) return true;  // TASK #137249
    return false;
}
}  // namespace
void UiChange(int dir) {
    static int items[kMaxRows + 4];
    const int n = Items(items, kMaxRows + 4);
    if (!n || g_sel < 0) return;  // #38077: the two top rows (Mod menu / Close) have no Left / Right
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
    if (item == kItPageDefaults) return; // action: A only
    if (FavChange(item, dir)) {
        const int count = Items(items, kMaxRows + 4);
        g_sel = rcore::KeepVisibleSel(items, count, g_sel, item); // follow the same row after promotion/demotion
        if (g_sel < 0 || g_sel >= count || items[g_sel] != item)  // the row left this list: guard the row the cursor landed on
            favHold.Lock(now, count > 0 ? items[g_sel < 0 ? 0 : (g_sel >= count ? count - 1 : g_sel)] : 0);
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
struct TabMemo { bool valid = false; menu_nav::Trail<> pages; int sel = 0, uiBoss = -1, bossSlot = -1, listStop = 0, trainStop = 0; };
TabMemo g_tabMemo[8];
int TabOfPages(const menu_nav::Trail<>& t) {
    const int base = t.depth ? t.pages[0] : t.page;
    return base == uRematch ? 1 : 0;  // F-tr: 2 / 3 (Training / Player) are Training's own tabs; 5 (Soul Cores, S25) and 7 (Boss Rush) their mods' own
}
void RememberTab() {
    const int tab = TabOfPages(g_uiPages);
    if (!tab) return;
    TabMemo& m = g_tabMemo[tab];
    m.valid = true; m.pages = g_uiPages; m.sel = g_sel; m.uiBoss = g_uiBoss; m.bossSlot = g_bossSlot;
    m.listStop = g_listStop; m.trainStop = g_trainStop;
}
}  // namespace
void UiOpen() {
    RememberTab();
    g_hostMenuReq = false;
    g_gotoReq.store(nullptr);
    g_uiPages.Reset();
    g_uiBoss = -1;
    g_bossSlot = -1;
    g_sel = 0;  // pc2 #74482: g_listStop stays across a close. It is 0 only when the game starts.
    g_confirm = -9;
    g_msg[0] = 0;
    if (Live()) ScanWant();
    // B8 (audit M1): the settings rows are re-read from the ini at every open, so a Mod Forge edit made meanwhile shows here and is never
    // written back over by a later in-game edit (a fresh Load also clears every row's 'changed'). Not while an in-game save is running.
    if (g_configSaveState.load() != 1 && !g_configSavePending) UiSettingsPrepare();
}
bool WavesGateLive() { return WavesGateNow(); }
bool FightRowLesson() { const int r = FightRow(); return r >= 0 && (size_t)r < Rows().size() && Rows()[(size_t)r].lesson; }
void UiGatePage() {  // user #13529: the gate page is a base page (no add-on root behind it): Back returns to the host's first page
    UiOpen();
    g_uiPages.page = uGate;
    g_sel = 0;
}
void UiOpenAt(int which, bool resume) {  // host first page -> Boss (1); 2 / 3 (Training, Player) are Training's own tabs (F-tr), 4 / 6 retired in 2.0.28, 5 (Soul Cores, S25) and 7 (Boss Rush) are their mods' own pages
    const int keep = g_listStop;
    const int page = g_uiPages.page;
    UiOpen();
    if (page != 0) g_listStop = keep;  // leaving and returning to the Boss tab keeps All / Multi / era / Scrolls
    g_uiPages.page = uRematch;
    if (resume && which >= 1 && which <= 7 && g_tabMemo[which].valid) {
        const TabMemo& m = g_tabMemo[which];
        g_uiPages = m.pages; g_sel = m.sel; g_uiBoss = m.uiBoss; g_bossSlot = m.bossSlot;
        g_listStop = m.listStop; g_trainStop = m.trainStop;
    }
}
void UiMove(int dir) {
    static int it[kMaxRows + 4];
    const int n = Items(it, kMaxRows + 4);
    // #38077: virtual rows -2 'Mod menu' and -1 'Close' above the page's own rows; the cursor runs over [-2, n)
    const int pos = (dir == 10 || dir == -10) ? menu_nav::PageStep(g_sel + 2, dir, n + 2) : menu_nav::Wrap(g_sel + 2, dir, n + 2);
    g_sel = pos - 2;
    g_confirm = -9;
    g_msg[0] = 0;
}
// #38077: hosted 'Mod menu' row pressed: the host leaves this page for its own first page (sticky until reopened)
bool UiTakeHostMenu() { const bool r = g_hostMenuReq; return r; }
void UiClearHostMenu() { g_hostMenuReq = false; }
const char* UiTakeGoto() { return g_gotoReq.exchange(nullptr); }  // F-tr: the Return gate's jump to Training's tab
// Native route readiness and protection, not save progress, decide the action.
// Combo Boss Rematch + Training ('Train here', n3combo_calc.h): only while Training is on and publishes its tab; never required.
bool TrainHereOk(int row) { return row >= 0 && (size_t)row < Rows().size() && Rows()[(size_t)row].missionId && TrainingTabPresent() && BrTrainHereThere(); }
const char* CanMatchArena(int row) {
    if (row < 0 || (size_t)row >= Rows().size()) return "boss row unavailable";
    if (const char* why = CanArena(row)) return why;
    if (RowStatus()[(size_t)row].load() != 2 && !ClearGuardOk()) return "progress protection unavailable";
    return nullptr;
}
namespace {
// Training's TrainHere and arena load both need a boss mission id. A Picture Scroll has none
// (every record shares 0xCC96), so a picked Waves row uses the scroll Fight now already on this branch.
bool StartScrollRecord(int row, int item, bool training) {
    if (const char* why = Gates(ReadSnap(), true)) { snprintf(g_msg, sizeof(g_msg), "Not now: %s.", why); return false; }
    if (row < 0 || (size_t)row >= Rows().size() || Rows()[(size_t)row].route != rcore::kE) return false;
    if (const char* why = CanFight(row)) { snprintf(g_msg, sizeof(g_msg), "%s", why); return false; }
    if (training && !WaveVetoOk()) { snprintf(g_msg, sizeof(g_msg), "Training here needs the wave guard, and it did not install. Fight now still works."); return false; }
    if (g_confirm != item) {
        g_confirm = item;
        snprintf(g_msg, sizeof(g_msg), training ? "Train at %s? No waves, no item used. A confirm / B back." : "Start %s? No item used. A confirm / B back.", Rows()[(size_t)row].name);
        return false;
    }
    g_confirm = -9;
    Post(training ? kReqEmakiTrain : kReqEmaki, row, "the menu");
    ToastF(cWhite, 6000, training ? "Training: %s, no waves..." : "%s...", Rows()[(size_t)row].name);
    return true;
}
// ActBossRoute helpers (split #162669)
static __forceinline void ActRouteConfirmText(bool tele, bool arena, int row) {
    snprintf(g_msg, sizeof(g_msg), tele ? "Train in %s's arena? A confirm / B back. Solo only." : arena ? "Fight %s now in its arena? A confirm / B back. Solo only." : "Start at the shrine before %s? A confirm / B back. Solo only.", Rows()[(size_t)row].name);
    if (Rows()[(size_t)row].warning[0]) {  // human #94922: say the known problem before the player confirms
        const size_t used = strlen(g_msg);
        snprintf(g_msg + used, sizeof(g_msg) - used, " WARNING: %s", Rows()[(size_t)row].warning);
    }
}
bool ActBossRoute(int item) {
    if (const char* why = Gates(ReadSnap(), true)) { snprintf(g_msg, sizeof(g_msg), "Not now: %s.", why); return false; }
    static bool confirmedTrain = false;
    const bool tele = item >= kItTeleport;
    const bool train = item >= kItBossTrainHere && item < kItBossTrainHere + kMaxRows;
    const bool arena = item < kItShrine || tele;
    const int row = item - (tele ? kItTeleport : train ? kItBossTrainHere : arena ? kItFight : kItShrine);
    if (row < 0 || (size_t)row >= Rows().size()) return false;
    if (const char* dlc = DlcLockForRow(row)) { snprintf(g_msg, sizeof(g_msg), "%s", dlc); g_confirm = -9; return false; }
    if (Rows()[(size_t)row].route == rcore::kE) {
        if ((tele || train) && rcore::WavesRow(Rows()[(size_t)row])) return StartScrollRecord(row, item, true);
        snprintf(g_msg, sizeof(g_msg), "A Picture Scroll has no boss arena.");
        return false;
    }
    const char* unavailable = train ? nullptr : arena ? CanMatchArena(row) : CanShrine(row);
    const bool trainFallback = arena && unavailable && TrainHereOk(row);
    if (train || trainFallback) {
        if (!TrainHereOk(row)) { snprintf(g_msg, sizeof(g_msg), "Training is unavailable for this boss."); return false; }
        if (g_confirm != item || !confirmedTrain) {
            g_confirm = item; confirmedTrain = true;
            snprintf(g_msg, sizeof(g_msg), "%sTrain against %s here? A confirm / B back.", trainFallback ? "Arena route unavailable. " : "", Rows()[(size_t)row].name);
            return false;
        }
        g_confirm = -9;
        const int rc = BrTrainHere(Rows()[(size_t)row].missionId);
        if (!rc) { snprintf(g_msg, sizeof(g_msg), "Busy (a summon or load is running): try again in a moment."); return false; }
        ToastF(cGreen, 5000, "Training: %s here...", Rows()[(size_t)row].name);
        return true;
    }
    if (!arena && RowStatus()[(size_t)row].load() != 2) {
        snprintf(g_msg, sizeof(g_msg), "Use Fight now for an unbeaten boss; shrine replay requires a cleared mission."); return false;
    }
    if (unavailable) { snprintf(g_msg, sizeof(g_msg), "%s", unavailable); return false; }
    if (g_confirm != item || confirmedTrain) {
        g_confirm = item; confirmedTrain = false;
        ActRouteConfirmText(tele, arena, row);
        return false;
    }
    g_confirm = -9;
    if (arena && !tele && g_hostedUiAction && !TrainingSwapAvailable()) {
        BeginHostedFight(row, nullptr, g_msg, sizeof(g_msg));
        return false;
    }
    if (arena) SetPracticeNext(tele ? 1 : 0);
    ArenaOnlyPick(-1);
    if (arena) TripLabelSend(tele ? N3TRIP_TRAINING : N3TRIP_BOSS_MATCH, row, row, true);  // the Training page's picks are Training
    Post(arena ? kReqFight : kReqShrine, row, "the menu");
    ToastF(cWhite, 6000, arena ? "Boss Matches: into the fight with %s..." : "Boss Matches: to the shrine before %s...", Rows()[(size_t)row].name);
    return true;
}
}  // namespace
int ArenaTrainRoute(int row) {
    if (row < 0 || (size_t)row >= Rows().size()) return rcore::kAtNone;
    const Row& r = Rows()[(size_t)row];
    return rcore::ArenaTrainRouteFor(r, NativeEntryGateFind(r.missionId, r.placement) != 0);
}
const char* ArenaTrainWhy(int row) {  // nullptr = offered now
    const int route = ArenaTrainRoute(row);
    if (route == rcore::kAtNone) {
        if (row < 0 || (size_t)row >= Rows().size()) return "no arena route for this row";
        const Row& r = Rows()[(size_t)row];
        const int no = rcore::ArenaTrainNoWhy(r, NativeEntryGateFind(r.missionId, r.placement) != 0);
        return no == rcore::kAtNoGate ? "this boss starts with the mission (no gate to hold), so it would spawn"
             : no == rcore::kAtNoBox ? "this boss starts when you step into its arena (a trigger box, no door to hold), so it would spawn"
             : no == rcore::kAtNoArena ? "no known spot inside this arena yet (the trip would stop outside the boss door)"
                                       : "no arena route for this row";
    }
    if (route == rcore::kAtScroll) return WaveVetoOk() ? CanFight(row) : "the wave guard did not install";
    return CanMatchArena(row);
}
namespace {
// human #107514: the row's arena, no waves, no boss, no Dojo bosses; Training's menu summons as usual
bool ActArenaTrain(int item) {
    const int row = item - kItArenaTrain;
    if (row < 0 || (size_t)row >= Rows().size()) return false;
    if (const char* dlc = DlcLockForRow(row)) { snprintf(g_msg, sizeof(g_msg), "%s", dlc); g_confirm = -9; return false; }
    if (ArenaTrainRoute(row) == rcore::kAtScroll) return StartScrollRecord(row, item, true);  // proven no-waves trip (#79507)
    if (const char* why = Gates(ReadSnap(), true)) { snprintf(g_msg, sizeof(g_msg), "Not now: %s.", why); return false; }
    if (const char* why = ArenaTrainWhy(row)) { snprintf(g_msg, sizeof(g_msg), "Train in this arena unavailable: %s.", why); return false; }
    if (g_confirm != item) {
        g_confirm = item;
        snprintf(g_msg, sizeof(g_msg), "Train in %s's arena? No boss, no waves. A confirm / B back. Solo only.", Rows()[(size_t)row].name);
        return false;
    }
    g_confirm = -9;
    SetPracticeNext(0);
    ArenaOnlyPick(row);
    TripLabelSend(N3TRIP_TRAINING, -1, row, false);  // no boss: "Training: <arena>", "Arena: <arena> (no boss)"
    Post(kReqFight, row, "the menu (train in this arena)");
    ToastF(cWhite, 6000, "Training: to %s's arena, no boss...", Rows()[(size_t)row].name);
    return true;
}
bool ScrollRowItem(int item, int& row, int& kind) {
    if (item >= kItFight && item < kItFight + kMaxRows) { row = item - kItFight; kind = 0; return true; }
    if (item >= kItShrine && item < kItShrine + kMaxRows) { row = item - kItShrine; kind = 1; return true; }
    if (item >= kItBossTrainHere && item < kItBossTrainHere + kMaxRows) { row = item - kItBossTrainHere; kind = 2; return true; }
    return false;
}
bool ActScrollFight(int item) {
    if (const char* why = Gates(ReadSnap(), true)) { snprintf(g_msg, sizeof(g_msg), "Not now: %s.", why); return false; }
    int row = -1, kind = 0;
    if (!ScrollRowItem(item, row, kind) || row < 0 || (size_t)row >= Rows().size()) return false;
    if (kind != 0) {
        if (kind == 2 && rcore::WavesRow(Rows()[(size_t)row])) return StartScrollRecord(row, item, true);
        snprintf(g_msg, sizeof(g_msg), "This Picture Scroll starts with Fight now. It has no shrine and no Train here.");
        return false;
    }
    return StartScrollRecord(row, item, false);
}
bool ActOpenWorld(int row) {
    if (const char* dlc = DlcLockForRow(row)) { snprintf(g_msg, sizeof g_msg, "%s", dlc); g_confirm = -9; return false; }
    if (row < 0 || (size_t)row >= Rows().size() || !Rows()[(size_t)row].OpenWorld()) {
        snprintf(g_msg, sizeof g_msg, "This boss has no field spawn.");
        return false;
    }
    const char* why = Gates(ReadSnap(), true);
    if (why) { snprintf(g_msg, sizeof g_msg, "Not now: %s.", why); return false; }
    if (!BrFieldArriveThere()) {
        snprintf(g_msg, sizeof g_msg, "This needs the Training mod on.");
        return false;
    }
    if (g_confirm != row) {
        g_confirm = row;
        snprintf(g_msg, sizeof g_msg, "Teleport to %s and summon it beside you? No save writes. A confirm / B back.", Rows()[(size_t)row].name);
        return false;
    }
    g_confirm = -9;
    Post(kReqField, row, "the menu");
    ToastF(cWhite, 6000, "Open world: %s...", Rows()[(size_t)row].name);
    return true;
}
// ---- UiAct bodies (M12 #159740: split out of UiAct, same text) ----
// user #14309: Boss X page
// user #13164 / #13197 / #13223 / #13265 / #14267
static bool UiActRootOpen(int item) {
    if (IsGateJumpItem(item)) {  // F-tr: Training's own tab; the host opens it (UiTakeGoto) and this page closes
        g_gotoReq.store("page.Training");
        Log("Rematch: gate row -> Training's tab (page.Training)");
        return true;
    }
    g_uiPages.Enter(uRematch, g_sel);
    g_sel = 0; g_confirm = -9; g_msg[0] = 0;
    return false;
}
// UiAct: if (item == kItLeaveArena)
static bool UiActLeaveArena() {
    const int rc = LeaveArena("menu");
    if (rc == 0) { snprintf(g_msg, sizeof(g_msg), "Nioh3Training is missing or too old: Leave arena needs it."); return false; }
    ToastF(cWhite, 6000, "Boss Matches: boss mode ended. Open the map and travel to a shrine.");
    return true;
}
// UiAct: if (item == kItReturnHome && (NativeGateMission() || WavesGateNow()))
static bool UiActReturnNative() {
    const Snap s = ReadSnap();
    const char* why = !ExitOk() ? ExitWhy() : ExitGate(s);
    if (!why) why = AttemptReturnGate();
    if (why) { snprintf(g_msg, sizeof(g_msg), "Not now: %s.", why); return false; }
    Post(kReqExit, -1, "native Proceed gate");
    ToastF(cWhite, 5000, "Boss Matches: leaving the mission...");
    return true;
}
// not behind the rematch gates: it is the way out of a running swap / arena session
static bool UiActReturnHome() {
    const int rc = BrTripsReturnHome();  // the Trips tool (was Nioh3Training_ReturnHome)
    Log("Rematch: menu 'Return to where I was' -> %d (info %d)", rc, ReturnInfo());
    if (rc == -1) { snprintf(g_msg, sizeof(g_msg), "Already returning..."); return false; }
    if (rc == 0) { snprintf(g_msg, sizeof(g_msg), "Nothing to return from: no Fight now arena swap since the game started (or you are already back)."); return false; }
    ToastF(cWhite, 5000, rc == 1 ? "Boss Matches: back to where you were..." : "Boss Matches: arena session ended (no stored spot to return to).");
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
    Post(kReqNativeAgain, row, "native Proceed gate");
    ToastF(cWhite, 5000, item == kItFightAgainNow ? "Boss Matches: starting the same fight..." : "Boss Matches: returning, then starting the same fight...");
    return true;
}
// UiAct: if (item == kItFightAgain)
static bool UiActFightAgain() {
    if (const char* dlc = DlcLockMission(ReadSnap().ms28)) { snprintf(g_msg, sizeof(g_msg), "%s", dlc); return false; }
    const int rc = BrGateFightAgain();
    Log("Rematch: gate 'Fight again' -> %d", rc);
    if (rc <= 0) { snprintf(g_msg, sizeof(g_msg), "No arena session to fight again in."); return false; }
    ToastF(cWhite, 4000, "Boss Matches: fight again...");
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
    ToastF(cWhite, 8000, "Training: walk from the shrine into Yamagata's arena. Normal native rewards apply.");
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
    snprintf(g_msg, sizeof(g_msg), "Start boss match: %s? A confirm / B back. Solo only. Drops: as the game's replay / scroll.", Rows()[(size_t)item].name);
    return false;
}
g_confirm = -9;
if (const char* dlc = DlcLockForRow(item)) { snprintf(g_msg, sizeof(g_msg), "%s", dlc); return false; }
Post(kind, item, "the menu");
ToastF(cWhite, 6000, "Boss match queued: %s...", Rows()[(size_t)item].name);
return true;
}
}  // namespace
bool UiAct() {
    static int it[kMaxRows + 4];
    const int n = Items(it, kMaxRows + 4);
    if (g_sel == -1) return true;  // #38077 top row 'Close': close the whole menu (hosted: the host closes with it)
    if (g_sel == -2) {  // #38077 top row 'Mod menu': jump to the menu's top-level page
        if (g_hostedUiAction) { g_hostMenuReq = true; return true; }  // hosted: the mod menu's first page is the top level
        g_uiPages.Reset(); g_sel = 0; g_confirm = -9; g_msg[0] = 0; g_bossSlot = -1;
        return false;
    }
    if (!n) return false;
    if (g_sel >= n) g_sel = n - 1;
    const int item = it[g_sel];
    if (item == kItClose) return true;
    if (item == kItPageDefaults) { g_confirm = -9; ResetPageDefaults(); return false; }
    if (item == kItStagedStart) { UiChange(0); return false; }
    if (item == kItLevelSync) { LvSyncToggle(0); return false; }
    if (item == kItJourney) { JourneyStep(1); return false; }
    if (SubOpenChange(item, 0)) return false;  // TASK #137249: opens the page
    if (item == kItRootRematch || item == kItRootTools || item == kItBossSumm) return UiActRootOpen(item);  // user #13164 / #13265; F-tr: gate jumps
    if (item == kItLeaveArena) return UiActLeaveArena();
    if (item == kItReturnHome && (NativeGateMission() || WavesGateNow())) return UiActReturnNative();
    if (item == kItReturnHome) return UiActReturnHome();  // not behind the rematch gates: it is the way out of a running swap / arena session
    if (item == kItFightAgainNow && !NativeGateMission()) { snprintf(g_msg, sizeof(g_msg), "Not now: no finished Boss Match here."); return false; }
    if (item == kItFightAgainNow || (item == kItFightAgain && (NativeGateMission() || WavesGateNow()))) return UiActFightAgainNative(item);
    if (item == kItFightAgain) return UiActFightAgain();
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
    if ((g_uiPages.page == uBosses || g_uiPages.page == uRematch) && item >= 0 && item < kItFight &&
        (size_t)item < Rows().size() && Rows()[(size_t)item].OpenWorld())
        return ActOpenWorld(item);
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
        snprintf(g_msg, sizeof(g_msg), "Boss Matches are unavailable this session. Settings can still be changed for the next launch.");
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
    if (item >= kItArenaTrain && item < kItArenaTrain + kMaxRows) return ActArenaTrain(item);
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
    TrainingPreload();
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
    const char* gate = !Live() ? "Boss Matches off; settings available" : StateNow() != kIdle ? nullptr : Gates(s, true);
    const int st = StateNow();
    add(cCyan, false, "%s (" ADDON_VERSION ") - %s", PageTitle(nullptr), st == kMenuOpen ? "active: replay menu" : st == kInReplay ? (PracticeOwned() ? "active: native practice" : FightOn() ? "active: fight now" : "active: replay")
                                                                                  : st == kEmaki ? (ScrollNoWaves() ? "active: training (no waves)" : "active: waves") : gate ? gate : "ready");
    static int it[kMaxRows + 4];
    const int n = Items(it, kMaxRows + 4);
    if (g_sel >= n) g_sel = n ? n - 1 : 0;
    if (g_sel < -2) g_sel = -2;
    // #38077: every page starts with 'Mod menu' (jump to the top-level page) and 'Close' (close the menu)
    add(g_sel == -2 ? cWhite : cGray, g_sel == -2, "%s Mod menu   A: open", g_sel == -2 ? ">" : " ");
    add(g_sel == -1 ? cWhite : cGray, g_sel == -1, "%s Close   A: close the mod menu", g_sel == -1 ? ">" : " ");
    const bool grouped = ItemGroup(it[0]) != nullptr || (n > 1 && ItemGroup(it[1]) != nullptr);
    // user #13529: every page shows its Back row. A long list (arenas, boss moves) scrolled the last row (Back) off the panel, so the Back row is
    // pinned below the scrolled window; the list window covers the other rows. Up from the top row still wraps to it.
    const bool pinBack = n > 1 && it[n - 1] == kItBack && n > cap - 2 - (grouped ? 5 : 0);
    const int nList = pinBack ? n - 1 : n;
    const int vis = cap - 4 - (grouped ? 5 : 0) - (pinBack ? 1 : 0);  // user #13279/#13296: room for the section header rows
    const int selList = g_sel < 0 ? 0 : g_sel < nList ? g_sel : nList - 1;
    int first = selList - vis / 2;
    if (first > nList - vis) first = nList - vis;
    if (first < 0) first = 0;
    const char* lastGroup = nullptr;
    for (int i = first; i < nList && k < cap - 1 - (pinBack ? 1 : 0); ++i) {
        const bool sel = i == g_sel;
        const char* mk = sel ? ">" : " ";
        if (const char* grp = ItemGroup(it[i])) {  // section header (not selectable): "-- Name --"
            if (grp != lastGroup && k < cap - 2) add(cCyan, false, "-- %s --", grp);
            lastGroup = grp;
        }
        if (it[i] == kItPageDefaults) { add(sel ? cWhite : cGray, sel, "%s Reset to defaults   A: reset this page", mk); continue; }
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
}  // namespace addon
