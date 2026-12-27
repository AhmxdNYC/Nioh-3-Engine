#define _CRT_SECURE_NO_WARNINGS  // rematch.cpp uses sscanf; this file builds it at /W4
// Test the real rematch UI model and the hook's input decision helper without game calls.
// BR_SOULCORE stays 0 here (no soul-core bodies to link). Since the 2.0.28 page moves (904f1d380, 2682b1444) Soul cores is the only
// case of menu/sub_pages_menu.h's SubPageHasRows / SubAddPage, so with 0 those two compile to an empty switch and an unused
// parameter / local (C4065 / C4100 / C4189). Release builds pass /DBR_SOULCORE=1 (build.bat) and do not see them.
#include <map>
#include <set>
#include <string>
#include "../../common/tool_bind.h"
#include "../../shared/abi/bosses_abi.h"
#include "../../shared/abi/trips_abi.h"
#include "../../common/tests/reset_fake.h"
// The tools as this test wants them: none until it puts one here.
static std::map<std::string, const void*> g_testTools;
static const void* TestToolGet(const char* name, uint32_t, const char*) { const auto f = g_testTools.find(name); return f == g_testTools.end() ? nullptr : f->second; }
#define N3ToolGet TestToolGet
static std::set<std::string> g_testFavs;  // the Bosses tool's list
static int TestFavHas(const char* id) { return (int)g_testFavs.count(id); }
static int TestFavSet(const char* id, int on) { if (on) g_testFavs.insert(id); else g_testFavs.erase(id); return 1; }
#pragma warning(push)
#pragma warning(disable : 4065 4100 4189 4505)  // 4505: move_catalog.h helpers rematch.cpp no longer calls since S25 (Soul Cores left)
#include "../one/rematch.cpp"
#include "../one/rm_say.cpp"
#include "../one/rm_start.cpp"
#include "../one/rm_rows.cpp"
#include "../one/rm_attempt.cpp"
#include "../one/rm_calls.cpp"
#include "../one/rm_level.cpp"
#include "../one/rm_warp.cpp"
#include "../one/rm_waves.cpp"
#include "../one/rm_fight.cpp"
#include "../one/rm_scroll.cpp"
#include "../one/rm_cover.cpp"
#include "../one/rm_again.cpp"
namespace addon::rematch { void EndBoxTick() {} }  // endbox_test.cpp
#include "../one/rm_arena.cpp"
#include "../one/rm_reach.cpp"
#include "../one/rm_amrita.cpp"
#include "../one/rm_menu.cpp"
#include "../one/rm_menu_rows.cpp"
#include "../one/rm_commands.cpp"
#pragma warning(pop)
#include "../one/vmargs.cpp"  // real addon::VmArgs; main.cpp is not compiled here (#158972)

namespace addon {
// Test stub: the rematch.cpp call site needs it to link; the harness never installs a retarget.
bool InstallCallRetargetAt(uint8_t*, const char*, void*, void**, const char**) { return false; }
uint8_t* CallStub(void*) { return nullptr; }
Image g_img = {};
void Log(const char*, ...) {}
wchar_t testIni[MAX_PATH]{};
const wchar_t* IniPath() { return testIni; }
wchar_t testDir[MAX_PATH]{};
const wchar_t* ModDir() { return testDir; }
std::wstring DataPath(const wchar_t* name) { return std::wstring(testDir) + (name ? name : L""); }
int IniInt(const wchar_t* section, const wchar_t* key, int def) { return testIni[0] ? (int)GetPrivateProfileIntW(section,key,def,testIni) : def; }
bool uiReads = false;
bool Copy(void* out, uint64_t address, size_t n) {
    if (!uiReads) return false;
    __try { memcpy(out, reinterpret_cast<const void*>(address), n); return true; }
    __except(EXCEPTION_EXECUTE_HANDLER) { return false; }
}
bool WrU32(uint64_t, uint32_t) { return false; }
bool WrBytes(uint64_t, const void*, size_t) { return false; }
void Hex(char*, size_t, uint64_t, size_t) {}
uintptr_t Site(const char*) { return 0; }
bool GroupOk(const char*, const char**) { return false; }
void OnEntry(const char*, Handler) {}
bool InstallEntry(const char*, Handler, const char**) { return false; }
bool InstallGroup(const char*, const char**) { return false; }
bool InstallVeto(const char*, bool (*)(int), const char**) { return false; }
bool InstallPump(void (*)(), const char**) { return false; }
bool InstallCallRetarget(const char*, void*, void**, const char**) { return false; }
// One boss' difficulty is Boss Rush's (one/host.h, bossrush.cpp): not compiled here
int HostTierNow() { return 0; }
const char* HostTierName() { return "Default"; }
const char* HostTierWhy() { return nullptr; }
const char* HostTierHelp() { return ""; }
const char* HostRhythmNote() { return ""; }
const char* HostRhythmHelp() { return ""; }
void HostTierStep(int) {}
// "Reset to defaults": the Menu tool's own service code, One boss's pages only
const N3Reset* HostReset() {
    static const N3ResetOwner own = {sizeof own, 0, "BossRush", "Boss Rush", nullptr, [](int32_t p) -> int32_t { return OneDiffer(p); }, [](int32_t p) -> int32_t { return OneReset(p); }, nullptr};
    static const N3Reset r = {fakereset::Api(), fakereset::Api()->add(&own), &own};
    return &r;
}
namespace fight {
volatile LONG g_fights = 0, g_active = 0, g_ends = 0;
void LastFightPlacements(char* b, size_t n) { if (n) b[0] = 0; }
double Now() { return 0; }
void ForceEnd(const char*) {}  // f7fed86 LeaveArena (stub so the harness links again)
void ConfirmNativeWin(uint32_t) {}
bool CloseBossMode(const char*) { return false; }  // #107117 FightAgainDirect (stub so the harness links again, #150962)
bool BossModeOpen() { return false; }
}
}
extern "C" unsigned int Nioh3BossRematch_FormUseTick() { return 0; }

