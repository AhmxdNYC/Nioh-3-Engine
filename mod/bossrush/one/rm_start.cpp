// rm_start.cpp - start-up: finds the game addresses and feature groups, reads [Rematch], installs everything once, then goes live.
#include "rm_start.h"
#include "rm_say.h"
#include "rm_rows.h"
#include "rm_attempt.h"
#include "rm_amrita.h"
#include "rm_warp.h"
#include "rm_waves.h"
#include "rm_fight.h"
#include "rm_scroll.h"
#include "rm_cover.h"
#include "rm_again.h"
#include "rm_arena.h"
#include "rm_menu.h"
#include "rematch.h"

namespace addon {
namespace rematch {
namespace {
// ---- resolved sites ----
uintptr_t G_DATA, G_CLEAR, G_MS, G_QUEUE, G_PM, G_NET, G_CH, G_GM, G_PT, F_CLEARED, F_REQBYID, F_OPENREPLAY, G_MENUMGR, G_INV, G_WAVEMGR;
std::atomic<bool> g_live{false};
bool g_prepared = false, g_raOk = false, g_emakiOk = false, g_fnowOk = false, g_warpOk = false;
const char *g_raWhy = "", *g_emakiWhy = "", *g_fnowWhy = "", *g_warpWhy = "";
uintptr_t F_REQRETURN;  // EXIT: MissionRequestReturn 22396D8
FreshLayout g_freshAt;  // FRESH: the running mission's own flag row and three counters, read from the game's reset (2.02: 215FDAC); row 0 = not found
bool g_exitOk = false;
const char* g_exitWhy = "";

Cfg g_cfg;

// PrepareSites helpers (split #162643)
static __forceinline void PrepareSiteGlobals() {
    G_DATA = Site("g:DataDb");
    G_CLEAR = Site("g:ClearDb");
    G_MS = Site("g:MissionMgr");
    G_QUEUE = Site("g:MissionQueue");
    G_PM = Site("g:PlayMode");
    G_NET = Site("g:NetMgr");
    G_CH = Site("g:CharMgr");
    G_GM = Site("g:GameMain");
    G_PT = Site("g:PlayerTab");
    F_CLEARED = Site("fn:MissionClearedGetSlot");
    F_REQBYID = Site("fn:MissionRequestById");
}
static __forceinline void PrepareFresh() {
    const char* why = nullptr;
    uint8_t code[kFreshCodeSize];
    if (GroupOk("FRESH", &why) && (!Copy(code, Site("fn:MissionFlagsFresh"), sizeof(code)) || !FreshLayoutOf(code, g_freshAt))) {
        why = "the game's mission flag reset is not in a known form";
        PSkip_Off("BossRush", "Rematch: Fight again directly (mission flag reset)", nullptr);
    }
    if (g_freshAt.row) Log("Rematch: Fight again directly available (mission flags +%Xh, counters +%Xh +%Xh +%Xh)", g_freshAt.row, g_freshAt.counter[0], g_freshAt.counter[1], g_freshAt.counter[2]);
    else Log("Rematch: Fight again directly OFF, it goes through the shrine - %s", why ? why : "?");
}
// ---- Prepare parts (M12c #159939: split out of Prepare, same order, same text) ----
// Prepare: game sites and feature groups (RA, EMAKI, FNOW, WARP, EXIT, SPAWN, GATE, BAG)
static void PrepareSites() {
    CoverStart();
    PrepareSiteGlobals();
    g_raOk = GroupOk("RA", &g_raWhy);
    if (g_raOk) {
        F_OPENREPLAY = Site("fn:MenuOpenMissionReplay");
        G_MENUMGR = Site("g:MenuMgr");
    }
    g_emakiOk = GroupOk("EMAKI", &g_emakiWhy);
    g_fnowOk = GroupOk("FNOW", &g_fnowWhy);
    g_warpOk = GroupOk("WARP", &g_warpWhy) && ResolveWarp(&g_warpWhy);
    g_exitOk = GroupOk("EXIT", &g_exitWhy);
    SpawnReady();
    PrepareGateRights();
    PrepareScrollBag();
    if (g_exitOk) F_REQRETURN = Site("fn:MissionRequestReturn");
    PrepareFresh();
}
// Prepare: the "prepared" summary lines
static void PrepareSummary(int nv) {
    int c[5] = {}, nf = 0, nfh = 0, nar = 0, nat = 0;
    for (const Row& r : Rows()) {
        c[r.route]++;
        nf += r.fightStart != 0;
        nfh += r.fightStart != 0 && !strcmp(r.fightConf, "high");
        nar += r.fightStart && r.arenaOk;
        nat += r.fightStart && r.atFight;
    }
    Log("Rematch: prepared - %zu catalogue rows (R %d, H %d, D %d, E %d, X %d; %d verified by verify_all); R-a %s%s, E %s%s; HiddenDuels %d, DirectStart %d, "
        "ShowAll %d, ShowUnverified %d. Solo/offline only; no story-flag writes.",
        Rows().size(), c[0], c[1], c[2], c[3], c[4], nv, g_raOk ? "on" : "OFF: ", g_raOk ? "" : g_raWhy, g_emakiOk ? "on" : "OFF: ",
        g_emakiOk ? "" : g_emakiWhy, g_cfg.hiddenDuels, g_cfg.directStart, g_cfg.showAll, g_cfg.showUnverified);
    Log("Rematch: Fight now %s - %d rows with a start point next to the boss (%d high confidence)%s%s; arena warp %s (%d rows with an arena point, %d "
        "start at the fight)%s%s; ArenaCapture %d",
        g_cfg.fightNow ? "ON" : "off", nf, nfh, g_fnowOk ? "" : "; sites FNOW failed: ", g_fnowOk ? "" : g_fnowWhy, g_cfg.fightWarp ? "ON" : "off", nar, nat,
        g_warpOk ? "" : "; WARP: ", g_warpOk ? "" : g_warpWhy, g_cfg.arenaCapture);
    Log("Rematch: boss gates (door / box exclusive rights) %s%s", GateOk() ? "on" : "OFF: ", GateOk() ? "" : GateWhy());
    Log("Rematch: arena spawn (start point override, FightNowSpawn %d) %s%s", g_cfg.fightSpawn, SpawnOk() ? "on" : "OFF: ", SpawnOk() ? "" : SpawnWhy());
}
}  // namespace
bool Prepare() {
    const wchar_t* ini = IniPath();  // B8 (audit M20): no [Rematch] Enable any more: the Mods page entry is the only on/off
    g_cfg.hiddenDuels = IniInt(L"Rematch", L"HiddenDuels", 0) != 0;
    g_cfg.directStart = IniInt(L"Rematch", L"DirectStart", 0) != 0;
    g_cfg.showAll = IniInt(L"Rematch", L"ShowAll", 1) != 0;
    g_cfg.showUnverified = IniInt(L"Rematch", L"ShowUnverified", 0) != 0;
    g_cfg.ignoreProgress = IniInt(L"Rematch", L"IgnoreProgress", IniInt(L"Dev", L"IgnoreProgress", 0)) != 0;  // #256 ([Dev] = old #255 name)
    InstallClearGuard();
    g_cfg.fightNow = IniInt(L"Rematch", L"FightNow", 1) != 0;
    g_cfg.fightWarp = IniInt(L"Rematch", L"FightNowWarp", 1) != 0;
    g_cfg.anyBoss = IniInt(L"Rematch", L"AnyBoss", 1) != 0;
    g_cfg.arenaCapture = IniInt(L"Rematch", L"ArenaCapture", 0) != 0;
    g_cfg.fightSpawn = IniInt(L"Rematch", L"FightNowSpawn", 1) != 0;
    g_cfg.fightAgainDirect = IniInt(L"Rematch", L"FightAgainDirect", 0) != 0;
    Log("Rematch: FightAgainDirect = %d (1 = native gate Fight again requests the boss mission straight away, no trip home; #100232)", g_cfg.fightAgainDirect ? 1 : 0);
    g_cfg.fightSettleMs = IniInt(L"Rematch", L"FightSettleMs", 1000);  // #70586: load end -> "landed" for Fight now (was 3000)
    g_cfg.fightNudgeMs = IniInt(L"Rematch", L"FightNudgeMs", 1000);  // #70586: landed -> warp beside the boss when no fight began and it is out of duel range (was 10000)
    wchar_t stw[512] = {};
    GetPrivateProfileStringW(L"Rematch", L"SelfTest", L"", stw, 512, ini);
    const char* why = nullptr;
    if (!GroupOk("CORE", &why) || !GroupOk("FIGHT", &why) || !GroupOk("PUMP", &why)) {
        Log("Rematch: off - %s", why);
        return false;
    }
    PrepareSites();
    PrepareResumeHold();
    PrepareAmritaKeep();
    G_WAVEMGR = Site("g:WaveMgr");
    if (g_emakiOk) G_INV = Site("g:Inventory");
    int nv = 0;
    if (!PrepareCatalogue(nv)) return false;
    Log("Startup: registering Rematch FIGHT callbacks");
    OnEntry("Character::Create", &HkCoverCreate);
    OnEntry("BossBattleMode", &HkArena);  // player position at every fight start (+ capture); FIGHT is installed below
    OnEntry("IsDeathGroupEnemy", &HkLesson);  // log-only: which lesson group the script is still waiting on
    OnEntry("UI::SetCompassDestinationIndex", &HkDotIndex);  // log-only #106000: the white dot the test walks to
    OnEntry("UI::SetCompassDestination", &HkDot);
    PrepareSelfTest(stw, ini);
    Log("Startup: installing Rematch FIGHT group");
    if (!InstallGroup("FIGHT", &why)) {
        Log("Rematch: off - FIGHT hooks: %s", why);
        return false;
    }
    g_prepared = true;
    PrepareSummary(nv);
    return true;
}

bool Live() { return g_live.load(); }
void SetPumpLive(bool installed) { g_live.store(g_prepared && installed); }
void Pump() { if (Live()) Tick(); }
// B8 (audit M27): the plain flags apply at once: they are read where they are used (list build, route checks, Fight now gates, the
// arena capture hook's own gate). true = this row is live (its value is in effect now).
bool ApplyLiveSetting(int index, bool log) {
    if (index < 0 || index >= kConfigN) return false;
    const auto& d = kConfigSettings[index];
    const int live = brmenu::LiveOf(d.section, d.key);
    if (live == brmenu::kLiveNone) return false;
    const char* t = ConfigValues().values[(size_t)index].text.c_str();
    switch (live) {
    case brmenu::kDirectStart: g_cfg.directStart = brmenu::FlagOf(t, false); break;
    case brmenu::kHiddenDuels: g_cfg.hiddenDuels = brmenu::FlagOf(t, false); break;
    case brmenu::kShowAll: g_cfg.showAll = brmenu::FlagOf(t, true); break;
    case brmenu::kShowUnverified: g_cfg.showUnverified = brmenu::FlagOf(t, false); break;
    case brmenu::kFightNow: g_cfg.fightNow = brmenu::FlagOf(t, true); break;
    case brmenu::kFightNowWarp: g_cfg.fightWarp = brmenu::FlagOf(t, true); break;
    case brmenu::kFightNowSpawn: g_cfg.fightSpawn = brmenu::FlagOf(t, true); break;
    case brmenu::kArenaCapture: g_cfg.arenaCapture = brmenu::FlagOf(t, false); break;
    default: return false;
    }
    if (log) Log("Rematch: menu [%s] %s = %s (applied now)", d.section, d.key, t);
    return true;
}

std::atomic<int> g_gateStart{-1};
bool GateStartOn() {
    int v = g_gateStart.load();
    if (v < 0) { v = IniInt(L"Rematch", L"GateStart", 0) != 0; g_gateStart.store(v); }
    return v != 0;
}
bool GateStartNow(int row) { return GateStartOn() && g_cfg.fightWarp && WarpOk() && row >= 0 && (size_t)row < Rows().size() && rcore::GatePointOf(Rows()[(size_t)row]).ok; }
void GateStartToggle() {
    const bool on = !GateStartOn();
    g_gateStart.store(on);
    const wchar_t* ini = IniPath();
    const bool saved = ini && ini[0] && WritePrivateProfileStringW(L"Rematch", L"GateStart", on ? L"1" : L"0", ini);
    Log("Rematch: start before the boss gate %s%s", on ? "ON" : "OFF", saved ? "" : " (not saved: the ini cannot be written)");
}

// ---- what other files may read ----
namespace at {
uintptr_t MissionCleared() { return F_CLEARED; }
uintptr_t OpenReplay() { return F_OPENREPLAY; }
uintptr_t RequestById() { return F_REQBYID; }
uintptr_t CharMgr() { return G_CH; }
uintptr_t ClearDb() { return G_CLEAR; }
uintptr_t DataDb() { return G_DATA; }
uintptr_t GameMain() { return G_GM; }
uintptr_t Inventory() { return G_INV; }
uintptr_t MenuMgr() { return G_MENUMGR; }
uintptr_t MissionMgr() { return G_MS; }
uintptr_t NetMgr() { return G_NET; }
uintptr_t PlayMode() { return G_PM; }
uintptr_t PlayerTab() { return G_PT; }
uintptr_t MissionQueue() { return G_QUEUE; }
uintptr_t WaveMgr() { return G_WAVEMGR; }
uintptr_t RequestReturn() { return F_REQRETURN; }
}
bool EmakiOk() { return g_emakiOk && BrTripsScrolls(); }
bool FnowOk() { return g_fnowOk; }
bool RaOk() { return g_raOk; }
bool WarpOk() { return g_warpOk; }
const char* EmakiWhy() { return g_emakiOk ? "Picture Scrolls need the Trips tool" : g_emakiWhy; }
const char* FnowWhy() { return g_fnowWhy; }
const char* RaWhy() { return g_raWhy; }
const char* WarpWhy() { return g_warpWhy; }
const FreshLayout& FreshAt() { return g_freshAt; }
bool ExitOk() { return g_exitOk; }
const char* ExitWhy() { return g_exitWhy; }
const Cfg& Config() { return g_cfg; }
}  // namespace rematch
}  // namespace addon