// A Trips tool that is there and has nothing running. Only the fields the menu asks; `size` says how new it is.
static N3TripsApi g_fakeTrips;
static void TripsThere(bool scrolls) {
    N3TripsApi& t = g_fakeTrips;
    t.hdr.version = scrolls ? N3_TRIPS_VERSION : 2;
    t.hdr.size = (uint32_t)(scrolls ? sizeof t : offsetof(N3TripsApi, trip_began));
    t.state = [] { return 0; };
    t.return_home = [] { return 0; };
    t.leave_arena = [] { return 0; };
    t.label = [](const N3TripLabel*) { return 1; };
    t.preload = [](uint32_t) {};
    t.preload_cancel = [] {};
    t.prewarm_pending = [] { return 0; };
    t.setting = [](int) { return -1; };
    t.gear_refusal = [](uint32_t, int) -> const char* { return nullptr; };
    t.scroll_map = [] { return (int)N3SCROLL_MAP_OWN; };
    t.scroll_restore = [](const char*) { return 1; };
    t.scroll_record = [](int, N3ScrollRecord*) { return 0; };
    t.scroll_arena_state = [] { return (int)N3SCROLL_ARENA_NONE; };
    g_testTools[N3_TRIPS_SVC] = &t;
}

#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); return 1; } } while (0)
int main() {
    using namespace addon::rematch;
    CHECK(g_cfg.fightNow && g_cfg.fightWarp && g_cfg.fightSpawn);
    wchar_t tempPath[MAX_PATH]{};
    CHECK(GetTempPathW(MAX_PATH,tempPath) && GetTempFileNameW(tempPath,L"n3d",0,addon::testIni));
    wcscpy_s(addon::testDir, tempPath);
    // Actual Prepare reads a private temporary INI. B8 (audit M20): [Rematch] Enable is no switch any more (the Mods page is the only
    // on/off): an old Enable = 0 left in an ini is ignored and the flags are read.
    CHECK(WritePrivateProfileStringW(L"Rematch",L"Enable",L"0",addon::testIni));
    g_cfg.fightNow=false; g_cfg.fightWarp=false;
    CHECK(!Prepare() && g_cfg.fightNow && g_cfg.fightWarp);
    CHECK(WritePrivateProfileStringW(L"Rematch",L"Enable",nullptr,addon::testIni));
    // GroupOk stub refuses hook installation after actual defaults are read.
    CHECK(!Prepare() && g_cfg.fightNow && g_cfg.fightWarp && g_cfg.fightSpawn);
    CHECK(WritePrivateProfileStringW(L"Rematch",L"FightNow",L"0",addon::testIni));
    CHECK(WritePrivateProfileStringW(L"Rematch",L"FightNowWarp",L"0",addon::testIni));
    CHECK(!Prepare() && !g_cfg.fightNow && !g_cfg.fightWarp && g_cfg.fightSpawn);
    CHECK(DeleteFileW(addon::testIni)); addon::testIni[0]=0;
    g_live.store(true);  // UI fixture only; no game/pump is started
    g_cfg.showAll = true;
    g_cfg.showUnverified = true;  // #14336 item 10: the legacy Practice Yamagata row is shown only with ShowUnverified = 1
    for (int i = 0; i < 25; ++i) {
        Row row = {};
        snprintf(row.name, sizeof(row.name), "Boss %02d", i);  // #97578: zero-padded so the 1.8.14 A-Z sort (#95418) keeps catalogue order
        row.route = rcore::kR;
        row.fightStart = 7;
        g_rows.push_back(row);
        g_status[(size_t)i].store(2);
    }
    UiOpen();
    CHECK(g_uiPages.page == uRoot); g_sel = 1; CHECK(!UiAct());  // user #13223: root = Settings / Boss Matches / Close (Training's tabs are Training's own, 2682b1444)
    CHECK(g_uiPages.page == uRematch);
    int it[kMaxRows + 4];
    constexpr int kFilterAt = 4, kBossAt = 5, kBackAt = 32;  // One boss: difficulty, the boss rhythm, Journey, Fight options, the list filter, then the bosses
    {
        const int fn = Items(it, kMaxRows + 4);
        CHECK(fn == kBackAt + 1 && it[0] == kItTier && it[1] == kItRhythm && it[2] == kItJourney && it[3] == fightopt::kItOpen && it[kFilterAt] == kItListFilter && it[kBackAt - 1] == kItSettings);  // filter + 25 bosses + Practice + Startup settings + Back
        for (int i = 0; i < 25; ++i) CHECK(it[kBossAt + i] == i);
        CHECK(it[kBackAt - 2] == kItPractice && it[kBackAt] == kItBack);
        CHECK(g_listStop == 0);
    }
    {   // #97578: the list is one case-insensitive A-Z run (human #95418), not catalogue order
        char keep0[sizeof g_rows[0].name], keep1[sizeof g_rows[1].name];
        strcpy_s(keep0, g_rows[0].name); strcpy_s(keep1, g_rows[1].name);
        snprintf(g_rows[0].name, sizeof g_rows[0].name, "Zeta");
        snprintf(g_rows[1].name, sizeof g_rows[1].name, "alpha");
        const int fn = Items(it, kMaxRows + 4);
        CHECK(fn == kBackAt + 1 && it[kFilterAt] == kItListFilter && it[kBossAt] == 1 && it[kBossAt + 1] == 2 && it[kBossAt + 23] == 24 && it[kBossAt + 24] == 0);
        strcpy_s(g_rows[0].name, keep0); strcpy_s(g_rows[1].name, keep1);
        CHECK(Items(it, kMaxRows + 4) == kBackAt + 1 && it[kBossAt] == 0 && it[kBossAt + 1] == 1);
    }
    g_sel = kBossAt + 10;  // catalogue row 10 is still item 10
    CHECK(!UiAct() && g_uiPages.page == uActions && g_uiBoss == 10);
    // the page of one boss: Fight now, Shrine, difficulty, the boss rhythm, Journey, Back
    CHECK(Items(it, kMaxRows + 4) == 6 && it[0] == kItFight + 10 && it[1] == kItShrine + 10 && it[2] == kItTier && it[3] == kItRhythm && it[4] == kItJourney && it[5] == kItBack);
    g_confirm = 10;
    CHECK(!UiBack() && g_confirm == -9 && g_uiPages.page == uActions);
    CHECK(!UiBack() && g_uiPages.page == uRematch && g_sel == kBossAt + 10);
    UiMove(10);
    UiMove(10);
    CHECK(g_sel == kBackAt);  // filter + 25 bosses + Practice + Startup settings + Back: paging clamps on Back
    snprintf(g_rows[3].region, sizeof g_rows[3].region, "Sengoku");
    snprintf(g_rows[4].region, sizeof g_rows[4].region, "Heian");
    g_rows[5].route = rcore::kE;
    snprintf(g_rows[5].region, sizeof g_rows[5].region, "Sengoku");
    g_rows[5].emakiIndex = 1;
    g_rows[10].missionId = 99;
    for (auto& r : g_rows) r.confirmed = true;  // #99050: catalogue 'confirmed' date on every row but 7 and 8
    g_rows[7].confirmed = g_rows[8].confirmed = false;
    g_sel = kFilterAt;
    CHECK(!UiAct() && g_uiPages.page == uRematch && g_listStop == 1 && g_sel == kFilterAt);  // A cycles; these test rows are not multi-boss rosters
    {
        const int fn = Items(it, kMaxRows + 4);
        for (int i = 0; i < fn; ++i) CHECK(it[i] < 0 || it[i] >= kItFight);
        CHECK(strcmp(ListFilterLabel(), "Multi") == 0);
    }
    UiChange(1);  // Heian: era stops are A-Z since human #95175 (#97578), so Heian comes before Sengoku
    CHECK(g_listStop == 2 && g_sel == kFilterAt);
    {
        const int fn = Items(it, kMaxRows + 4);
        int bosses = 0;
        for (int i = 0; i < fn; ++i) if (it[i] >= 0 && it[i] < kItFight) { CHECK(it[i] == 4); ++bosses; }
        CHECK(bosses == 1);
        CHECK(strcmp(ListFilterLabel(), "Heian") == 0);
    }
    UiChange(1);  // Sengoku, including the scroll of that era
    CHECK(g_listStop == 3);
    {
        const int fn = Items(it, kMaxRows + 4);
        int bosses = 0;
        for (int i = 0; i < fn; ++i) if (it[i] >= 0 && it[i] < kItFight) { CHECK(it[i] == 3 || it[i] == 5); ++bosses; }
        CHECK(bosses == 2);
    }
    UiChange(1);  // #99050 human #84670: Not recently confirmed (Boss Matches) = rows with no catalogue confirmed date
    CHECK(strcmp(ListFilterLabel(), "Not recently confirmed") == 0);
    {
        const int fn = Items(it, kMaxRows + 4);
        int bosses = 0;
        for (int i = 0; i < fn; ++i) if (it[i] >= 0 && it[i] < kItFight) { CHECK(it[i] == 7 || it[i] == 8); ++bosses; }
        CHECK(bosses == 2 && it[kBossAt] == 7);
    }
    UiChange(1);  // Scrolls: the scroll's item id is still 5, so Fight now is kItFight + 5
    {
        const int fn = Items(it, kMaxRows + 4);
        int bosses = 0;
        for (int i = 0; i < fn; ++i) if (it[i] >= 0 && it[i] < kItFight) { CHECK(it[i] == 5); ++bosses; }
        CHECK(bosses == 1 && it[kBossAt] == 5);
        g_sel = kBossAt;
        CHECK(!UiAct() && g_uiPages.page == uActions && g_uiBoss == 5);
        CHECK(Items(it, kMaxRows + 4) == 3 && it[0] == kItFight + 5);
        CHECK(!UiBack() && g_uiPages.page == uRematch);
    }
    g_sel = kFilterAt;
    UiChange(1);  // Favorites, none marked yet: only the filter row and the rows below the list
    CHECK(strcmp(ListFilterLabel(), "Favorites") == 0);
    {
        const int fn = Items(it, kMaxRows + 4);
        for (int i = 0; i < fn; ++i) CHECK(it[i] < 0 || it[i] >= kItFight);
    }
    UiChange(1);  // back to All
    CHECK(g_listStop == 0);
    {
        const int fn = Items(it, kMaxRows + 4);
        CHECK(fn == kBackAt + 1 && it[kBossAt] == 0 && it[kBossAt + 10] == 10);
    }
    // The only hosted tab Boss Rematch still draws: Boss Matches (1). Training (2) and Player (3) are Training's own tabs since
    // 2682b1444 (page.Training / page.Training.Player); Soul Cores (5) is Nioh3SoulCores' page.SoulCores since S25 (73fb4bbd0):
    // UiOpenAt(2 / 3 / 5) is the Boss tab now (rematch.cpp UiOpenAt / TabOfPages).
    g_listStop = 4;
    UiOpenAt(5);
    CHECK(g_listStop == 4 && g_uiPages.page == uRematch && TabOfPages(g_uiPages) == 1);  // no Soul Cores page in Boss Rematch; the filter stays
    UiOpenAt(1);
    CHECK(g_listStop == 4 && g_uiPages.page == uRematch && TabOfPages(g_uiPages) == 1);
    UiOpenAt(2); CHECK(g_uiPages.page == uRematch && TabOfPages(g_uiPages) == 1);  // no Training page in Boss Rematch any more
    UiOpenAt(3); CHECK(g_uiPages.page == uRematch && TabOfPages(g_uiPages) == 1);  // no Player page either
    { // #83530: resets are selectable actions above Back; arrows cannot trigger them (a settings group page; Player moved to Training)
        g_uiPages.Reset(); g_uiPages.page = uSettingFirst; const int count=Items(it,kMaxRows+4);
        CHECK(count>=2&&it[count-2]==N3_RESET_ROW+uSettingFirst&&it[count-1]==kItBack);
        g_sel=count-2;strcpy_s(g_msg,"unchanged");UiChange(1);CHECK(!strcmp(g_msg,"unchanged"));UiChange(-1);CHECK(!strcmp(g_msg,"unchanged"));
        CHECK(!UiAct()&&strstr(g_msg,"at its default already"));
        UiOpenAt(1);const int nc=Items(it,kMaxRows+4);for(int i=0;i<nc;++i)CHECK(it[i]<N3_RESET_ROW); // no fight setters exposed by this fixture
        for(int group=0;group<kConfigGroupN;++group) {
            g_uiPages.page=uSettingFirst+group;const int ns=Items(it,kMaxRows+4);
            CHECK(ns>=2&&it[ns-2]==N3_RESET_ROW+uSettingFirst+group&&it[ns-1]==kItBack);
        }
        UiOpenAt(1);
    }
    {  // #79226: LB / RB back to a hosted tab restores its page, row, boss and filter; the plain open still starts at the root
        // Boss Matches is Boss Rematch's only hosted tab since S25: leaving it for an EngineFix tab calls nothing here, and coming
        // back with resume (UiOpenAt(1, true) -> UiOpen remembers, then restores) lands on the same page, row, boss and filter
        UiOpenAt(1); g_uiPages.Enter(uActions, 8); g_sel = 3; g_uiBoss = 5; g_listStop = 2;
        UiOpenAt(1, true);
        CHECK(g_uiPages.page == uActions && g_uiPages.depth == 1 && g_sel == 3 && g_uiBoss == 5 && g_listStop == 2);
        UiOpenAt(1); CHECK(g_uiPages.page == uRematch && g_uiPages.depth == 0);  // plain open = root
        UiOpenAt(1, true);
        CHECK(g_uiPages.page == uRematch);  // the Boss tab was left at its root by the plain open
        g_listStop = 4;
    }
    UiOpen();
    CHECK(g_listStop == 4);  // closing and reopening keeps the filter; a game restart is what puts it back on All
    g_uiPages.Enter(uRematch, 1);  // the checks above reopen at the root; the next press still leaves Boss Matches
    g_listStop = 0;
    g_sel = kBossAt;
    {
        UiRow rows[8]; char footer[240];
        CHECK(UiFill(rows, 8, footer, sizeof footer) > 0);
        CHECK(strstr(footer, "PgUp/PgDn skips ten rows") != nullptr);
        CHECK(strstr(footer, "LB/RB switches tab") != nullptr);
        CHECK(strstr(footer, "LB/RB or PgUp") == nullptr);
    }
    g_rows[3].region[0] = 0;
    g_rows[4].region[0] = 0;
    g_rows[5].route = rcore::kR;
    g_rows[5].region[0] = 0;
    g_rows[5].emakiIndex = -1;
    g_rows[10].missionId = 0;
    g_listStop = 0;
    g_sel = kBackAt;
    CHECK(!UiAct() && g_uiPages.page == uRoot);
    CHECK(UiBack());
    UiOpen();
    UiMove(-1);
    CHECK(UiAct());  // explicit Close at root
    UiOpen(); g_sel = 1; UiAct(); g_sel = kBossAt; UiAct();  // catalogue boss 0
    g_cfg.fightNow = true; g_fnowOk = true;
    CHECK(Items(it, kMaxRows + 4) == 6 && it[0] == kItFight && it[1] == kItShrine && it[2] == kItTier && it[3] == kItRhythm && it[4] == kItJourney && it[5] == kItBack);  // no Training: no Training rows
    UiRow rows[24]; char footer[240];
    CHECK(UiFill(rows, 24, footer, sizeof(footer)) > 0);
    CHECK(strstr(rows[0].text, "Boss actions") != nullptr);

    // Actual menu actions: visible native practice, two presses to start,
    // cancellation, and owned return before the generic active-start gate.
    Row& practice = g_rows[0];
    strcpy_s(practice.id, "R1CBC"); practice.missionId = 0x1CBC;
    practice.placement = 65092; practice.fightStart = 67064; practice.world = 0x4B;  // its world in the shipped catalogue
    uint8_t gm[0x600]{}, pt[0x1400]{}, ms[0x40]{}, mgr[16]{}, ch[0x2D00]{}, pm[0x40]{}, net[0x200]{}, queue[3*0x58]{};
    uint64_t pgm=(uint64_t)gm, ppt=(uint64_t)pt, pms=(uint64_t)ms, pmgr=(uint64_t)mgr;
    uint64_t pch=(uint64_t)ch, ach=(uint64_t)&pch, ppm=(uint64_t)pm, pnet=(uint64_t)net, player=1;
    memcpy(pt+0xCD*0x18,&player,8); memcpy(mgr+8,&pms,8);
    uint32_t retry=67064, mission=0x1111; memcpy(ms+0x14,&retry,4); memcpy(ms+0x28,&mission,4);
    G_GM=(uint64_t)&pgm; G_PT=(uint64_t)&ppt; G_MS=(uint64_t)&pmgr; G_QUEUE=(uint64_t)queue;
    G_CH=(uint64_t)&ach; G_PM=(uint64_t)&ppm; G_NET=(uint64_t)&pnet;
    addon::uiReads=true; g_lastTick=Ms(); g_qChangedAt=Ms()-10001;
    // Every boss has exactly two stable choices, including unavailable routes.
    UiOpen(); g_sel = 1; UiAct(); g_sel = kBossAt; UiAct();  // catalogue boss 0
    auto shown = [&](const char* text) {
        const int count = UiFill(rows,24,footer,sizeof(footer));
        for (int i=0;i<count;++i) if (strstr(rows[i].text,text)) return true;
        return false;
    };
    CHECK(Items(it,kMaxRows+4)==6 && it[0]==kItFight && it[1]==kItShrine && it[2] == kItTier && it[3] == kItRhythm && it[4] == kItJourney && it[5] == kItBack);
    CHECK(!shown("Replay mission:"));
    // Training is its own mod: none of its rows here
    CHECK(!shown("Train here") && !shown("Train in this arena") && !shown("Idle"));
    g_sel = 0; g_msg[0] = 0; g_confirm = -9;
    g_cfg.fightNow=false;
    CHECK(shown("Fight now") && shown("Shrine before the boss") && shown("FightNow = 1"));
    g_sel=0; CHECK(!UiAct() && !g_req && strstr(g_msg,"Fight now is off"));
    g_sel=1; CHECK(!UiAct() && !g_req && strstr(g_msg,"Fight now is off"));
    g_cfg.fightNow=true; practice.atFight=true; g_confirm=-9;
    CHECK(Items(it,kMaxRows+4)==6 && shown("no separate shrine"));
    CHECK(!UiAct() && !g_req && strstr(g_msg,"no separate shrine"));
    g_sel=0; CHECK(!UiAct() && UiAct() && (g_req.load()&0xFF)==kReqFight); g_req=0;
    // no Trips tool here: a gear-stripping arena (and one whose world nobody knows) says so on both rows and never starts
    practice.atFight=false; g_confirm=-9;
    for (int world : {0xDF, -1}) {
        practice.world=world;
        for (g_sel=0; g_sel<2; ++g_sel) { g_msg[0]=0; CHECK(!UiAct() && !UiAct() && !g_req && strstr(g_msg,"takes your items and gear")); }
    }
    practice.world=0x4B;
    practice.atFight=false; practice.fightStart=0; g_confirm=-9;
    CHECK(shown("no start point"));
    g_sel=0; CHECK(!UiAct() && !g_req); g_sel=1; CHECK(!UiAct() && !g_req);
    practice.fightStart=67064; practice.route=rcore::kX;
    CHECK(Items(it,kMaxRows+4)==6 && shown("replayable missions only"));
    CHECK(!UiAct() && !g_req); g_sel=0; CHECK(!UiAct() && !g_req);
    practice.route=rcore::kR; g_cfg.fightWarp=false;
    CHECK(shown("arena warp off")); CHECK(!UiAct() && !g_req);
    g_sel=1; CHECK(!UiAct() && UiAct() && (g_req.load()&0xFF)==kReqShrine); g_req=0;
    g_cfg.fightWarp=true; g_warpOk=true; practice.arenaOk=true; g_confirm=-9; g_sel=0;
    CHECK(!UiAct() && UiAct() && (g_req.load()&0xFF)==kReqFight); g_req=0;
    // Picture Scroll row: Fight now posts that record. Train here and shrine do not.
    {
        const Row saved = practice;
        const bool emakiWas = g_emakiOk;
        practice.route = rcore::kE;
        practice.emakiIndex = 3;
        practice.missionId = 0xCC96;
        g_emakiOk = true;
        g_cfg.fightNow = true;
        g_req = 0; g_confirm = -9; g_msg[0] = 0;
        CHECK(!EmakiOk() && strstr(EmakiWhy(), "Trips tool"));  // a scroll starts through the Trips tool
        UiOpen(); g_sel = 1; UiAct(); g_sel = kBossAt; UiAct();  // this scroll is catalogue boss 0
        CHECK(Items(it, kMaxRows + 4) == 3 && it[0] == kItFight && it[1] == kItShrine && it[2] == kItBack);
        CHECK(shown("Fight now - Picture Scrolls need the Trips tool"));  // without the tool the row says why and starts nothing
        g_sel = 0; CHECK(!UiAct() && !UiAct() && !g_req && strstr(g_msg, "need the Trips tool"));
        TripsThere(true); g_confirm = -9; g_msg[0] = 0;
        CHECK(shown("Fight now (this scroll's waves)"));
        CHECK(!shown("Train here"));
        CHECK(shown("a Picture Scroll has no shrine"));
        g_sel = 1; g_msg[0] = 0; CHECK(!UiAct() && !g_req && strstr(g_msg, "It has no shrine"));
        g_sel = 0; g_msg[0] = 0; g_confirm = -9;
        CHECK(!UiAct() && !g_req && strstr(g_msg, "No item used"));
        CHECK(UiAct() && (g_req.load() & 0xFF) == kReqEmaki && (g_req.load() >> 8) == 1);
        practice = saved;
        g_emakiOk = emakiWas;
        TripsThere(false);
        g_req = 0; g_confirm = -9; g_msg[0] = 0;
        UiOpen(); g_sel = 1; UiAct(); g_sel = kBossAt; UiAct();
        g_sel = 0;
    }
    // A Picture Scroll among other rows, favorites. Real menu calls; rows restored at the end.
    {
        const std::vector<Row> savedRows = g_rows;
        const bool emakiWas = g_emakiOk;
        const int stateWas = g_state.load();
        for (int i = 0; i < 25; ++i) if (i) snprintf(g_rows[(size_t)i].id, sizeof g_rows[(size_t)i].id, "T%02d", i);
        Row& sc = g_rows[7];
        sc.route = rcore::kE; sc.emakiIndex = 2; sc.missionId = 0xCC96; sc.storyMission = 0xCC96;  // the catalogue story_mission of every scroll row
        snprintf(sc.region, sizeof sc.region, "Waves");
        snprintf(sc.name, sizeof sc.name, "Scroll Seven");
        g_rows[8].missionId = 0x2222; snprintf(g_rows[8].region, sizeof g_rows[8].region, "Sengoku");
        g_rows[9].missionId = 0x3333;
        g_emakiOk = true; g_req = 0; g_confirm = -9; g_msg[0] = 0;
        TripsThere(true);
        g_listStop = 0;
        auto indexOf = [&](int item) { const int c = Items(it, kMaxRows + 4); for (int i = 0; i < c; ++i) if (it[i] == item) return i; return -1; };
        auto rowsOn = [&](int base) { int k = 0; const int c = Items(it, kMaxRows + 4); for (int i = 0; i < c; ++i) if (it[i] >= base && it[i] < base + kMaxRows) ++k; return k; };

        CHECK(&ListStopRef() == &g_listStop);

        // 4: Right marks, Left unmarks, by row id, in the list of the Bosses tool.
        static N3BossesApi bosses;
        bosses.hdr.size = sizeof bosses; bosses.hdr.version = N3_BOSSES_VERSION; bosses.fav_has = TestFavHas; bosses.fav_set = TestFavSet;
        g_testTools[N3_BOSSES_SVC] = &bosses;
        // Boss Matches: its own list, its own stop. A still opens the boss, Left / Right never start anything.
        UiOpen(); g_uiPages.page = uRematch;
        g_sel = indexOf(10); CHECK(g_sel > 0);
        UiChange(1);
        CHECK(FavHas("T10") && !g_req && g_uiPages.page == uRematch && strstr(g_msg, "favorite"));
        CHECK(shown("* Boss 10"));
        CHECK(g_testFavs == std::set<std::string>{"T10"});
        UiChange(1);  // already marked: stays marked
        CHECK(FavHas("T10"));
        EnsureListCycle();
        g_listStop = g_listCycle.Stops() - 1;
        CHECK(!strcmp(ListFilterLabel(), "Favorites"));
        CHECK(indexOf(10) == kBossAt && Items(it, kMaxRows + 4) > kBossAt + 1 && it[kBossAt + 1] < 0 && rowsOn(0) == 1);
        // The same id is found after the catalogue moves: rows 10 and 11 swap places.
        std::swap(g_rows[10], g_rows[11]);
        CHECK(rowsOn(0) == 1 && indexOf(11) == kBossAt);
        std::swap(g_rows[10], g_rows[11]);
        CHECK(FavHas("T10") && indexOf(10) == kBossAt);
        g_sel = kBossAt;
        CHECK(!UiAct() && g_uiPages.page == uActions && g_uiBoss == 10 && !g_req);
        CHECK(!UiBack() && g_uiPages.page == uRematch);
        g_sel = kBossAt; UiChange(-1);
        CHECK(!FavHas("T10") && indexOf(10) == -1);
        g_listStop = 0;
        {   // a row without an id cannot be marked
            char keep[sizeof g_rows[10].id]; memcpy(keep, g_rows[10].id, sizeof keep);
            g_rows[10].id[0] = 0;
            g_sel = indexOf(10); UiChange(1);
            CHECK(strstr(g_msg, "no id") && g_testFavs.empty());
            memcpy(g_rows[10].id, keep, sizeof keep);
        }
        g_testTools.erase(N3_BOSSES_SVC);

        // Fight now on a scroll row posts the scroll request; nothing else is on its page.
        UiOpen(); g_uiPages.page = uRematch; g_sel = indexOf(7); CHECK(!UiAct() && g_uiPages.page == uActions && g_uiBoss == 7);
        CHECK(Items(it, kMaxRows + 4) == 3 && !shown("Train here") && !shown("Train in this arena"));
        g_req = 0; g_confirm = -9; g_msg[0] = 0;
        g_sel = indexOf(kItFight + 7);
        CHECK(!UiAct() && !g_req);
        CHECK(UiAct() && (g_req.load() & 0xFF) == kReqEmaki);  // Fight now keeps its waves
        g_req = 0; g_confirm = -9; g_msg[0] = 0;

        const uint32_t missionWas = mission;
        mission = 0xCC96; memcpy(ms + 0x28, &mission, 4);
        g_state.store(kEmaki);

        // The way out (pc #99495): while the scroll runs, Boss Matches lists 'Leave Picture Scroll' (not first).
        // Its end gate offers Fight again first.
        g_et.st = rcore::kEIn; g_activeRow.store(7);
        CHECK(WavesGateNow());
        UiOpen(); g_uiPages.page = uRematch;
        CHECK(indexOf(kItReturnHome) >= 0 && indexOf(kItReturnHome) < indexOf(kItListFilter));  // after the fight-rule rows, before the list
        CHECK(shown("Leave Picture Scroll"));
        UiGatePage();
        CHECK(indexOf(kItFightAgain) == 0 && indexOf(kItReturnHome) >= 1 && shown("Leave Picture Scroll"));
        g_et = {}; g_activeRow.store(-1);
        CHECK(!WavesGateNow());
        UiOpen(); g_uiPages.page = uRematch;
        CHECK(indexOf(kItReturnHome) == -1);  // a normal Boss Matches page, unchanged
        g_et.st = rcore::kEIn; g_activeRow.store(7);

        CHECK(rcore::WaveNudgeDecide(-1, 1, false, 2) == 1 && rcore::WaveNudgeDecide(0, 1, true, 2) == 1 && rcore::WaveNudgeDecide(1, 1, true, 2) == 3);
        mission = missionWas; memcpy(ms + 0x28, &mission, 4);
        g_state.store(stateWas);
        g_rows = savedRows;
        g_emakiOk = emakiWas;
        TripsThere(false);
        g_listStop = 0;
        g_req = 0; g_confirm = -9; g_msg[0] = 0;
        UiOpen(); g_sel = 1; UiAct(); g_sel = kBossAt; UiAct();
        g_sel = 0;
    }
    // Actual hosted confirmation stages only; no request before exact presentation ACK.
    const Row originalPractice=practice;
    practice.missionId=0x1A5E;practice.fightStart=5021112;practice.placement=5027806;
    g_coverReadOk=true;
    mission=0x1A5E;memcpy(ms+0x28,&mission,4);
    CHECK(!CoverBegin(0)&&!g_req&&!g_cover.Active());
    const uint64_t originalMS=G_MS;G_MS=0;
    CHECK(!CoverBegin(0)&&!g_req&&!g_cover.Active());G_MS=originalMS;
    mission=0x1111;memcpy(ms+0x28,&mission,4);
    CHECK(CoverBegin(0)&&!g_req);
    // Current source may change while presentation is pending: recheck before Post.
    CoverPresented(g_cover.token);mission=0x1A5E;memcpy(ms+0x28,&mission,4);
    CoverTick(ReadSnap(),Ms());CHECK(g_cover.phase==transition_cover::Failed&&!g_req);
    g_cover={};g_coverHostAt=0;practice=originalPractice;mission=0x1111;memcpy(ms+0x28,&mission,4);
    g_coverReadOk=true; g_confirm=-9;
    g_attempt={};g_attemptSequence=7; // normal return resets record, never monotonic admission counter
    CHECK(!UiActHosted() && !UiActHosted() && !g_req);
    CoverInfo cover{};CHECK(CoverSnapshot(cover) && cover.phase==transition_cover::AwaitPresent);
    const uint64_t coverToken=cover.token;
    CoverPresented(coverToken+1);CoverTick(ReadSnap(),Ms());CHECK(!g_req);
    // Tick sampled time before a concurrent successful covered Present acquired
    // the cover lock. The historical tick timestamp must not age that newer ACK.
    const uint64_t cachedTick=g_cover.requestedAt;
    while(Ms()<=cachedTick)Sleep(1);
    CoverPresented(coverToken);CHECK(g_coverHostAt>cachedTick);
    CoverTick(ReadSnap(),cachedTick);
    CHECK((g_req.load()&0xFF)==kReqFight && g_cover.issued && g_cover.attempt==8);
    g_attempt.sequence=8;g_sp.st=3;g_sp.rec=0x12345678;g_sp.origFlags=73;
    const auto activeCover=g_cover;
    g_coverHostAt=Ms()+60000;CoverTick(ReadSnap(),Ms());CHECK(g_cover.phase==transition_cover::Failed);
    g_cover=activeCover;g_coverHostAt=Ms()-1500;CoverTick(ReadSnap(),Ms());CHECK(g_cover.phase==transition_cover::Failed);
    g_cover=activeCover;g_coverHostAt=Ms();g_lastTick=Ms()+60000;
    CHECK(CoverSnapshot(cover) && cover.phase==transition_cover::Failed);
    g_cover=activeCover;g_coverHostAt=Ms();g_lastTick=Ms()-1500;
    CHECK(CoverSnapshot(cover) && cover.phase==transition_cover::Failed);
    g_cover=activeCover;g_coverHostAt=Ms();g_lastTick=Ms();
    CoverCancel(coverToken);CHECK(CoverSnapshot(cover) && cover.phase==transition_cover::Cancelled);
    CHECK((g_req.load()&0xFF)==kReqFight && g_attempt.sequence==8 && g_sp.st==3 && g_sp.rec==0x12345678 && g_sp.origFlags==73); // presentation cancel retains native recovery
    // Actual hooks select only the branch created for this exact request/start.
    mission=0x1DEA;retry=4095000;memcpy(ms+0x28,&mission,4);memcpy(ms+0x14,&retry,4);
    g_cover={};CHECK(g_cover.Begin(90,0,mission,retry,4092708,Ms()));
    CHECK(g_cover.Presented(90,Ms())&&g_cover.Issue(8));
    retry=4095001;memcpy(ms+0x14,&retry,4);HkCoverCreate(4097963,0,0,0,nullptr);CHECK(!g_cover.placementEntry);
    retry=4095000;memcpy(ms+0x14,&retry,4);HkCoverCreate(999,0,0,0,nullptr);CHECK(!g_cover.placementEntry);
    HkCoverCreate(4097963,0,0,0,nullptr);CHECK(g_cover.ActorPlacement()==4097963&&g_cover.placementEntry);
    // Real CoverTick + passive player reader: known dead terminates, unknown
    // during loading does not. All native/recovery ownership sentinels survive.
    uint8_t livePlayer[0x400]{},playerStatus[0x50]{};
    uint64_t statusPointer=(uint64_t)playerStatus;memcpy(livePlayer+0x3A0,&statusPointer,8);
    player=(uint64_t)livePlayer;memcpy(pt+0xCD*0x18,&player,8);
    addon::g_img.base=(uint64_t)&ppt-0x4745348;
    g_attempt.evidence=aMatched;g_attempt.mission=mission;g_coverHostAt=Ms();
    int32_t dead=1;memcpy(playerStatus+0x48,&dead,4);
    const auto deathCover=g_cover;
    statusPointer=0;memcpy(livePlayer+0x3A0,&statusPointer,8);CoverTick(ReadSnap(),Ms());CHECK(g_cover.Active());
    statusPointer=(uint64_t)playerStatus;memcpy(livePlayer+0x3A0,&statusPointer,8);
    CoverTick(ReadSnap(),Ms());CHECK(g_cover.phase==transition_cover::Failed&&strstr(g_cover.reason,"Player died"));
    CHECK((g_req.load()&0xFF)==kReqFight&&g_attempt.sequence==8&&g_sp.st==3&&g_sp.rec==0x12345678&&g_sp.origFlags==73);
    g_cover=deathCover;g_attempt.sequence=9;CoverTick(ReadSnap(),Ms());CHECK(strstr(g_cover.reason,"Player died")==nullptr);
    addon::g_img.base=0;player=1;memcpy(pt+0xCD*0x18,&player,8);
    mission=0x1111;retry=67064;memcpy(ms+0x28,&mission,4);memcpy(ms+0x14,&retry,4);
    g_sp={};g_attempt={};
    g_req=0;g_cover={};g_coverHostAt=0;g_coverReadOk=false;
    uint64_t dispatchedToken=0;char dispatchReason[160]{};
    g_coverReadOk=true;g_lastTick=Ms();
    CHECK(!UiTestFight("INVALID",dispatchedToken,dispatchReason,sizeof(dispatchReason))&&!g_req);
    g_status[0]=1;CHECK(!UiTestFight("R1CBC",dispatchedToken,dispatchReason,sizeof(dispatchReason))&&!g_req);
    g_status[0]=2;g_cfg.fightWarp=false;CHECK(!UiTestFight("R1CBC",dispatchedToken,dispatchReason,sizeof(dispatchReason))&&!g_req);
    g_cfg.fightWarp=true;
    CHECK(UiTestFight("R1CBC",dispatchedToken,dispatchReason,sizeof(dispatchReason))&&dispatchedToken&&!g_req);
    CHECK(g_cover.phase==transition_cover::AwaitPresent&&!g_cover.issued);
    CoverCancel(dispatchedToken);g_cover={};g_coverReadOk=false;
    g_status[0]=1; g_confirm=-9; CHECK(!UiAct() && !g_req);
    g_sel=1; CHECK(!UiAct() && !g_req); g_status[0]=2;
    g_cfg.fightWarp=false; practice.arenaOk=false;
    practice.gateId=1; g_gateOk=true; g_sel=0; g_confirm=-9;
    CHECK(!UiAct() && !g_req && strstr(g_msg,"arena warp off"));
    g_cfg.fightWarp=true; CHECK(!UiAct() && !g_req && strstr(g_msg,"no arena position"));
    g_cfg.fightWarp=false;
    practice.gateId=0; g_gateOk=false; g_confirm=-9;
    // B8 (audit M27): every UiOpen re-applies the live [Rematch] flags from the ini (rematch.cpp UiSettingsPrepare / ApplyLiveSetting),
    // so the legacy Practice row's ShowUnverified = 1 is set again after each open here (this fixture has no ini)
    UiOpen(); g_cfg.showUnverified = true; g_sel = 1; UiAct(); g_sel = kBackAt - 2; CHECK(!UiAct() && g_uiPages.page == uPractice);
    CHECK(UiFill(rows,24,footer,sizeof(footer)) > 0 && strstr(footer,"Normal rewards, drops and progression apply"));
    CHECK(strstr(rows[0].text,"Yamagata mission replay"));
    g_status[0]=1; CHECK(!UiAct() && !g_req);
    g_status[0]=2; CHECK(!UiAct() && g_confirm == kItPracticeStart && !g_req);
    CHECK(!UiBack() && g_confirm == -9 && g_uiPages.page == uPractice);
    CHECK(!UiAct() && UiAct() && (g_req.load() & 0xFF) == kReqPractice);
    g_req=0; g_practiceOwned=true; g_activeRow=0; g_attemptPhase=aActive;
    g_state=kInReplay; g_exitOk=true; mission=0x1CBC; memcpy(ms+0x28,&mission,4);
    UiOpen(); g_cfg.showUnverified = true; g_sel = 1; UiAct(); g_sel = kBackAt - 2; CHECK(!UiAct() && g_uiPages.page == uPractice); UiMove(1);
    CHECK(!UiAct() && g_confirm == kItPracticeReturn && !g_req);
    CHECK(UiAct() && (g_req.load() & 0xFF) == kReqPracticeExit);
    g_req=0; g_attemptPhase=aQuarantined;
    CHECK(!UiAct() && !g_req);
    g_attemptPhase=aActive; g_practiceOwned=false;
    CHECK(!UiAct() && !g_req);
    g_attemptPhase=aNone; g_state=kIdle; g_activeRow=-1; addon::uiReads=false;

    {   // a boss without a mission (rm_reach.h): Fight now and the difficulty, no shrine, no Journey; the end page offers the same fight and the way home
        UiOpen(); g_uiPages.page = uRematch; g_listStop = 0;
        Row& r = g_rows[2]; const Row was = r;
        r.route = rcore::kX; r.reach = rcore::kReachField; r.summonChr = 560912; snprintf(r.reason, sizeof r.reason, "You travel to his own place in the world.");
        const int fn = Items(it, kMaxRows + 4); bool listed = false; for (int i = 0; i < fn; ++i) listed |= it[i] == 2;
        CHECK(listed);
        g_uiBoss = 2; g_uiPages.Enter(uActions, 0); g_sel = 0;
        CHECK(Items(it, kMaxRows + 4) == 4 && it[0] == kItFight + 2 && it[1] == kItTier && it[2] == kItRhythm && it[3] == kItBack);
        // a real Carnage floor: the row's help and the usual second A say that a win counts; no page of its own, no difficulty of ours
        r.reach = rcore::kReachCarnage; r.reachAt = 3; snprintf(r.reason, sizeof r.reason, "This is a real Carnage floor. A win counts and is saved. You start on floor 3, at its Floor Boss.");
        UiRow lines[24]; char foot[240]; g_uiPages.Reset(); g_uiPages.page = uRematch; g_msg[0] = 0;
        { const int m = Items(it, kMaxRows + 4); for (int i = 0; i < m; ++i) if (it[i] == 2) g_sel = i; }
        UiFill(lines, 24, foot, sizeof foot); g_uiPages.Enter(uActions, 0); g_sel = 0; CHECK(strstr(foot, "This is a real Carnage floor. A win counts and is saved."));
        CHECK(Items(it, kMaxRows + 4) == 2 && it[0] == kItFight + 2 && it[1] == kItBack);
        CHECK(!ActReachRoute(kItFight + 2, 2, nullptr) && g_uiPages.page == uActions && g_confirm == kItFight + 2 && strstr(g_msg, "A win counts and is saved.") && !g_req);
        CHECK(ActReachRoute(kItFight + 2, 2, nullptr) && g_req); g_req = 0; g_confirm = -9; g_msg[0] = 0;
        r.reach = rcore::kNoReach; CHECK(!strcmp(CanReach(2), r.reason) && Items(it, kMaxRows + 4) == 6);  // no way to him: greyed, with the reason
        CHECK(ReachRunRow() == -1 && ReachOverRow() == -1); g_overRow.store(2); g_runRow.store(2);
        UiGatePage(); CHECK(Items(it, kMaxRows + 4) == 3 && it[0] == kItFightAgainNow && it[1] == kItReturnHome && it[2] == kItBack && GateMode() == 1);
        g_reachState.store(reach::kFighting); CHECK(ReachRunRow() == 2 && ReachFighting());
        g_reachState.store(reach::kOff); g_overRow.store(-1); g_runRow.store(-1); r = was; CHECK(GateMode() == 0);
    }

    // With Rematch disabled, Settings remains available and changes no game state.
    g_live.store(false);
    UiOpen();
    CHECK(Items(it, kMaxRows + 4) == 3 && it[0] == kItSettings && it[1] == kItRootRematch && it[2] == kItBack);  // #13223 (Training / Player: Training's own tabs, 2682b1444)
    g_sel = 1; CHECK(!UiAct() && g_uiPages.page == uRematch);
    CHECK(Items(it, kMaxRows + 4) == 3 && it[0] == fightopt::kItOpen && it[1] == kItSettings && it[2] == kItBack);  // the startup settings (Advanced) stay in reach; nothing to return from
    CHECK(!UiBack() && g_uiPages.page == uRoot && g_sel == 1);
    g_sel = 0; CHECK(!UiAct() && g_uiPages.page == uSettings);
    { const int ns = Items(it, kMaxRows + 4); CHECK(ns == kConfigGroupN + 1 && it[ns - 1] == kItBack); for (int i = 0; i < ns; ++i) CHECK(it[i] != kItSave); }
    for (int i = 0; i < kConfigN; ++i) g_configValues.values[(size_t)i] = {kConfigSettings[i].initial, false};
    UiMove(1);  // Boss Matches group
    CHECK(!UiAct() && g_uiPages.page == uSettingFirst + 1);
    UiChange(1);
    int edited = 0;
    for (int i = 0; i < kConfigN; ++i) if (g_configValues.values[(size_t)i].changed) ++edited;
    CHECK(edited == 1 && !g_live.load());
    int writes = 0;
    g_configValues.Save(kConfigSettings, [&](const wchar_t*, const wchar_t*, const std::wstring&) { ++writes; });
    CHECK(writes == 1);
    CHECK(!UiBack() && g_uiPages.page == uSettings);
    CHECK(!UiBack() && g_uiPages.page == uRoot && UiBack());

    // every page is left by Back / B (keyboard and pad send the same action) and by its own last row, also a page that was opened directly
    for (int p : {(int)uRoot, (int)uBosses, (int)uActions, (int)uSettings, (int)uPractice, (int)uSettingFirst, (int)uSettingFirst + 1, uGate}) {
        const int n = (UiOpen(), g_uiPages.page = p, Items(it, kMaxRows + 4));
        CHECK(n >= 1 && it[n - 1] == kItBack);
        for (int i = 0; i + 1 < n; ++i) CHECK(it[i] != kItBack);
        int k = 0;
        while (!UiBack() && ++k < 8) {}
        CHECK(k < 8);
        UiOpen(); g_uiPages.page = p; g_confirm = -9; g_sel = n - 1;
        CHECK(UiAct() || g_uiPages.page != p);
        const int rowsN = (UiOpen(), g_uiPages.page = p, UiFill(rows, 24, footer, sizeof(footer)));
        for (int i = 0; i < rowsN; ++i) CHECK(!strstr(rows[i].text, "Mod menu   ") && !strstr(rows[i].text, "Close   "));
    }
    puts("ALL PASSED: real Boss UI root/list/actions, confirmation/back and paging");
    return 0;
}
