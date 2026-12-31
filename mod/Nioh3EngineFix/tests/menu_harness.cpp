#define _CRT_SECURE_NO_WARNINGS
// Exercise the real menu.cpp model and input feed; no game, graphics, hooks or files.
#include "menu.cpp"
#include <filesystem>
#include <fstream>
#include <sstream>
#include "../../shared/abi/saves_abi.h"
namespace menu {
#include "menu_our_pages.h"
}
#include "ef_rows_up.h"
#include "menu_places.h"
#include "fake_gamestate.h"
#include "max_latency_fake.h"
// test8: menu tests open the menu many times and expect the first tab each time; reopen-where-left is tested explicitly
// in menu_tabbar_test (g_cfg.rememberPos = 1 there).
static const int g_testRememberOff = (menu::g_cfg.rememberPos = 0, 0);
#include <cstdlib>
#include <map>
#include <string>
#include <vector>

namespace osd {
OverlaySettings& Overlay() { static OverlaySettings o; return o; }
const char* PositionName(int) { return "TopLeft"; }
int OffsetX() { return 0; }
int OffsetY() { return 0; }
int DefaultOffsetY(int) { return 0; }
float CounterScale(unsigned) { return 1; }
struct Rect { float x,y,w,h; uint32_t color; };
std::vector<Rect> drawnRects;
std::vector<std::string> drawnTexts;
void DrawRect(float x, float y, float w, float h, uint32_t color) { drawnRects.push_back({x,y,w,h,color}); }
bool DrawCoverRect(float,float){return true;}
int pictureShows = 0, pictureHides = 0, pictureSwaps = 0; bool pictureWorks = true;  // the new look's picture slot
std::vector<uint8_t> picture; int pictureW = 0, pictureH = 0;
bool MenuPictureSwap(std::vector<uint8_t>& px, int w, int h, int, int) { picture.swap(px); pictureW = w; pictureH = h; ++pictureSwaps; return true; }
void MenuPictureShow(int, int, unsigned, unsigned, float) { ++pictureShows; }
bool MenuPictureHide() { ++pictureHides; return true; }
bool MenuPictureWorks() { return pictureWorks; }
std::vector<float> drawnTextX, drawnTextScale, drawnTextY;
std::vector<uint32_t> drawnTextColor;
float DrawText(float x, float y, const char* text, uint32_t color, float s) { drawnTextY.push_back(y);drawnTextColor.push_back(color);drawnTexts.emplace_back(text);drawnTextX.push_back(x);drawnTextScale.push_back(s);return x; }
}
namespace updatecheck {
std::string testNotice;
int pageOpens=0;
bool wine=false;
std::string folderNotice;
bool RunningUnderWine(){return wine;}
bool CopyFolderNotice(char* dst,size_t n,bool focused){snprintf(dst,n,"%s",focused?folderNotice.c_str():"");return focused&&!folderNotice.empty();}
void OpenPage() { ++pageOpens; }
bool CopyNotice(char* dst, size_t n) { snprintf(dst,n,"%s",testNotice.c_str());return !testNotice.empty(); }
}
#include "perf_stub.h"
namespace fwarp {
int g_modeStub = 0; bool g_fgStub = false, g_failStub = false;
int Mode() { return g_modeStub; }
void SetMode(int m) { g_modeStub = m < 0 ? 0 : m > 2 ? 2 : m; }
bool IsFgActive() { return g_fgStub; }
bool Failed() { return g_failStub; }
}
namespace reports {  // the Reports tool: snapshot + site + folder (#38437 / #43461), the Report box (#64882), Share data (1.8.41)
bool g_ready = true, g_share = false;
int g_snapshots = 0, g_urlOpens = 0, g_folderOpens = 0, g_shareSets = 0, g_sends = 0;
char g_folderPath[260] = {};
std::string g_lastText, g_lastVia;
State g_st = State::Idle;
bool Ready() { return g_ready; }
bool Snapshot(char* p, unsigned cap) { ++g_snapshots; snprintf(p, cap, "stub-report.txt"); return true; }
const char* Url() { return "https://example.invalid/report"; }
bool CopyUrl() { return true; }
void OpenUrl() { ++g_urlOpens; }
void OpenFolder(const char* path) { ++g_folderOpens; snprintf(g_folderPath, sizeof g_folderPath, "%s", path ? path : ""); }
void SetStateF(const char*, const char*, ...) {}  // #183 "game menu gate" snapshot line
bool ShareData() { return g_ready && g_share; }
void SetShareData(bool on) { if (!g_ready) return; g_share = on; ++g_shareSets; }
bool g_asked = true, g_askOk = true;  // the question about data: asked before; the file can keep it
int g_asks = 0, g_listOpens = 0;
bool ShareAsked() { return !g_ready || g_asked || g_share; }
bool AskShare() { if (ShareAsked() || !g_askOk) return false; g_asked = true; ++g_asks; return true; }
void OpenReports() { ++g_listOpens; }
bool Send(const char* t, const char* via, uint64_t, char* msg, size_t cap) {
    if (!g_ready) { snprintf(msg, cap, "%s", kMissing); return false; }
    if (!t || !*t) { snprintf(msg, cap, "Type what went wrong first."); return false; }
    ++g_sends; g_lastText = t; g_lastVia = via ? via : ""; g_st = State::Sent; return true;
}
State Status(char* m, size_t c) { if (m && c) snprintf(m, c, "%s", g_st == State::Sent ? "Sent. Thank you!" : ""); return g_st; }
void ClearStatus() { g_st = State::Idle; }
void NoteInput(const char*, const char*) {}
std::string SentLog() { return {}; }
}
namespace steamtext {
bool Enabled() { return false; }
bool Show(const char*, unsigned) { return false; }
int Poll(char*, size_t) { return 0; }
}
namespace inputlog {  // input ring: not under test here
void ObservePad(int, unsigned, int, int, int, int, int, int) {}
void ObserveKey(const char*, int, int) {}
void ObserveKeyboard(const unsigned char*, int) {}
void ObserveMouse(unsigned, int) {}
void NoteMenu(const char*, const char*, const char*, const char*, const char*) {}
int Count() { return 0; }
int WriteTail(char*, int, int) { return 0; }
bool LastRelease(long long*, long long*) { return false; }
bool AnyDown() { return false; }
}

#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); return 1; } } while (0)
namespace host_fixture {
namespace mb = rematch_menu_bridge;
mb::Snapshot view{};
uint32_t posted = 999;
int postedDown = 0;
uint64_t coveredToken=0;
int Covered(uint64_t,uint64_t token){coveredToken=token;return mb::Accepted;}
bool closeBusy = false; int busyPosts = 0;
int Attach(uint64_t, uint64_t*) { return mb::Accepted; }
int Detach(uint64_t) { return mb::Accepted; }
int Post(uint64_t, uint64_t, uint32_t action) {
    if (closeBusy && action == mb::CloseMenu) return mb::Busy;
    if (busyPosts > 0 && action != mb::CloseMenu) { --busyPosts; return mb::Busy; }  // worker mid-tick holds the bridge lock
    if (action == mb::Down) ++postedDown;
    posted = action; return mb::Accepted;
}
int Copy(uint64_t, mb::Snapshot* out, uint32_t) { *out = view; return mb::Accepted; }
// One boss (Boss Rush's page "page.BossRush.Match") as the menu really reaches it: a Page Provider in a stand-in Core.dll (fake_core.dll, next to the
// exe). The same action mapping as bossrush/one/menu/pages_provider_impl.h, so 'posted' shows the page it opens.
int PvAttach(uint64_t, uint64_t* session) { *session = 7; return mb::Accepted; }
int PvPost(uint64_t s, uint64_t g, uint32_t a) { return Post(s, g, a == N3PG_OPEN ? (uint32_t)mb::OpenRematch : a == N3PG_RESUME ? (uint32_t)mb::ResumeRematch : a); }
int PvCopy(uint64_t s, N3PageSnapshot* out, uint32_t n) { return Copy(s, reinterpret_cast<mb::Snapshot*>(out), n); }
const char* gotoSvc = nullptr;  // the tab the last close asked for (Return gate > Training)
const char* PvGoto(uint64_t) { const char* s = gotoSvc; gotoSvc = nullptr; return s; }
const N3PageProvider provider = {N3_SVC_HDR(N3PageProvider, N3PAGES_VERSION), "BossRush", "One boss",
                                 N3PAGES_REQUIRED_CAPS | N3PG_CAP_COVER, 0, PvAttach, Detach, PvPost, PvCopy, Covered, PvGoto};
HMODULE Core() {
    static HMODULE core = [] {
        wchar_t me[MAX_PATH]; GetModuleFileNameW(nullptr, me, MAX_PATH);
        std::wstring dir(me); dir.resize(dir.rfind(L'\\') + 1);
        CopyFileW((dir + L"fake_core.dll").c_str(), (dir + L"Core.dll").c_str(), FALSE);
        return LoadLibraryW((dir + L"Core.dll").c_str());
    }();
    return core;
}
bool ownTab = false;
void There(bool tab = false) {  // published and the menu's home host; tab: Boss Rush's first page too, the one with the tab
    bool ok = Core() && NIOH3_CORE_HAS_V4(CoreApi());
    ok = ok && CoreApi()->svc_publish("page.BossRush.Match", N3PAGES_VERSION, &provider, (uint32_t)sizeof provider, "BossRush") == 1;
    if (tab) ownTab = true, ok = ok && CoreApi()->svc_publish("page.BossRush.Home", N3PAGES_VERSION, &provider, (uint32_t)sizeof provider, "BossRush") == 1;
    menu::ActivateHome();
    if (!ok || menu::g_activeHost != kHomeHost || menu::g_rematchSession != 7) { puts("FAIL: page.BossRush.Match did not attach"); exit(1); }
}
void Gone() {  // Boss Rush not there
    for (const char* s : {"page.BossRush.Match", "page.BossRush.Home"}) if (Core() && (ownTab || strstr(s, "Match"))) reinterpret_cast<void (*)(const char*)>(GetProcAddress(Core(), "fake_core_unpublish"))(s);
    ownTab = false;
    menu::g_prov[kHomeHost] = {}; menu::UseHost(-1);
}
void Complete(bool open) { ++view.generation; view.flags = mb::HostedReady | (open ? mb::Open : 0u); view.workerTickMs=GetTickCount64(); }
}
// a hosted page made with the page kit, published as "page.Saves"
#include "../../shared/page_kit.h"
namespace svpage {
N3Pk kit;
bool busy=false;  // a save is being switched: notes on this page and on the menu's own ones (pages v5)
int rowN=1;
void Rows(N3Pk*,int,N3PkSink* o){
    n3pk_title(o,"Saves");
    for(int i=1;i<rowN;++i){char t[24];snprintf(t,sizeof t,"Backup %d",i);n3pk_row(o,1+i,0xFFFFFF,t,"");}
    n3pk_row(o,1,0xFFFFFF,"Back up now","");
    if(busy){n3pk_note(o,0xFFFFFF," \t");n3pk_note(o,0xB0D98A,"Switching save: 40%%\t");}
}
const char* Help(N3Pk*,int,int){return busy?"What it does.\nHow it applies.":"One line.";}
int Notes(N3PageLine* o,uint32_t cap,uint32_t bytes,uint32_t* n){
    *n=0;
    if(!busy||!cap||bytes<sizeof *o)return N3PG_OK;
    snprintf(o->row.text,sizeof o->row.text,"Switching save: 40%%");o->row.color=0xB0D98A;*n=1;
    return N3PG_OK;
}
void Act(N3Pk*,int,int,uint32_t){}
const N3PkDef kDef={Rows,Act,Help,0};
int Attach(uint64_t h,uint64_t* s){return n3pk_attach(&kit,h,s);}
int Detach(uint64_t s){return n3pk_detach(&kit,s);}
int Post(uint64_t s,uint64_t g,uint32_t a){return n3pk_post(&kit,s,g,a);}
int Copy(uint64_t s,N3PageSnapshot* o,uint32_t b){return n3pk_copy(&kit,s,o,b);}
int Lines(uint64_t s,uint64_t g,uint32_t f,uint32_t c,N3PageLine* o,uint32_t b,uint32_t* t){return n3pk_lines(&kit,s,g,f,c,o,b,t);}
const N3PageProvider provider={N3_SVC_HDR(N3PageProvider,N3PAGES_VERSION),"Saves","Saves",N3PAGES_REQUIRED_CAPS|N3PG_CAP_TALL|N3PG_CAP_LIST|N3PG_CAP_NOTES,0,Attach,Detach,Post,Copy,nullptr,nullptr,Lines,Notes};
}
// The Saves mod beside the menu: at the title screen its tab is there, otherwise not. false before the first true = no Saves mod at all.
void SavesTab(bool on) {
    static bool there = false;
    if (!there && !on) return;
    if (!there) {
        n3pk_init(&svpage::kit, &svpage::kDef);
        there = host_fixture::Core() && NIOH3_CORE_HAS_V4(CoreApi()) &&
                CoreApi()->svc_publish("page.Saves", N3PAGES_VERSION, &svpage::provider, (uint32_t)sizeof svpage::provider, "Saves") == 1;
        if (!there) { puts("FAIL: page.Saves was not published"); exit(1); }
    }
    CoreApi()->ctx_set(N3CTX_SAVES_PAGE, on ? 1 : 0);
}
// The two services as the Menu tool publishes them: the entries the menu and the overlay fill, called through the published tables.
// The overlay behind them is this program's own table (in the DLL: overlay/osd.cpp; its own test: tools/present_golden).
static std::vector<std::string> g_noticeGot;
static int g_noticeIs = 0;
static int NoticeShow(const char* const* lines, int n, float seconds) {
    g_noticeGot.assign(lines, lines + n);
    g_noticeGot.push_back(std::to_string((int)seconds));
    return 1;
}
static int NoticeDone() { return g_noticeIs; }
static const N3EfStatus* g_statusGot;
static const menu::Overlay kNoticeOnly = {nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, NoticeShow, NoticeDone,
                                          [](const N3EfStatus* st) { g_statusGot = st; return 1; }};
static const N3OverlayApi* g_svcOverlay;
static const N3MenuStateApi* g_svcMenu;
static int KeepService(const char* name, uint32_t version, const void* t, uint32_t size, const char*) {
    if (!strcmp(name, N3_OVERLAY_SVC) && version == N3_OVERLAY_VERSION && size == sizeof(N3OverlayApi)) g_svcOverlay = (const N3OverlayApi*)t;
    if (!strcmp(name, N3_MENUSTATE_SVC) && version == N3_MENUSTATE_VERSION && size == sizeof(N3MenuStateApi)) g_svcMenu = (const N3MenuStateApi*)t;
    return 1;
}
static int ServiceEntries() {  // 0 = right
    using namespace menu;
    static Nioh3CoreApi core{};
    core.version = NIOH3_CORE_API_VERSION;
    core.size = sizeof core;
    core.svc_publish = KeepService;
    core.svc_get = [](const char*, uint32_t, uint32_t*) -> const void* { return nullptr; };  // nobody has the names yet
    CHECK(toolsvc::PublishNow(&core) && g_svcOverlay && g_svcMenu);
    for (const auto* p = (void* const*)&g_svcOverlay->layer_set; p < (void* const*)(g_svcOverlay + 1); ++p) CHECK(*p != nullptr);
    for (const auto* p = (void* const*)&g_svcMenu->game_menu_gate; p < (void* const*)(g_svcMenu + 1); ++p) CHECK(*p != nullptr);
    // the right stick of the last pad read, with its time
    const LONG rx = g_lastStickRx, ry = g_lastStickRy;
    const LONG64 at = g_lastStickMs;
    int x = 1, y = 1;
    uint64_t ms = 0;
    g_lastStickRx = -32768; g_lastStickRy = 32767; g_lastStickMs = 0x123456789ALL;
    g_svcMenu->last_right_stick(&x, &y, &ms);
    CHECK(x == -32768 && y == 32767 && ms == 0x123456789AULL);
    g_svcMenu->last_right_stick(nullptr, nullptr, nullptr);
    g_lastStickRx = rx; g_lastStickRy = ry; g_lastStickMs = at;
    // without an overlay every drawing call says no
    const char* const lines[] = {"one", "two"};
    CHECK(g_svcOverlay->notice_show(lines, 2, 25.0f) == 0 && g_svcOverlay->notice_done() == 0 && g_svcOverlay->layer_live() == 0);
    CHECK(g_svcOverlay->fade_alpha() == -1 && g_svcOverlay->ef_status(nullptr) == 0);
    // the notice box, and what Engine Fix hands over
    g_overlay = &kNoticeOnly;
    const auto* status = reinterpret_cast<const N3EfStatus*>(&core);
    CHECK(g_svcOverlay->ef_status(status) == 1 && g_statusGot == status);
    CHECK(g_svcOverlay->notice_show(lines, 2, 25.0f) == 1 && g_noticeGot.size() == 3 && g_noticeGot[1] == "two" && g_noticeGot[2] == "25");
    CHECK(g_svcOverlay->notice_done() == 0);
    g_noticeIs = 1;
    CHECK(g_svcOverlay->notice_done() == 1);
    g_overlay = nullptr;
    return 0;
}

// Every live value behind the [Menu] rows, by ini key.
static std::map<std::string, std::string> LiveMenu() {
    using namespace menu;
    std::map<std::string, std::string> m = {
        {"Scale", std::to_string(g_cfg.scale)}, {"FreezeGame", std::to_string(g_cfg.freezeGame)}, {"PauseHint", std::to_string(g_cfg.pauseHint)},
        {"GameMenuRepeat", std::to_string(g_cfg.gmRepeat)}, {"GameMenuRepeatSpeed", std::to_string(g_cfg.gmRepeatSpeed)},
        {"HideOverlaysInGameMenus", std::to_string(g_cfg.ovMenuHide)}, {"HideOverlaysInModMenu", std::to_string(g_cfg.ovModMenuHide)}, {"ButtonStyle", std::to_string((int)g_btnStyleIni)},
        {"ControllerDisplay", std::to_string(padviz::g_on)}, {"ControllerDisplaySize", std::to_string(padviz::g_size100)},
        {"ControllerDisplayX", std::to_string(padviz::g_posX)}, {"ControllerDisplayY", std::to_string(padviz::g_posY)},
        {"ControllerDisplayOpacity", std::to_string(padviz::g_opacity100)}, {"ControllerDisplayPressColor", std::to_string(padviz::g_pressRGB)},
        {"InputDisplay", std::to_string(inputhist::g_on)}, {"InputDisplaySide", std::to_string(inputhist::g_side)},
        {"InputDisplayRows", std::to_string(inputhist::g_rows)}, {"PadDebug", std::to_string(paddebug::g_on)}, {"HideGameHud", std::to_string(hudhide::g_want)},
        // no row sets these while the game runs
        {"-layout", std::to_string(g_cfg.layout)}, {"-key", std::to_string(g_cfg.vk)}, {"-gesture", std::to_string(g_cfg.gesture)},
        {"-taps", std::to_string(g_cfg.tapWindowMs) + "," + std::to_string(g_cfg.tapGapMs) + "," + std::to_string(g_cfg.swallowTaps)},
        {"-hold", std::to_string(g_cfg.holdMask) + "," + std::to_string(g_cfg.holdMs)}, {"-esc", std::to_string(g_cfg.escDik)}, {"-pauseSrc", std::to_string(g_cfg.pauseSrc)},
        {"-panel", std::to_string(g_cfg.panelCols) + "," + std::to_string(g_cfg.panelDock) + "," + std::to_string(g_cfg.panelPosX) + "," + std::to_string(g_cfg.panelPosY)},
        {"-look", std::to_string(g_cfg.look) + "," + std::to_string(g_cfg.lookHeightPct) + "," + std::to_string(g_cfg.lookPosY)}};
    for (int i = 0; i < kConfigN; ++i) {
        const int e = hudhide::ElemIndex(kConfigSettings[i].key);
        if (e >= 0) m[kConfigSettings[i].key] = std::to_string(hudhide::g_elemOn[e]);
    }
    return m;
}
// 'menu set <key> 0|1' for every [Menu] row: its own value changes and no other. In the game 'FreezeGame 1' set the text size to 1, and the menu
// was 640 instead of 1408 pixels wide at 2560x1440 from then on.
static int MenuSetRows() {
    using namespace menu;
    const float width = ComputePanelLayout(2560, 1440).w;
    int set = 0;
    for (int i = 0; i < kConfigN; ++i) {
        const auto& d = kConfigSettings[i];
        if (strcmp(d.section, "Menu")) continue;
        const auto was = g_configValues.values[(size_t)i];
        const int hint = g_cfg.pauseHint;
        const bool live = d.apply == setting_ui::Apply::MenuLive && d.kind == setting_ui::Kind::Choice;
        const int now = atoi(was.text.c_str()) ? 1 : 0;
        for (const int value : {1 - now, now}) {
            const auto before = LiveMenu();
            RemoteReq q{};
            snprintf(q.key, sizeof q.key, "%s", d.key); q.set = 1; q.value = value;
            RunRemote(q);
            const auto after = LiveMenu();
            for (const auto& v : after) {
                const bool changed = before.at(v.first) != v.second;
                if (changed && v.first != d.key) printf("  'menu set %s %d' changed %s: %s -> %s\n", d.key, value, v.first.c_str(), before.at(v.first).c_str(), v.second.c_str());
                CHECK(!changed || v.first == d.key);
            }
            if (live && value != now) { ++set; CHECK(q.rc == 0 && before.at(d.key) != after.at(d.key)); }
            if (live && value == now) CHECK(q.rc == 0);
        }
        CHECK(ComputePanelLayout(2560, 1440).w == width);
        g_configValues.values[(size_t)i] = was;
        if (d.apply == setting_ui::Apply::MenuLive) ApplyConfigValue(i);
        g_cfg.pauseHint = hint;
    }
    CHECK(set >= 20);
    {   // a setting the menu has no code for: refused and said, nothing changes
        const auto before = LiveMenu();
        CHECK(!ApplyMenuLive("NoSuchSetting", "x", "1") && LiveMenu() == before);
        const setting_ui::Def d = {"Menu", "NoSuchSetting", "x", "0", setting_ui::Kind::Choice, 0, 0, 0, "0|1", setting_ui::Apply::MenuLive, "", -1, 2, false, ""};
        g_dirty = false;
        CHECK(!RefuseConfig(d, "1") && strstr(g_configReply, "NoSuchSetting") && !g_dirty);
        RemoteReq q{};
        AnswerRefused(q);  // the pipe hears an error
        CHECK(q.rc == -1 && !strncmp(q.reply, "'NoSuchSetting' refused: ", 25));
        q = {};
        AnswerRefused(q);  // once
        CHECK(q.rc == 0 && !q.reply[0]);
    }
    return 0;
}

#define CHECKV(c) do { if (!(c)) { printf("FAIL %d: %s\n", __LINE__, #c); exit(1); } } while (0)
// Every row of Engine Fix's section stands on one page of the tabs, and nothing under Experimental is on as shipped.
template <class Has>
static void OptimizePlaces(Has&& has) {
    using namespace menu;
    int rowsSeen = 0;
    for (int page : {(int)pSettings, (int)pAdvanced, (int)pQolGeneral}) {
        const optpage::List l = optpage::Of(page);
        for (int i = 0; i < l.n; ++i) {
            const int id = optpage::IdOf(l.p[i]);
            CHECKV(id >= 0);
            for (int other : {(int)pSettings, (int)pAdvanced, (int)pQolGeneral}) {
                const optpage::List o = optpage::Of(other);
                for (int j = 0; j < o.n; ++j) CHECKV((other == page && i == j) || optpage::IdOf(o.p[j]) != id);
            }
            if (id < kSettingRow || !places::OwnedBy(id, "EngineFix")) continue;
            // the texts and the value that means off, against the catalog
            const setting_ui::Def* d = places::DefOf(id);
            CHECKV(d != nullptr);
            const char* g = optpage::GroupOf(page, id);
            if (optpage::IsExperimental(g)) CHECKV(!strcmp(d->initial, l.p[i].off));
        }
    }
    int all[kMenuRowCap];
    const int saved = g_pages.page;
    g_pages.page = pAdvanced;
    PageRows(all, false);
    for (int id = 0; id < kCount; ++id) {
        if (!secs::AtPlace(id) || !Visible(id)) continue;
        int n = 0;
        for (int p : {(int)pSettings, (int)pAdvanced, (int)pOvFps, (int)pQolGeneral, (int)pQolParticles}) n += has(p, id);
        if (n != 1) printf("row %d (%s) stands on %d pages\n", id, secs::AtPlace(id)->v2.label, n);
        CHECKV(n == 1);
        ++rowsSeen;
    }
    CHECKV(rowsSeen > 50 && optpage::ExperimentN() == 0);
    // one press switches every experiment off
    g_pages.page = pAdvanced;
    CHECKV(has(pAdvanced, kExpNote) && has(pAdvanced, kExpOff) && ReadOnly(kExpNote));
    Change(kXM1, 0);
    CHECKV(optpage::ExperimentN() == 1);
    Change(kExpOff, 1);
    CHECKV(optpage::ExperimentN() == 1);  // only A
    Change(kExpOff, 0);
    CHECKV(optpage::ExperimentN() == 0);
    g_pages.page = saved;
}
int main() {
    using namespace menu;
    // Update hint is fitted to small viewports and leaves the ordinary reminder intact.
    updatecheck::testNotice = "Update 1.8.0 available: Mod Menu > Update + Page";
    osd::drawnRects.clear(); osd::drawnTexts.clear();
    DrawCornerNote(800, 600, "Mod menu: F10 / Start x3", 0xFFFFFFFF);
    bool updateSeen=false, urlSeen=false, folderSeen=false;
    for (const auto& text : osd::drawnTexts) { updateSeen |= text == updatecheck::testNotice; urlSeen |= text == updatecheck::kSite; folderSeen |= text == "Click: website + updater folder"; }
    CHECK(updateSeen && !urlSeen && !folderSeen);
    CHECK(osd::drawnTexts.size() == 2);
    for (const auto& rect : osd::drawnRects) CHECK(rect.x >= 0 && rect.x + rect.w <= 800.01f);
    for (unsigned width : {320u, 800u, 1280u}) {
        osd::drawnRects.clear(); osd::drawnTexts.clear();
        DrawCornerNote(width, 600, "Mod menu: F10 / Start x3", 0xFFFFFFFF);
        CHECK(osd::drawnTexts.size() == 2 && osd::drawnTexts[1] == updatecheck::testNotice);
        for (const auto& rect : osd::drawnRects) CHECK(rect.x >= 0 && rect.x + rect.w <= width + .01f);
    }
    updatecheck::testNotice.clear();
    osd::drawnRects.clear(); osd::drawnTexts.clear();

    CHECK(!TryUpdateHintClick(false,true,15,15,10,10,20,20));
    CHECK(!TryUpdateHintClick(true,false,15,15,10,10,20,20));
    CHECK(!TryUpdateHintClick(true,true,30,15,10,10,20,20));
    CHECK(TryUpdateHintClick(true,true,10,10,10,10,20,20));
    CHECK(updatecheck::pageOpens == 1);
    {   // human #150388 / TASK #150390: Patch notes tab = releases from the generated GitHub notes, report tags, own reports in gold
        using namespace patchnotes;
        const std::vector<std::string> own = ParseOwnRefs("2026-11-30 12:00:00 Nioh3Reports\\report-1.json via=pad bytes=10 http=202 ref=#180 err= dropped=0\r\n"
                                                          "2026-11-30 12:01:00 Nioh3Reports\\report-2.json via=pad bytes=10 http=-1 ref= err= dropped=0\r\n");
        CHECK(own.size() == 1 && own[0] == "#180" && IsOwn(own, "#180") && !IsOwn(own, "#18") && !IsOwn(own, nullptr));
        const Report reps[] = {{"#180", 0, "Player stats page crash", "Player stats page crash fix"}, {"#77", 1, "Soul core ends early", "x"}};
        const char* const bl[] = {"Player stats crash fixed", "A much longer bullet that has to wrap over the fifty-four column panel width of the menu"};
        const Release rel = {"v9.9.9", "2026-11-30", "Summary line.", bl, 2, reps, 2};
        CHECK(OwnCount(rel, own) == 1);
        char v[48]; RowValue(rel, own, v, sizeof v); CHECK(!strcmp(v, "1 of YOUR reports"));
        RowValue(rel, {}, v, sizeof v); CHECK(!strcmp(v, "2 reports answered"));
        const std::vector<Line> ln = Lines(rel, own, 54);
        CHECK(ln.size() >= 6 && ln[0].kind == 2 && ln[0].own && ln[0].text == "* Fixed: YOUR report #180");
        CHECK(ln[2].kind == 2 && !ln[2].own && ln[2].text == "* More logging for a player report #77");
        bool wrapped = false; for (const Line& l : ln) { CHECK(l.text.size() <= 54); wrapped |= l.text.rfind("  ", 0) == 0 && l.kind == 1; }
        CHECK(wrapped);
        CHECK(kReleaseN >= 1 && kReleaseN <= kPatchRelMax && kReleases[0].tag[0] == 'v');
        g_pages.Reset(); g_sel = kPatchNotesRow; Change(kPatchNotesRow, 0);
        CHECK(g_pages.page == pPatchNotes && CurrentTab() == kPatchNotesRow);
        int pr[kMenuRowCap]; const int pn = PageRows(pr, true);
        int relRows = 0; for (int i = 0; i < pn; ++i) relRows += pr[i] >= kPatchRelFirst && pr[i] < kPatchRelFirst + kReleaseN;
        CHECK(relRows == kReleaseN);
        Change(kPatchRelFirst, 0); CHECK(g_pages.page == pPatchRelease && g_patchRel == 0 && !strcmp(PageName(pPatchRelease), kReleases[0].tag));
        const int ln2 = PageRows(pr, true); int lineRows = 0; for (int i = 0; i < ln2; ++i) lineRows += pr[i] >= kPatchLineFirst && pr[i] < kPatchLineFirst + kPatchLineMax;
        CHECK(lineRows >= 1 && lineRows == (int)PatchLines().size());
        char* pdump = nullptr; size_t pdumpLen = 0;
        if (!_dupenv_s(&pdump, &pdumpLen, "N3_PATCH_DUMP") && pdump) {  // TASK #150390 preview: list + release page, real draw code
            const bool wasOpen = g_open; g_open = true;
            g_patchOwn = {"#180"};  // as if this PC had sent report #180
            for (int pass = 0; pass < 2; ++pass) {
                g_pages.Reset(); g_sel = kPatchNotesRow; Change(kPatchNotesRow, 0); g_patchOwn = {"#180"};
                g_sel = kPatchRelFirst;
                if (pass) { Change(kPatchRelFirst, 0); g_sel = kPatchLineFirst; }
                osd::drawnRects.clear();osd::drawnTexts.clear();osd::drawnTextX.clear();osd::drawnTextY.clear();osd::drawnTextColor.clear();osd::drawnTextScale.clear();
                const float sc = DrawImpl(1920u, 1080u);
                const std::string path = std::string(pdump) + (pass ? ".release.txt" : ".list.txt");
                FILE* f = nullptr;
                if (!fopen_s(&f, path.c_str(), "w") && f) {
                    fprintf(f,"S %g %d %d\n",sc,osd::kGlyphW,osd::kGlyphH);
                    for(const auto& r:osd::drawnRects)fprintf(f,"R %g %g %g %g %08X\n",r.x,r.y,r.w,r.h,r.color);
                    for(size_t i=0;i<osd::drawnTexts.size();++i)fprintf(f,"T %g %g %g %08X %s\n",osd::drawnTextX[i],osd::drawnTextY[i],osd::drawnTextScale[i],osd::drawnTextColor[i],osd::drawnTexts[i].c_str());
                    fclose(f);
                }
            }
            g_patchOwn.clear(); g_open = wasOpen;
        }
        free(pdump);
        g_pages.Reset(); g_sel = TopLevelSel();
    }
    Change(kUpdatePageRow, 1); CHECK(updatecheck::pageOpens == 1);
    Change(kUpdatePageRow, 0); CHECK(updatecheck::pageOpens == 2);
    updatecheck::wine=true; g_open=1; g_pressed=K_NAV; g_toggleReq=1;
    Change(kUpdatePageRow,0); CHECK(!g_open && !g_pressed && !g_toggleReq);
    updatecheck::wine=false;
    {   // human #45507: Reverse Mods = A twice parks the mod files (saves / ini stay), A twice again puts them back
        wchar_t tmp[MAX_PATH]; GetTempPathW(MAX_PATH, tmp);
        g_reverseDir = std::wstring(tmp) + L"n3rev-" + std::to_wstring(GetCurrentProcessId()) + L"\\";
        CreateDirectoryW(g_reverseDir.c_str(), nullptr);
        auto mk = [](const std::wstring& p) { HANDLE h = CreateFileW(p.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr); CloseHandle(h); };
        auto ex = [](const std::wstring& p) { return GetFileAttributesW(p.c_str()) != INVALID_FILE_ATTRIBUTES; };
        for (const wchar_t* f : {L"dinput8.dll", L"Nioh3EngineFix.asi", L"Nioh3Training.asi", L"Nioh3EngineFix.ini", L"SAVEDATA.BIN"}) mk(g_reverseDir + f);
        Change(kReverseModsRow, 1); CHECK(ex(g_reverseDir + L"dinput8.dll"));           // Left/Right never act
        Change(kReverseModsRow, 0); CHECK(ex(g_reverseDir + L"dinput8.dll"));           // first A only arms the confirm
        Change(kReverseModsRow, 0);                                                      // second A turns the mod off
        CHECK(reversemods::IsOff(g_reverseDir) && ex(g_reverseDir + L"Nioh3EngineFix.asi.mod-off") && ex(g_reverseDir + L"Nioh3Training.asi.mod-off"));
        CHECK(ex(g_reverseDir + L"Nioh3EngineFix.ini") && ex(g_reverseDir + L"SAVEDATA.BIN") && strstr(g_reverseNote, "OFF"));
        Change(kReverseModsRow, 0); Change(kReverseModsRow, 0);                          // A twice again puts it back
        CHECK(!reversemods::IsOff(g_reverseDir) && ex(g_reverseDir + L"dinput8.dll") && ex(g_reverseDir + L"Nioh3Training.asi") && !ex(g_reverseDir + L"dinput8.dll.mod-off"));
        mk(g_reverseDir + L"Nioh3Training.asi.mod-off");                                 // a stale parked copy blocks: nothing changes
        CHECK(reversemods::Move(g_reverseDir, true) == -1 && ex(g_reverseDir + L"dinput8.dll") && ex(g_reverseDir + L"Nioh3EngineFix.asi") && !ex(g_reverseDir + L"dinput8.dll.mod-off"));
        for (const wchar_t* f : {L"dinput8.dll", L"Nioh3EngineFix.asi", L"Nioh3Training.asi", L"Nioh3Training.asi.mod-off", L"Nioh3EngineFix.ini", L"SAVEDATA.BIN"}) DeleteFileW((g_reverseDir + f).c_str());
        RemoveDirectoryW(g_reverseDir.c_str()); g_reverseDir.clear(); g_reverseConfirmAt = 0;
    }
    updatecheck::folderNotice="Game folder: /home/player/Steam Games/Nioh3/";
    g_open=1; g_cfg.pauseHint=0;
    osd::drawnTexts.clear(); DrawFolderNotice(320,600,1,true);
    CHECK(!osd::drawnTexts.empty());
    std::string pathText; for(const auto& row:osd::drawnTexts)pathText+=row;
    CHECK(pathText==updatecheck::folderNotice);
    osd::drawnTexts.clear(); DrawFolderNotice(320,600,1,false);CHECK(osd::drawnTexts.empty());
    updatecheck::folderNotice.clear(); g_open=0;
    g_cfg.holdMask = 0;
    g_padHooked = g_keyHooked = true;
    g_lastPresent = (LONG64)Now();
    g_lastPadFeed = g_lastKeyFeed = (LONG64)Now();
    int rows[kMenuRowCap];
    g_cfg.layout = 0;
    g_page = 0;
    g_sel = kPage;
    Open("harness");
    // v2.0.0 tab UI: Open enters the first tab of the strip (Mods, actions.h EnterFirstTab / EnterFirstVisibleTab), not the root page
    CHECK(g_pages.page == pModsList && g_pages.depth == 1 && CurrentTab() == kModsTabRow);
    // The root page is no longer shown in layout 0, but it still lists every top-level destination: the LB/RB strip and the
    // legacy keyed tests borrow it (actions.h TabRows). Settings, Display Overlays, Camera, then the Tools & Menu tabs
    // (items.h PageRows): Update + Page / Reverse Mods / Share data moved to the Report tab (items.h pReportTab).
    g_pages.Reset();
    int rootN = PageRows(rows, true);
    // (Camera Customization is CamKi's own page since 2.0.28, audit #6: no CamKi here, so no Camera row; menu_tabbar_test hosts it)
    CHECK(rootN == 9 && rows[0] == kReportRow && rows[1] == kShareDataRow &&
          rows[2] == kPageRow + pSettings && rows[3] == kPageRow + pDisplay && rows[4] == kModsTabRow &&
          rows[5] == kMenuLayoutTabRow && rows[6] == kReportTabRow && rows[7] == kHotkeysTabRow &&
          rows[8] == kPatchNotesRow);
    {  // 1.8.41 data-sharing opt-in: OFF by default, never the landing row, A flips, Left / Right set, nothing else touches it
        CHECK(!reports::g_share && reports::g_shareSets == 0 && FirstOwnRow(rows, rootN) == kPageRow + pSettings);
        Change(kShareDataRow, -1); CHECK(!reports::g_share && reports::g_shareSets == 0);   // already off: no write
        Change(kShareDataRow, 0);  CHECK(reports::g_share && reports::g_shareSets == 1);
        Change(kShareDataRow, 1);  CHECK(reports::g_share && reports::g_shareSets == 1);
        Change(kShareDataRow, -1); CHECK(!reports::g_share && reports::g_shareSets == 2);
        char lab[64]; RowLabel(kShareDataRow, lab, sizeof lab); CHECK(!strcmp(lab, "Share data"));
        reports::g_shareSets = 0;
        {  // without the Reports tool: the rows say so, nothing is changed, opened or sent
            auto shown = [&](const char* text) {
                osd::drawnTexts.clear(); osd::drawnTextX.clear(); osd::drawnTextY.clear(); osd::drawnTextColor.clear(); osd::drawnTextScale.clear(); osd::drawnRects.clear();
                const LONG was = g_open; g_open = 1;
                DrawImpl(1920u, 1080u);
                g_open = was;
                for (auto& t : osd::drawnTexts) if (t.find(text) != std::string::npos) return true;
                return false;
            };
            CHECK(OpenTabDest(kReportTabRow, "harness") && !shown("needs Reports"));
            reports::g_ready = false;
            CHECK(shown("needs Reports"));
            Change(kShareDataRow, 1); CHECK(!reports::g_share && reports::g_shareSets == 0);
            DoReport(); CHECK(!strcmp(g_reportNote, reports::kMissing) && !reports::g_snapshots && !reports::g_urlOpens && !reports::g_folderOpens);
            rbox::OpenBox(false); rbox::SetText("hi"); rbox::DoSend();
            CHECK(!strcmp(rbox::g_hint, reports::kMissing) && !reports::g_sends);
            rbox::SetText(""); rbox::CloseBox("harness"); g_rbOn = 0;
            reports::g_ready = true;
            g_pages.Reset();
        }
        // the row is drawn on the Report tab (Report/Notes pack), showing OFF; it is not the tab's landing row
        CHECK(OpenTabDest(kReportTabRow, "harness") && g_pages.page == pReportTab && CurrentTab() == kReportTabRow && g_sel != kShareDataRow);
        auto onPage = [&](int id) { int r[kMenuRowCap]; const int k = PageRows(r, true); for (int i = 0; i < k; ++i) if (r[i] == id) return true; return false; };
        CHECK(onPage(kShareDataRow) && onPage(kUpdatePageRow) && onPage(kReverseModsRow));
        osd::drawnTexts.clear(); osd::drawnTextX.clear(); osd::drawnTextY.clear(); osd::drawnTextColor.clear(); osd::drawnTextScale.clear(); osd::drawnRects.clear();
        const LONG wasOpen = g_open; g_open = 1;
        DrawImpl(1920u, 1080u);
        g_open = wasOpen;
        bool seen = false; for (auto& t : osd::drawnTexts) seen |= t.find("Share data") != std::string::npos;
        if (!seen) for (auto& t : osd::drawnTexts) printf("  REPORT[%s]\n", t.c_str());
        CHECK(seen && !reports::g_share && reports::g_shareSets == 0);
        g_pages.Reset();
    }
    CHECK(strcmp(PageName(pDisplay), "Display Overlays") == 0 && strcmp(PageName(pFrameGen), "Frame Gen") == 0);
    // Layout 0 (tabs): a tab's own page (depth 1) starts with its own rows (no Report row: B closes, LB/RB
    // switch tabs) and has no trailing Back; a page entered from inside a tab (depth 2) ends with Back (items.h PageRows).
    auto tabPage = [&](int p) {
        g_pages.Reset(); g_pages.Enter(p, 0);
        int n = PageRows(rows, true);
        CHECK(n >= 1 && rows[n - 1] != kBackRow);
        for (int i = 0; i < n; ++i) CHECK(rows[i] != kReportRow);
        g_pages.Reset(); g_pages.Enter(p == pDisplay ? pSettings : pDisplay, 0); g_pages.Enter(p, 0);
        n = PageRows(rows, true);
        CHECK(n >= 2 && rows[n - 1] == kBackRow);
        return 0;
    };
    for (int p : {pSettings, pDisplay, pOvController, pOvInput, pOvFps, pOvHud}) if (tabPage(p)) return 1;  // (CPU, GPU, Game and Frame Gen: below, once their section is up)
    // Layout 1 (classic): every page keeps Report first and ends with Back
    g_cfg.layout = 1;
    for (int p : {pSettings, pDisplay, pOvHud}) {
        g_pages.Reset(); g_pages.Enter(p, 0);
        const int n = PageRows(rows, true);
        CHECK(n >= 2 && rows[0] == kReportRow && rows[n - 1] == kBackRow);
    }
    g_cfg.layout = 0;
    g_pages.Reset();
    // Display Overlays: sub-pages (incl. Color filter & Game HUD), global sky controls and loading-screen auto-click.
    // Entered from the root it is a depth-1 page: its own rows, then Reset to defaults (no Back: B closes, items.h PageRows)
    g_pages.Reset();
    Change(kPageRow + pDisplay, 0);
    {
        const int n = PageRows(rows, true);
        // batch B: no Frame Meter mod in the harness, so no Frame Meter row (menu_tabbar_test: page.FrameMeter puts it there)
        // 2.0.28: no time of day / weather rows (the Weather mod's own tab); audit #7: no Color Filters mod in the harness, so no
        // Color Filter row (menu_tabbar_test: page.ColorFilters puts it after FPS) and never EngineFix's old [Look] rows
        CHECK(g_pages.page == pDisplay && n == 7 && rows[0] == kPageRow + pOvController &&
              rows[1] == kPageRow + pOvInput && rows[2] == kPageRow + pOvFps &&
              rows[3] == kPageRow + pOvHud &&
              rows[4] == places::Row("Menu", "HideOverlaysInGameMenus") &&  // human #156704
              rows[5] == places::Row("Menu", "HideOverlaysInModMenu") &&
              rows[6] == kResetPageRow);  // no Skip Load Prompt mod in the harness, so no row of it (menu_tabbar_test puts it there)
        for (int i = 0; i < n; ++i) CHECK(rows[i] < kLookRowFirst || rows[i] >= kLookRowFirst + kLookRowN);
    }
    {   // 'Game HUD' (its own QoL & Visuals sub-tab): master Hide game HUD on top, then every per-element row once (hudhide::kElems), then Reset
        const int saved = g_pages.page;
        g_pages.page = pOvHud;
        const int n = PageRows(rows, true);
        CHECK(n == 1 + hudhide::kElemN + 1 && rows[0] == HideHudSettingRow() && rows[n - 1] == kResetPageRow);
        for (int e = 0; e < hudhide::kElemN; ++e) {
            int seen = 0;
            for (int r = 1; r < n - 1; ++r) seen += places::Is(rows[r]) && !strcmp(places::At(rows[r]).key, hudhide::kElems[e].key);
            CHECK(seen == 1);
        }
        g_pages.page = saved;
    }
    // FPS page: FPS rows, no performance rows (its timing diagnostics are section rows: below, once they are up)
    g_pages.page = pOvFps;
    {
        const int n = PageRows(rows, false);
        bool fps = false, perf = false;
        for (int i = 0; i < n; ++i) { fps |= rows[i] == kFps; perf |= rows[i] == kLat || rows[i] == kEpPre; }
        CHECK(fps && !perf);
    }
    // Controller / Input display pages split the config keys
    auto cfgIndex = [&](const char* key) { return places::Row(nullptr, key) - kSettingRow; };  // < 0: no place for it
    const int pad = cfgIndex("ControllerDisplay"), padColor = cfgIndex("ControllerDisplayPressColor"), style = cfgIndex("ButtonStyle");
    const int inp = cfgIndex("InputDisplay"), inpRows = cfgIndex("InputDisplayRows");
    CHECK(pad >= 0 && padColor >= 0 && style >= 0 && inp >= 0 && inpRows >= 0);
    auto has = [&](int page, int id) {
        g_pages.page = page;
        const int n = PageRows(rows, false);
        for (int i = 0; i < n; ++i) if (InPlace(rows[i]) == id) return true;
        return false;
    };
    CHECK(has(pOvController, kSettingRow + pad) && has(pOvController, kSettingRow + padColor) && has(pOvController, kSettingRow + style));
    CHECK(!has(pOvController, kSettingRow + inp) && has(pOvInput, kSettingRow + inp) && has(pOvInput, kSettingRow + inpRows) && !has(pOvInput, kSettingRow + pad));
    {  // #98294: the pad debug row must be reachable in layout 0 (Input display page), where its lines are drawn
        const int dbg = cfgIndex("PadDebug");
        CHECK(dbg >= 0 && has(pOvInput, kSettingRow + dbg) && !has(pOvController, kSettingRow + dbg) && PadDebugSettingRow() == kSettingRow + dbg);
    }
    // batch B: EngineFix's own Frame Meter page is gone (the Frame Meter draws page.FrameMeter); no page lists its old rows
    for (int p = 0; p < pCount; ++p) {
        g_pages.page = p;
        const int n = PageRows(rows, true);
        for (int i = 0; i < n; ++i)
            CHECK(rows[i] != kPageRow + pRetiredFrameMeter && rows[i] != kFrameMeterTabRow &&
                  !(rows[i] > kPracticeRow && rows[i] < kReportRow) && !(rows[i] > kReportRow && rows[i] < kCamRowFirst));  // reserved ids
    }
    g_pages.Reset();
    {   // human #156704: overlays hide while a game menu is open, unless switched off; the mod menu has a switch of its own
        g_cfg.ovModMenuHide=0;
        g_ovMenuGate=1;g_open=0;g_cfg.ovMenuHide=1;CHECK(OverlaysHidden());
        g_open=1;CHECK(!OverlaysHidden());g_open=0;
        g_cfg.ovMenuHide=0;CHECK(!OverlaysHidden());g_cfg.ovMenuHide=1;
        g_ovMenuGate=0;CHECK(!OverlaysHidden());
        g_ovMenuGate=0;g_gameMenuOpen=1;CHECK(!OverlaysHidden());g_gameMenuOpen=0;  // #156832: stop flags alone (Practice freeze) keep overlays
        for(const char* k:{"HideOverlaysInGameMenus","HideOverlaysInModMenu"}){const int ovRow=places::Row("Menu",k);CHECK(ovRow>=0&&has(pDisplay,ovRow)&&has(pOvFps,ovRow)&&!has(pQolGeneral,ovRow));}
        // the mod menu: hidden at once when it opens, back at once when it closes; the menu's own overlays stay on their pages
        g_cfg.ovModMenuHide=1;CHECK(!OverlaysHidden()&&!toolsvc::kMenuState.overlay_hide());
        const int was=g_pages.page;g_pages.page=pDisplay;
        g_open=1;OverlayPageFrame();CHECK(OverlaysHidden()&&toolsvc::kMenuState.overlay_hide()==1);
        for(int p:{pOvFps,pOvController,pOvInput}){g_pages.page=p;OverlayPageFrame();CHECK(!OverlaysHidden()&&toolsvc::kMenuState.overlay_hide()==1);}
        g_pages.page=was;OverlayPageFrame();CHECK(OverlaysHidden());
        g_cfg.ovModMenuHide=0;CHECK(!OverlaysHidden()&&!toolsvc::kMenuState.overlay_hide());g_cfg.ovModMenuHide=1;
        g_open=0;OverlayPageFrame();CHECK(!OverlaysHidden()&&!toolsvc::kMenuState.overlay_hide());
        {   // where the menu is, for a mod that keeps its overlay beside its own page: only while it is open
            int r[6]={};const float keep[4]={g_panelX,g_panelY,g_panelW,g_panelH};const unsigned rw=g_panelRenderW,rh=g_panelRenderH;
            g_panelX=1200;g_panelY=40;g_panelW=700;g_panelH=900;g_panelRenderW=1920;g_panelRenderH=1080;
            g_open=0;CHECK(toolsvc::kOverlay.panel_at(N3OV_PANEL_MENU,r)==0);
            g_open=1;CHECK(toolsvc::kOverlay.panel_at(N3OV_PANEL_MENU,r)==1&&r[0]==1200&&r[1]==40&&r[2]==700&&r[3]==900&&r[4]==1920&&r[5]==1080);
            g_panelX=keep[0];g_panelY=keep[1];g_panelW=keep[2];g_panelH=keep[3];g_panelRenderW=rw;g_panelRenderH=rh;g_open=0;
        }
        // an image sent through the service hides without asking; the menu's own picture never does
        g_open=1;ovrule::LayerFrom(0,nullptr);CHECK(!LayerHidden(0));
        toolsvc::kOverlay.layer_set(0,0,0,1,1,1,1,nullptr,4,1.f);CHECK(LayerHidden(0)&&!LayerHidden(1));
        toolsvc::kOverlay.card(nullptr);CHECK(LayerHidden(N3OV_LAYER_RUSH));
        g_open=0;CHECK(!LayerHidden(0)&&!LayerHidden(N3OV_LAYER_RUSH));
    }
    {   // regression #157059 (8ae47264, #156832): the REAL PauseDetect on what the GameState tool says. A time stop alone (the
        // Training Practice freeze / F9) opens the pause gate (g_gameMenuOpen, hold-repeat) but NOT the overlay hide gate; only the
        // game menu signal or control-off may hide overlays.
        g_cfg.ovMenuHide = 1; g_open = 0;
        fakegs::Install(true);
        fakegs::Say(0, 0); PauseDetect();
        CHECK(!g_stopPaused && !g_gameMenuOpen && !g_ovMenuGate && !OverlaysHidden());
        fakegs::Say(N3GS_PAUSED, N3GS_REASON_PAUSED); PauseDetect();
        CHECK(g_stopPaused && g_gameMenuOpen == 1 && g_pauseReason == 2 && g_paused);
        CHECK(g_ovMenuGate == 0 && !OverlaysHidden());  // the frame meter / FPS / input overlays stay on
        fakegs::Say(N3GS_MENU | N3GS_MENU_NOW, N3GS_REASON_MENU, 1); PauseDetect();
        CHECK(g_menuShown && !g_stopPaused && g_gameMenuOpen && g_gameMenuLive && g_gameMenuStick && OverlaysHidden() && g_pauseReason == 1);
        fakegs::Say(N3GS_CONTROL_OFF | N3GS_CONTROL_NOW, 0); PauseDetect();
        CHECK(!g_menuShown && g_ctlOff && g_gameMenuOpen && !g_gameMenuStick && OverlaysHidden() && !g_pauseReason);
        fakegs::g_flags = N3GS_STOP_LOADING; PauseDetect(); CHECK(g_pauseReason == 3); fakegs::g_flags = 0;  // read live
        fakegs::Install(false); PauseDetect();  // no GameState tool: the pad and the overlays stay as they are
        CHECK(!g_ctlOff && !g_gameMenuOpen && !g_gameMenuLive && !g_ovMenuGate && !OverlaysHidden() && !g_paused && !g_pauseReason);
    }
    // Camera Customization (audit #6): CamKi's own page ("page.CamKi", menu_tabbar_test). EngineFix lists no camera row on any page,
    // and Camera effects off (kEp9, was XPOST) is CamKi's row now: no EngineFix page shows it.
    {
        const int saved = g_pages.page;
        for (int p : {(int)pRoot, (int)pSettings, (int)pDisplay, (int)pAdvanced, (int)pFrameGen, (int)pOvController,
                      (int)pOvInput, (int)pOvFps, (int)pOvHud, (int)pQolGeneral, (int)pRetiredCamera}) {
            g_pages.page = p;
            int pr[kMenuRowCap]; const int pn = PageRows(pr, true);
            for (int i = 0; i < pn; ++i) CHECK(pr[i] != kEp9 && !(pr[i] >= kCamRowFirst && pr[i] < kCamRowFirst + kCamRowN) && pr[i] != kLockOnCamRow &&
                                              pr[i] != kCamYawRow && pr[i] != kCamPitchRow && pr[i] != kCamMarginRow && pr[i] != kCamKiTabRow);  // no CamKi loaded here
        }
        g_pages.page = saved;  // (the retired XPOST slot itself: extraperf_harness)
        g_open = 1;  // the draw checks below need the menu open (the old Camera page checks left it open)
    }
    // Engine Fix's own rows come from its section, like any other mod's
    static volatile uint32_t vrrOn = 1, hsOn = 0;
    g_rowHost.vrrEnable = &vrrOn; g_rowHost.hitStopOn = &hsOn;
    wchar_t tmp[MAX_PATH];
    GetTempPathW(MAX_PATH, tmp);
    static const std::wstring efIniPath = std::wstring(tmp) + L"n3menu-harness-ef-" + std::to_wstring(GetCurrentProcessId()) + L".ini";
    DeleteFileW(efIniPath.c_str());
    g_rowHost.iniPath = efIniPath.c_str();
#ifndef main  // the other tests take this file for its stand-ins only (main renamed) and need not link the rows
    CHECK(host_fixture::Core() && EngineFixRowsUp());
#endif
    {  // #179193: World shading is drawn with its name (its presses and saves: ef_rows_gpu_test)
        const int page = g_pages.page, sel = g_sel;
        const LONG wasOpen = g_open;
        g_pages.page = pSettings;
        gpuopt::g_vrsSupportStub = 1;
        g_open = 1;
        osd::drawnTexts.clear();
        DrawImpl(1920u, 1080u);
        bool named = false, nul = false;
        for (const auto& d : osd::drawnTexts) {
            named |= d.find("World shading") != std::string::npos;
            nul |= d.find("(null)") != std::string::npos;
        }
        CHECK(named && !nul);
        gpuopt::g_vrsSupportStub = 0;
        g_open = wasOpen;
        g_pages.page = page;
        g_sel = sel;
    }
    // Optimize: the few choices most players need, in the agreed order; Advanced: everything else (menu/optimize_rows.h)
    g_pages.Reset();
    {
        g_pages.page = pSettings;
        gpuopt::g_vrsSupportStub = -1;
        const int n = PageRows(rows, true);
        // (the Optimize tab's first sub-tab, depth <= 1: no top rows and no Back)
        const int want[] = {kFrameWarp, kLighter, kVrr, kPageRow + pAdvanced, kSave, kResetPageRow};  // no game image: no frame generation rows; a card without VRS
        CHECK(n == (int)std::size(want));
        for (int i = 0; i < n; ++i) CHECK(InPlace(rows[i]) == want[i]);
        CHECK(!has(pSettings, kFps) && !has(pSettings, kXTS) && !has(pSettings, kAutoCont) && !has(pSettings, kLat));
        gpuopt::g_vrsSupportStub = 1;
        CHECK(has(pSettings, kVrs) && !has(pAdvanced, kVrs));
        OptimizePlaces(has);
        gpuopt::g_vrsSupportStub = 0;
    }
    CHECK(has(pOvFps, kXTS) && has(pOvFps, kXWS));
    for (int id : {kW3, kXIK, kLat, kEpPre, kXVSMA, kEp0, kHitStop}) CHECK(has(pAdvanced, id) && !has(pSettings, id));
    CHECK(!has(pAdvanced, kGpu) && /* kGpu is hidden while gpuopt is Off (stub) */ !has(pAdvanced, kEp9) && !has(pAdvanced, kFrameWarp) && !has(pAdvanced, kVrr));
    {  // v1.9.20: FrameWarp live toggle on Optimize, OFF by default, auto-supports FSR FG
        CHECK(fwarp::Mode() == 0 && FindItem("FrameWarp") == kFrameWarp);
        Change(kFrameWarp, 0);
        CHECK(fwarp::Mode() == 1 && atoi(secs::AtPlace(kFrameWarp)->raw) == 1);
        const int fw = places::Row(nullptr, "FrameWarp");  // the same setting on its by-ini-section page
        CHECK(places::OwnedBy(fw, "EngineFix") && secs::IsRow(places::Shown(fw)) && places::Raw(fw) == "1");
        Change(kFrameWarp, 0);
        CHECK(fwarp::Mode() == 0 && places::Raw(fw) == "0");
    }
    {  // GH #159: HitStopFix live row; writes vrr_hsOn; remote + catalog paths agree
        g_pages.page = pAdvanced;
        CHECK(PageRows(rows, false) > 0 && Available(kHitStop) && atoi(secs::AtPlace(kHitStop)->raw) == 0 && FindItem("HitStopFix") == kHitStop);
        Change(kHitStop, 0);
        CHECK(hsOn == 1 && atoi(secs::AtPlace(kHitStop)->raw) == 1);
        const int hs = places::Row(nullptr, "HitStopFix");
        CHECK(places::OwnedBy(hs, "EngineFix") && places::Raw(hs) == "1");
        CHECK(secs::SetValue(places::Shown(hs), "0"));  // the by-ini-section row: applies at once too, and the other row follows
        secs::RefreshAll();
        CHECK(hsOn == 0 && places::Raw(hs) == "0" && atoi(secs::AtPlace(kHitStop)->raw) == 0);
        RemoteReq q{};
        snprintf(q.key, sizeof q.key, "VRR"); q.set = 1; q.value = 0;
        CHECK(RemotePlace(q));
        CHECK(q.rc == 0 && vrrOn == 0 && strstr(q.reply, "(VRR) = OFF (value 0)"));
        g_dirty = false;
    }
    {  // the menu's own hook on the game's PeekMessageA import (this exe stands in for the game): F10 is taken out, other keys pass
        const auto savedBase = g_host.base; const UINT savedVk = g_cfg.vk; const bool savedConf = g_configured; const LONG savedOff = g_disabled, savedOpen = g_open;
        g_host.base = reinterpret_cast<uint8_t*>(GetModuleHandleW(nullptr)); g_cfg.vk = VK_F10; g_configured = true; g_disabled = 0; g_open = 0;
        MSG m;
        PeekMessageA(&m, nullptr, 0, 0, PM_NOREMOVE);  // makes the import and the message queue
        CHECK(!FindImportSlot(g_host.base, "user32", "NoSuchFunction") && !FindImportSlot(g_host.base, "nosuch", "PeekMessageA"));
        CHECK(InstallMessageHook() && g_peekOrig && g_peekOrig != &HkPeekMessageA);
        const auto take = [&](UINT msg, WPARAM vk, UINT how) {
            while (g_peekOrig(&m, nullptr, 0, 0, PM_REMOVE)) {}
            PostThreadMessageA(GetCurrentThreadId(), msg, vk, 0);
            return PeekMessageA(&m, nullptr, 0, 0, how) ? m.message : 0xFFFFu;
        };
        CHECK(take(WM_SYSKEYDOWN, VK_F10, PM_REMOVE) == WM_NULL);
        CHECK(take(WM_SYSKEYDOWN, VK_F10, PM_NOREMOVE) == WM_SYSKEYDOWN);  // only looked at: stays
        CHECK(take(WM_KEYDOWN, 'P', PM_REMOVE) == WM_KEYDOWN);
        CHECK(take(WM_MOUSEMOVE, 0, PM_REMOVE) == WM_MOUSEMOVE);
        // Mouse wheel and in-panel clicks must reach SwallowMessage through HkPeekMessageA while menu is open
        g_open = 1; g_mouseWheel = 0; g_wmWheelSeen = 0; g_wmWheelRem = 0; g_mouseCursorInPanel = 1;
        CHECK(take(WM_MOUSEWHEEL, MAKEWPARAM(0, -WHEEL_DELTA), PM_REMOVE) == WM_NULL && g_mouseWheel == -1 && g_wmWheelSeen == 1);
        CHECK(take(WM_MOUSEWHEEL, MAKEWPARAM(0, WHEEL_DELTA * 2), PM_REMOVE) == WM_NULL && g_mouseWheel == 1);
        CHECK(take(WM_LBUTTONDOWN, 0, PM_REMOVE) == WM_NULL);
        g_mouseCursorInPanel = 0;
        CHECK(take(WM_LBUTTONDOWN, 0, PM_REMOVE) == WM_LBUTTONDOWN);  // clicks outside panel still reach the game
        g_open = 0; g_mouseWheel = 0; g_wmWheelSeen = 0; g_wmWheelRem = 0;
        g_disabled = 1; CHECK(take(WM_SYSKEYDOWN, VK_F10, PM_REMOVE) == WM_SYSKEYDOWN);  // menu off: Windows gets its key back
        void* ours = nullptr;
        CHECK(SwapPointer(FindImportSlot(g_host.base, "user32", "PeekMessageA"), (void*)g_peekOrig, &ours) && ours == (void*)&HkPeekMessageA);
        g_host.base = savedBase; g_cfg.vk = savedVk; g_configured = savedConf; g_disabled = savedOff; g_open = savedOpen;
        g_keyMsgEdge = 0;  // the F10 taken above must not open the menu in the checks below
    }
    {  // #227014: mouse cursor IAT hooks (SetCursorPos/GetCursorPos/GetAsyncKeyState) + Space/F confirm keys
        const auto savedBase = g_host.base; const bool savedConf = g_configured; const LONG savedOff = g_disabled, savedOpen = g_open;
        g_host.base = reinterpret_cast<uint8_t*>(GetModuleHandleW(nullptr)); g_configured = true; g_disabled = 0; g_open = 0;
        g_gameCursorLocked = 0; g_gameCursorX = 0; g_gameCursorY = 0; g_mouseBtnLatch = 0;
        POINT pt{};
        GetCursorPos(&pt);  // ensure user32!GetCursorPos is imported
        SetCursorPos(pt.x, pt.y);  // ensure user32!SetCursorPos is imported
        (void)GetAsyncKeyState(VK_LBUTTON);  // ensure user32!GetAsyncKeyState is imported
        CHECK(InstallMouseHooks() && g_setCursorOrig && g_getCursorOrig && g_getAsyncKeyOrig);
        // While menu is open: SetCursorPos is suppressed and records lock coords; GetCursorPos returns locked coords; mouse buttons return 0
        g_open = 1;
        CHECK(SetCursorPos(640, 360) == TRUE && g_gameCursorLocked == 1 && g_gameCursorX == 640 && g_gameCursorY == 360);
        POINT got{};
        CHECK(GetCursorPos(&got) == TRUE && got.x == 640 && got.y == 360);
        CHECK(GetAsyncKeyState(VK_LBUTTON) == 0 && GetAsyncKeyState(VK_RBUTTON) == 0);
        // Space and F map to K_ENTER (confirm) and are swallowed while open (not when Report box text entry is on)
        MSG sm{}; sm.message = WM_KEYDOWN; sm.wParam = VK_SPACE;
        g_rbOn = 0; g_keyMsgEdge = 0;
        CHECK(SwallowMessage(&sm) && (g_keyMsgEdge & K_ENTER) != 0);
        sm.wParam = 'F'; g_keyMsgEdge = 0;
        CHECK(SwallowMessage(&sm) && (g_keyMsgEdge & K_ENTER) != 0);
        g_open = 0; g_gameCursorLocked = 0; g_mouseBtnLatch = 0; g_keyMsgEdge = 0;
        void* ours = nullptr;
        CHECK(SwapPointer(FindImportSlot(g_host.base, "user32", "SetCursorPos"), (void*)g_setCursorOrig, &ours) && ours == (void*)&HkSetCursorPos);
        CHECK(SwapPointer(FindImportSlot(g_host.base, "user32", "GetCursorPos"), (void*)g_getCursorOrig, &ours) && ours == (void*)&HkGetCursorPos);
        CHECK(SwapPointer(FindImportSlot(g_host.base, "user32", "GetAsyncKeyState"), (void*)g_getAsyncKeyOrig, &ours) && ours == (void*)&HkGetAsyncKeyState);
        g_setCursorOrig = nullptr; g_getCursorOrig = nullptr; g_getAsyncKeyOrig = nullptr;
        g_host.base = savedBase; g_configured = savedConf; g_disabled = savedOff; g_open = savedOpen;
    }
    {  // #121260: Held attack fix (General.HoldKeyGap) is reachable in layout 0, on Advanced only
        const int hkg = places::Row("General", "HoldKeyGap");
        CHECK(places::OwnedBy(hkg, "EngineFix") && has(pAdvanced, hkg) && !has(pSettings, hkg));
    }
    // The 120 fps rows (Boss Ki fix, approach speed, Full 120 fps) are Frame Pacing's: not loaded here = no such row on any page.
    // menu_tabbar_test has them in place with its section; their texts: mod/framepacing/tests/fp_rows_test.cpp.
    for (int i = 0; i < places::kRowN; ++i)
        if (const int id = places::IdForIdx(i); places::OwnedBy(id, "FramePacing"))
            CHECK(!has(pAdvanced, id) && !has(pSettings, id));
    CHECK(has(pAdvanced, kF1) && !has(pAdvanced, kFps));
    for (int p : {pSettings, pAdvanced}) if (tabPage(p)) return 1;
    // navigation: Move wraps over the tab page's own rows; Report row writes a snapshot via crashreport
    g_pages.Reset();
    Change(kPageRow + pSettings, 0);
    CHECK(g_pages.page == pSettings && InPlace(g_sel) == kFrameWarp);
    {   // regression #157059 (9ea897ab, #155320 / #155516): restart note FIRST, yellow; the long value starts left of the value column so
        // the whole "Restart needed: <preset>" stays visible on the fixed 58-column panel; no restart -> just the preset name.
        auto drawnValue = [&](const char* want, float& x) {
            osd::drawnTexts.clear(); osd::drawnTextX.clear(); osd::drawnTextY.clear(); osd::drawnTextColor.clear(); osd::drawnTextScale.clear(); osd::drawnRects.clear();
            DrawImpl(1920u, 1080u);
            for (size_t i = 0; i < osd::drawnTexts.size(); ++i) if (osd::drawnTexts[i] == want) { x = osd::drawnTextX[i]; return true; }
            for (auto& d : osd::drawnTexts) if (d.find("Handheld") != std::string::npos) printf("  PRESET[%s]\n", d.c_str());
            return false;
        };
        const int optSel = g_sel;
        g_pages.page = pAdvanced;  // the presets stand there
        extraperf::g_testAny = true; extraperf::g_testPresetName = "Handheld max fps"; extraperf::g_testRestart = false;
        char vb[96]; uint32_t vc = 0; secs::RefreshAll(); Value(kEpPre, vb, sizeof vb, vc);
        CHECK(!strcmp(vb, "Handheld max fps") && vc != cYellow);
        float xPlain = -1, xRestart = -1;
        CHECK(drawnValue("Handheld max fps", xPlain));
        extraperf::g_testRestart = true; vc = 0; secs::RefreshAll(); Value(kEpPre, vb, sizeof vb, vc);
        CHECK(!strcmp(vb, "Restart needed: Handheld max fps") && vc == cYellow && !strstr(vb, "(restart needed)"));
        CHECK(drawnValue("Restart needed: Handheld max fps", xRestart));  // drawn whole, not clipped with ".."
        CHECK(xRestart > 0 && xPlain > 0 && xRestart < xPlain);           // long value moved left of the normal value column
        for (const char* pname : {"Handheld Balanced", "Handheld Performance", "Handheld 60 (max fps)"}) {
            extraperf::g_testPresetName = pname; extraperf::g_testRestart = false;
            float xp = -1, xr = -1;
            CHECK(drawnValue(pname, xp));
            extraperf::g_testRestart = true;
            std::string wantR = std::string("Restart needed: ") + pname;
            CHECK(drawnValue(wantR.c_str(), xr));
            CHECK(xr > 0 && xp > 0 && xr < xp);
        }
        extraperf::g_testPresetName = "OFF"; extraperf::g_testRestart = false; extraperf::g_testAny = false;
        g_pages.page = pSettings;
        g_sel = optSel;
    }
    // layout 0: the Settings tab has no Report / Back rows (B closes, LB/RB switch tabs): Up from the first
    // row wraps to the last one (Reset to defaults), Down comes back
    Move(-1);
    CHECK(g_sel == kResetPageRow);
    Move(-1);
    CHECK(g_sel == kSave);
    Move(1);
    Move(1);
    CHECK(InPlace(g_sel) == kFrameWarp);
    {   // #64882: the Report row opens the text box. Keyboard: WM_CHAR text, Backspace, Down to Send, Enter sends.
        const bool wasOpen = g_open != 0; const bool wasCfg = g_configured; g_configured = true;
        g_open = 1;
        g_okFromPad = false;
        Change(kReportRow, 0);
        CHECK(rbox::g_on && g_rbOn && rbox::g_focus == rbox::fText && !strcmp(rbox::g_via, "keyboard"));
        auto msgOf = [](UINT m, WPARAM w) { tagMSG x{}; x.message = m; x.wParam = w; return x; };
        for (const char* c = "hi!"; *c; ++c) { tagMSG x = msgOf(WM_CHAR, (WPARAM)*c); CHECK(SwallowMessage(&x)); }
        { tagMSG x = msgOf(WM_KEYDOWN, VK_BACK); CHECK(SwallowMessage(&x)); }
        { tagMSG x = msgOf(WM_KEYDOWN, VK_RETURN); CHECK(SwallowMessage(&x)); }  // Enter in the box = new line
        { tagMSG x = msgOf(WM_CHAR, (WPARAM)'x'); CHECK(SwallowMessage(&x)); }
        CHECK(!strcmp(rbox::g_text, "hi\nx"));
        { tagMSG x = msgOf(WM_KEYDOWN, VK_DOWN); CHECK(SwallowMessage(&x)); }
        rbox::Handle(0, 0, 0, Now());
        CHECK(rbox::g_focus == rbox::fSend);
        { tagMSG x = msgOf(WM_KEYDOWN, VK_RETURN); CHECK(SwallowMessage(&x)); }
        rbox::Handle(0, 0, 0, Now());
        CHECK(reports::g_sends == 1 && reports::g_lastText == "hi\nx" && reports::g_lastVia == "keyboard");
        rbox::Handle(0, 0, 0, Now());  // the Sent state clears the box
        CHECK(rbox::g_len == 0 && rbox::g_on);
        { tagMSG x = msgOf(WM_KEYDOWN, VK_ESCAPE); CHECK(SwallowMessage(&x)); }
        rbox::Handle(0, 0, 0, Now());
        CHECK(!rbox::g_on);
        // controller: A on the box opens the key grid (no Steam here); D-pad + A types, X space, RB done, A sends
        g_rbOn = 0;
        g_okFromPad = true;
        Change(kReportRow, 0);
        CHECK(rbox::g_on && !strcmp(rbox::g_via, "pad"));
        rbox::Handle(N_OK, N_OK, 0, Now());
        CHECK(rbox::g_grid && rbox::g_focus == rbox::fGrid);
        rbox::Handle(N_DOWN, N_DOWN, 0, Now());   // row 1: q w e ...
        rbox::Handle(N_OK, N_OK, 0, Now());       // q
        rbox::Handle(N_RIGHT, N_RIGHT, 0, Now());
        rbox::Handle(N_OK, N_OK, 0, Now());       // w
        rbox::Handle(N_X, N_X, 0, Now());         // space
        rbox::Handle(N_CLOSE, N_CLOSE, 0, Now()); // Y: caps
        rbox::Handle(N_OK, N_OK, 0, Now());       // W
        rbox::Handle(N_BACK, N_BACK, 0, Now());   // B: delete
        rbox::Handle(N_OK, N_OK, 0, Now());       // W
        CHECK(!strcmp(rbox::g_text, "qw W"));
        rbox::Handle(N_TAB_NEXT, N_TAB_NEXT, 0, Now());
        CHECK(!rbox::g_grid && rbox::g_focus == rbox::fSend);
        rbox::Handle(N_OK, N_OK, 0, Now());
        CHECK(reports::g_sends == 2 && reports::g_lastText == "qw W" && reports::g_lastVia == "pad");
        rbox::Handle(N_BACK, N_BACK, 0, Now());   // B on a row: cancel
        CHECK(!rbox::g_on);
        // empty text: Send refuses with a hint, nothing sent
        Change(kReportRow, 0);
        rbox::g_focus = rbox::fSend;
        rbox::Handle(N_OK, N_OK, 0, Now());
        CHECK(reports::g_sends == 2 && strstr(rbox::g_hint, "Type what"));
        rbox::CloseBox("harness");
        g_rbOn = 0;
        g_open = wasOpen ? 1 : 0; g_configured = wasCfg;
    }
    auto reportWebsite = [&]() -> int {  // the box's last row is the old Report row action
        Change(kReportRow, 0);
        rbox::g_focus = rbox::fWeb;
        rbox::Handle(N_OK, 0, 0, Now());
        CHECK(!rbox::g_on);
        g_rbOn = 0;
        return 0;
    };
    if (reportWebsite()) return 1;  // #38437: writes one snapshot and keeps the page
    CHECK(reports::g_snapshots == 1 && reports::g_urlOpens == 1 && reports::g_folderOpens == 1
        && strstr(reports::g_folderPath, "stub-report.txt") && g_pages.page == pSettings
        && strstr(g_reportNote, "stub-report.txt") && strstr(g_reportNote, "example.invalid"));
    updatecheck::wine = true;
    if (reportWebsite()) return 1;
    CHECK(reports::g_snapshots == 2 && reports::g_urlOpens == 2 && reports::g_folderOpens == 1
        && strstr(g_reportNote, "stub-report.txt") && strstr(g_reportNote, "Wine"));
    updatecheck::wine = false;
    EnterFirstTab();
    CHECK(g_pages.page == pModsList && CurrentTab() == kModsTabRow);
    Change(kPageRow + pSettings, 0);
    Close("harness");
    CHECK(!g_open);
    Open("harness");
    Close("harness");
    Open("harness");
    CHECK(CurrentTab() == kModsTabRow);  // RememberPosition=0 here: every open lands on the first tab
    Close("harness");
    Open("harness");
    host_fixture::There(true);  // Boss Rush's pages published: its tab joins the root list after Display Overlays
                           // (page_route_calc.h). Training / Player are provider-only tabs since F-tr / D (page.Training): no provider here, no row.
    g_pages.Reset();
    int bossN = PageRows(rows, true);
    CHECK(bossN == 10 && rows[1] == kShareDataRow && rows[2] == kPageRow + pSettings && rows[3] == kPageRow + pDisplay &&
          rows[4] == kBossRushRow && rows[5] == kModsTabRow && rows[6] == kMenuLayoutTabRow &&
          rows[7] == kReportTabRow && rows[8] == kHotkeysTabRow && rows[9] == kPatchNotesRow);
    for (int i = 0; i < bossN; ++i) CHECK(rows[i] != kPracticeRow && rows[i] != kPlayerRow);
    {   // ...and the tab strip gets a "Modes" pack: the front page and that one sub-tab
        PackTab packs[kMaxPacks]; const int pn = BuildPackTabs(packs, kMaxPacks); int combat = -1, hostedSeen = 0;
        for (int i = 0; i < pn; ++i) { if (packs[i].label == "Game Modes") combat = i; for (int j = 0; j < packs[i].subCount; ++j) hostedSeen += IsHostedRow(packs[i].subs[j]); }
        CHECK(combat >= 0 && packs[combat].subCount == 1 && packs[combat].subs[0] == kBossRushRow && hostedSeen == 1);
    }
    host_fixture::Gone();
    g_page = 0;
    g_cfg.layout = 1;
    Open("harness");
    CHECK(g_pages.page == pRoot && g_sel == kPageRow + pSettings);
    Change(g_sel, 0);
    CHECK(g_pages.page == pSettings && g_sel == kPageRow + pDisplay);
    Change(g_sel, 0);
    CHECK(g_pages.page == pDisplay && g_sel == kFps);
    int n = PageRows(rows, true);
    CHECK(rows[n - 1] == kBackRow);
    const int overlayValue = osd::Overlay().fpsCounter;
    g_pressed = N_BACK | N_OK;
    OnPresentImpl();
    CHECK(g_pages.page == pSettings && osd::Overlay().fpsCounter == overlayValue);
    EnterPage(pAll);
    n = PageRows(rows, true);
    bool allHasSwitcher = false;
    for (int i = 0; i < n; ++i) allHasSwitcher |= rows[i] == kPage;
    CHECK(g_sel == kFps && !allHasSwitcher && rows[n - 1] == kBackRow);  // grouped All hides the two-page switcher
    Move(-1);
    CHECK(g_sel == kReportRow);
    Move(-1);
    CHECK(g_sel == kBackRow);  // wraps from the first row to the last
    Move(1);
    Move(1);
    CHECK(g_sel == kFps);
    MovePage(1);
    CHECK(g_sel == rows[11]);  // #38437: Report sits above the 10 steps
    Back();
    CHECK(g_pages.page == pSettings);
    Back();
    CHECK(g_pages.page == pRoot);
    Back();
    CHECK(!g_open);
    // Every stable item belongs to one leaf. Status-only rows cannot be selected.
    for (int id = 0; id < kCount; ++id) {
        int owners = 0;
        for (int p = pRoot; p < pAll; ++p) owners += PageContains(p, id);
        CHECK(owners == 1);
    }
    CHECK(FindItem("GF") == kXGF && FindItem("WakeStats") == kXWS);
    CHECK(FindItem("R1") == kR1 && FindItem("FPS") == kFps && FindItem("AutoContinueLoad") == -1);  // the Skip Load Prompt mod's
    // #37433: status readouts and timing diagnostics are not performance fixes: they live on Gameplay / Overlays, not Settings
    CHECK(SettingsPage(kFgState) == pDisplay && SettingsPage(kUpscaler) == pDisplay);
    CHECK(SettingsPage(kXTS) == pDisplay && SettingsPage(kXWS) == pDisplay);
    CHECK(SettingsPage(kFg) == pFrameGen && SettingsPage(kLat) == pSafe && SettingsPage(kXIK) == pCpu);
    CHECK(!OverlayRow(kFgState) && !OverlayRow(kUpscaler) && OverlayRow(kXTS) && OverlayRow(kXWS) && !OverlayRow(kAutoCont));
    CHECK(!OverlayRow(kFg) && !OverlayRow(kLat) && !OverlayRow(kXIK) && !OverlayRow(kVrr));
    EnterPage(pFrameGen);
    n = PageRows(rows, true);
    for (int i = 0; i < n; ++i) CHECK(rows[i] != kFgState && rows[i] != kUpscaler);
    CHECK(PadNav(XINPUT_GAMEPAD_DPAD_DOWN | XINPUT_GAMEPAD_A) == (N_DOWN | N_OK));
    CHECK(PadNav(XINPUT_GAMEPAD_LEFT_SHOULDER | XINPUT_GAMEPAD_B) == (N_TAB_PREV | N_BACK));  // #44232: bumpers = tabs
    CHECK(KeyNav(K_PAGEUP | K_PAGEDOWN) == (N_PAGEUP | N_PAGEDOWN));
    // The real XInput feed masks open input, then the closing A/B until release.
    Open("harness");
    XINPUT_STATE st = {};
    PadFeed(2, &st, false);  // release opening latch
    st.Gamepad.wButtons = XINPUT_GAMEPAD_A;
    PadFeed(2, &st, false);
    CHECK(st.Gamepad.wButtons == 0 && (g_pressed & N_OK));
    Close("harness");
    st.Gamepad.wButtons = XINPUT_GAMEPAD_A;
    PadFeed(2, &st, false);
    CHECK(st.Gamepad.wButtons == 0);
    st.Gamepad.wButtons = 0;
    PadFeed(2, &st, false);
    st.Gamepad.wButtons = XINPUT_GAMEPAD_A;
    PadFeed(2, &st, false);
    CHECK(st.Gamepad.wButtons == XINPUT_GAMEPAD_A);
    {   // held D-pad Down in the mod menu: edge, then repeats (400 ms, then 90 ms) - 1.1 s must move the selection several times
        Open("held pad");
        XINPUT_STATE hs = {};
        PadFeed(2, &hs, false);  // release the opening latch
        int moves = 0, last = g_sel;
        const ULONGLONG t0 = Now();
        while (Now() - t0 < 1100) {
            hs.Gamepad.wButtons = XINPUT_GAMEPAD_DPAD_DOWN;
            PadFeed(2, &hs, false);
            OnPresentImpl();
            if (g_sel != last) { ++moves; last = g_sel; }
            Sleep(15);
        }
        CHECK(moves >= 6 && moves <= 12);  // 1 edge + ~7 repeats
        hs.Gamepad.wButtons = 0; PadFeed(2, &hs, false); OnPresentImpl();
        const int atRelease = g_sel; Sleep(300); OnPresentImpl(); CHECK(g_sel == atRelease);  // release stops it
        Close("held pad");
    }
    // Every setting of the menu and of Engine Fix is reachable exactly once through its by-ini-section page: the menu's own as its own row,
    // Engine Fix's as its section's row. A key of another mod shows only as that mod's row (menu_tabbar_test); no such mod is loaded
    // here, so it is not shown.
    int seen[places::kRowN] = {}, foreign = 0;
    for (int i = 0; i < places::kRowN; ++i)
        if (const int id = places::IdForIdx(i); places::OwnedBy(id, "Menu")) places::Own(id) = {places::DefOf(id)->initial, false};
    for (int group = 0; group < modtabs::CfgGroupCount(); ++group) {
        g_pages.page = pCfgFirst + group;
        n = PageRows(rows, true);
        for (int i = 0; i < n; ++i)  // the three sliders of a colour: only while it is open, right under it
            if (colorrow::IsColor(InPlace(rows[i]))) {
                const int id = InPlace(rows[i]), closed = n;
                CHECK(colorrow::Press(id) && (n = PageRows(rows, true)) == closed + 3);
                for (int k = 1; k <= 3; ++k) CHECK(colorrow::IsSlider(InPlace(rows[i + k])));
                CHECK(colorrow::Press(id) && PageRows(rows, true) == closed);
                colorrow::Press(id);
                n = PageRows(rows, true);  // this one stays open for the count
                break;
            }
        bool resets = false;
        for (int i = 0; i < places::kRowN; ++i) {
            const int id = places::IdForIdx(i);
            resets |= places::At(id).group == group && (places::OwnedBy(id, "Menu") || places::OwnedBy(id, "EngineFix")) && places::DefOf(id)->kind != setting_ui::Kind::Manual;
        }
        if (resets) CHECK(n > 2 && rows[n - 3] == kSave && rows[n - 2] == kResetPageRow && rows[n - 1] == kBackRow);
        else CHECK(n > 1 && rows[n - 2] == kSave && rows[n - 1] == kBackRow);  // nothing of theirs to reset
        for (int i = 0; i < n; ++i) {
            const int idx = places::IndexOfId(rows[i]);
            if (idx < 0) continue;
            ++seen[idx];
            foreign += secs::IsRow(rows[i]) != places::OwnedBy(rows[i], "EngineFix");
        }
    }
    CHECK(!foreign);  // Engine Fix's rows come from its section, the menu's from the menu
    for (int i = 0; i < places::kRowN; ++i) {
        const int id = places::IdForIdx(i);
        CHECK(seen[i] == (places::OwnedBy(id, "Menu") || places::OwnedBy(id, "EngineFix") ? 1 : 0));
        const setting_ui::Def* def = places::DefOf(id);
        CHECK(def && def->label[0]);  // its owner has the texts
        const auto& d = *def;
        if (places::OwnedBy(id, "EngineFix")) {
            const N3SectionRowV3* r = secs::DataOf(places::Shown(id));
            CHECK(r && r->v2.label[0] && places::Anchor(id) == r->v2.anchor);
        }
        std::string next;
        if (d.kind == setting_ui::Kind::Manual) {
            CHECK(!setting_ui::Next(d, d.initial, 0, next));
        } else if (d.kind == setting_ui::Kind::Number) {
            setting_ui::Next(d, std::to_string(d.lo), -1, next);
            double value;
            CHECK(setting_ui::Number(next, value) && value == d.lo);
            setting_ui::Next(d, std::to_string(d.hi), 1, next);
            CHECK(setting_ui::Number(next, value) && value == d.hi);
            CHECK(next.find('e') == std::string::npos);  // Win32 integer profiles do not read scientific notation
        } else {
            const auto choices = setting_ui::Choices(d.choices);
            setting_ui::Next(d, choices.front(), -1, next);
            CHECK(next == choices.front());
            setting_ui::Next(d, choices.back(), 1, next);
            CHECK(next == choices.back());
        }
    }
    const int brightness = places::Row("Overlay", "Brightness"), fps = places::Row("Overlay", "FpsCounter"), enabled = places::Row("General", "Enabled");
    CHECK(places::OwnedBy(brightness, "Menu") && places::OwnedBy(fps, "Menu") && places::OwnedBy(enabled, "EngineFix"));
    ChangeConfig(ConfigIndex(brightness), 1);
    CHECK(std::fabs(osd::Overlay().brightness - 1.1f) < 0.0001f);
    ChangeConfig(ConfigIndex(fps), 0);
    CHECK(places::Own(fps).changed);
    Change(kFps, 0);
    CHECK(!places::Own(fps).changed);  // last explicit live edit wins at Save
    // Engine Fix's own switch: the press is its section's, unsaved until the menu closes, and the running menu is not switched off
    const int menuEnabled = g_cfg.enabled;
    const std::string enabledWas = places::Raw(enabled);
    auto efIni = [&] {
        wchar_t b[16];
        WritePrivateProfileStringW(nullptr, nullptr, nullptr, efIniPath.c_str());
        GetPrivateProfileStringW(L"General", L"Enabled", L"(none)", b, 16, efIniPath.c_str());
        return std::wstring(b);
    };
    Change(places::Shown(enabled), 0);
    CHECK(enabledWas == "1" && places::Raw(enabled) == "0" && g_cfg.enabled == menuEnabled && efIni() == L"(none)");
    CHECK(secs::SaveNow() == N3SEC_SAVE_UNSAVED);
    int writes = 0;
    g_configValues.Save(kConfigSettings, [&](const wchar_t*, const wchar_t*, const std::wstring&) { ++writes; });
    CHECK(writes == 1);  // only the menu's own explicitly edited row
    secs::Frame(true);
    secs::Frame(false);  // the menu closed: Engine Fix saves
    for (int i = 0; i < 200 && secs::SaveNow() != N3SEC_SAVE_OK; ++i) { Sleep(10); secs::Frame(false); }
    CHECK(secs::SaveNow() == N3SEC_SAVE_OK && efIni() == L"0" && places::Raw(enabled) == "0");
    DeleteFileW(efIniPath.c_str());
    // Actual host page routing: worker acknowledgement, Back priority, close
    // retry, and no fallthrough into a performance setting or native command.
    namespace hf = host_fixture;
    hf::view.size=sizeof(hf::view); hf::view.version=rmb::kVersion;
    hf::view.session=7; hf::view.generation=1; hf::view.flags=rmb::HostedReady;
    hf::view.workerTickMs=Now();
    hf::There();
    const uint64_t beforeCopy=Now();while(Now()<=beforeCopy)Sleep(1);
    hf::view.workerTickMs=Now();
    CHECK(RefreshRematchHost(beforeCopy)); // worker legitimately published after caller sampled time
    hf::view.workerTickMs=Now()+60000;CHECK(!RefreshRematchHost(Now()));
    hf::view.workerTickMs=Now()-1500;CHECK(!RefreshRematchHost(Now()));
    hf::view.workerTickMs=Now();CHECK(RefreshRematchHost(Now()));

    Open("host fixture");
    CHECK(g_cfg.layout==1 && g_pages.page==pRoot);  // layout 1 (classic) still opens on its root page
    n=PageRows(rows,true); bool found=false; for(int i=0;i<n;++i) found |= rows[i]==kBossRushRow||rows[i]==kRematchRow;
    // #13223 first page: Settings, then the Tools & Menu tabs (no Save row). Practice / Player are Training's
    // own provider tabs since F-tr / D (page.Training): One boss alone (Boss Rush's first page is not there yet) has no row.
    CHECK(n==8 && rows[1]==kShareDataRow && rows[2]==kPageRow+pSettings && rows[3]==kModsTabRow && rows[4]==kMenuLayoutTabRow && rows[5]==kReportTabRow && rows[6]==kHotkeysTabRow && rows[7]==kPatchNotesRow);
    CHECK(!found);
    Change(kRematchRow,0);
    CHECK(g_rematchPage && g_rematchAwait && hf::posted==rmb::OpenRematch);  // #13223: opens the One boss page directly
    hf::Complete(true); g_pressed=0; OnPresentImpl();
    CHECK(g_rematchOpened && !g_rematchAwait);
    g_pressed=N_BACK|N_OK; OnPresentImpl();
    CHECK(hf::posted==rmb::Back && g_rematchAwait);
    hf::Complete(false); g_pressed=0; OnPresentImpl();
    CHECK(!g_rematchPage && g_open); // addon root Back returns to the host root
    Change(kRematchRow,0); hf::Complete(true); OnPresentImpl();
    g_pressed=N_OK; OnPresentImpl(); CHECK(hf::posted==rmb::Accept);
    hf::Complete(false); hf::closeBusy=true; OnPresentImpl();
    CHECK(!g_open && !g_rematchPage && g_rematchClosePending);
    hf::closeBusy=false; OnPresentImpl(); CHECK(!g_rematchClosePending && hf::posted==rmb::CloseMenu);
    {   // held D-pad Down on the hosted One boss page repeats the Down action (it used to post one per press)
        Open("held pad rematch"); Change(kRematchRow,0); hf::Complete(true); g_pressed=0; OnPresentImpl();
        CHECK(g_rematchOpened && !g_rematchAwait);
        XINPUT_STATE hs = {};
        PadFeed(2, &hs, false);
        hf::postedDown = 0;
        const ULONGLONG t0 = Now();
        while (Now() - t0 < 1100) {
            hs.Gamepad.wButtons = XINPUT_GAMEPAD_DPAD_DOWN;
            PadFeed(2, &hs, false);
            hf::view.workerTickMs = Now();
            if (g_rematchAwait) { hf::Complete(true); g_rematchAwait = false; }  // the worker answers each action
            OnPresentImpl();
            Sleep(15);
        }
        CHECK(hf::postedDown >= 6 && hf::postedDown <= 12);
        hs.Gamepad.wButtons = 0; PadFeed(2, &hs, false);
        hf::Complete(false); g_rematchAwait = false; OnPresentImpl();
        if (g_open) Close("held pad rematch");
        g_rematchPage = false; g_rematchOpened = false;
    }
    {   // a press the worker refused (lock held mid-tick -> Busy) is sent again on the next frames instead of being lost
        Open("busy retry"); Change(kRematchRow,0); hf::Complete(true); g_pressed=0; OnPresentImpl();
        CHECK(g_rematchOpened && !g_rematchAwait);
        hf::posted = 999; hf::busyPosts = 2; hf::view.workerTickMs = Now();
        g_pressed = N_DOWN; OnPresentImpl(); g_pressed = 0;
        CHECK(hf::posted == 999 && !g_rematchAwait);
        hf::view.workerTickMs = Now(); OnPresentImpl(); hf::view.workerTickMs = Now(); OnPresentImpl();
        CHECK(hf::posted == rmb::Down && g_rematchAwait && hf::busyPosts == 0);
        hf::Complete(true); OnPresentImpl(); hf::posted = 999;
        hf::busyPosts = 100; g_pressed = N_DOWN; OnPresentImpl(); g_pressed = 0; Sleep(450); hf::view.workerTickMs = Now(); OnPresentImpl();
        hf::busyPosts = 0; hf::view.workerTickMs = Now(); OnPresentImpl(); CHECK(hf::posted == 999);  // expired after 400 ms: no late ghost press
        hf::Complete(false); g_rematchAwait = false; OnPresentImpl();
        if (g_open) Close("busy retry");
        g_rematchPage = false; g_rematchOpened = false;
    }
    Open("frozen worker"); Change(kRematchRow,0); hf::Complete(true); OnPresentImpl();
    hf::view.workerTickMs=Now()-2000; OnPresentImpl(); CHECK(!g_open && !g_rematchPage);
    hf::Complete(false); Open("pending timeout"); Change(kRematchRow,0);
    g_rematchAwaitAt=Now()-2000; OnPresentImpl(); CHECK(!g_open && !g_rematchPage);
    hf::Complete(false); hf::view.workerTickMs=Now()+5000; CHECK(!RefreshRematchHost(Now()));
    // Actual host draw/accepted-Present handshake and full keyboard/pad capture.
    g_configured=true;
    hf::Complete(true);g_rematchAwait=false;g_rematchPage=true;g_open=1;
    hf::view.flags|=rmb::CoverActive;hf::view.coverToken=42;hf::view.coverPhase=1;hf::view.coverDeadline=Now()+90000;
    OnPresentImpl();CHECK(g_coverToken==42 && !hf::coveredToken);
    CHECK(DrawImpl(1280,720)>0);
    strcpy_s(g_rematchView.coverReason,"INTERNAL DIAGNOSTIC MUST NOT BE DISPLAYED");
    for(unsigned width:{640u,1280u,2560u}) {
        const unsigned height=width*9/16;
        for(uint32_t phase:{1u,2u,3u}) {
            g_rematchView.coverPhase=phase;osd::drawnRects.clear();osd::drawnTexts.clear();osd::drawnTextScale.clear();osd::drawnTextY.clear();
            const float coverScale=DrawImpl(width,height);CHECK(coverScale>0 && g_coverDrawnToken==42);
            // the font shader cuts every line that is drawn smaller than the returned scale
            for(size_t i=0;i<osd::drawnTexts.size();++i)
                CHECK(osd::drawnTextScale[i]==coverScale && osd::drawnTextY[i]+osd::kGlyphH*coverScale<=height);
            CHECK(osd::drawnRects.size()==2 && osd::drawnTexts.size()==3);
            for(const auto& r:osd::drawnRects)CHECK(r.x>=0&&r.y>=0&&r.w>0&&r.h>0&&r.x+r.w<=width&&r.y+r.h<=height);
            CHECK(osd::drawnTexts[0]=="Loading the boss fight");
            CHECK(osd::drawnTexts[1]==(phase==1?"Preparing...":phase==2?"Starting the boss fight...":"Entering boss arena..."));
            for(const auto& text:osd::drawnTexts)CHECK(text.find("INTERNAL")==std::string::npos&&text.find('%')==std::string::npos);
        }
    }
    g_rematchView.coverPhase=1;
    cover_present::Ticket ticket{CoverDrawn(9,1),true,true,false};
    auto rejectedTicket=ticket;rejectedTicket.testPresent=true;CoverPresented(rejectedTicket,1,0);CHECK(!hf::coveredToken);
    rejectedTicket=ticket;rejectedTicket.outermost=false;CoverPresented(rejectedTicket,1,0);CHECK(!hf::coveredToken);
    rejectedTicket=ticket;rejectedTicket.submitted=false;CoverPresented(rejectedTicket,1,0);CHECK(!hf::coveredToken);
    CoverPresented(ticket,1,1);CHECK(!hf::coveredToken); // OCCLUDED/non-S_OK
    CoverPresented(ticket,2,0);CHECK(!hf::coveredToken); // stale context
    const uint64_t workerBefore=g_coverWorker.load(),deadlineBefore=g_coverDeadline.load(),armedBefore=g_coverArmedAt.load();
    g_coverWorker=Now()+60000;CoverPresented(ticket,1,0);CHECK(!hf::coveredToken && !g_coverPresented);
    g_coverWorker=Now()-2000;CoverPresented(ticket,1,0);CHECK(!hf::coveredToken && !g_coverPresented);
    g_coverWorker=workerBefore;g_coverDeadline=Now();CoverPresented(ticket,1,0);CHECK(!hf::coveredToken && !g_coverPresented);
    g_coverDeadline=deadlineBefore;g_coverArmedAt=Now()-5001;CoverPresented(ticket,1,0);CHECK(!hf::coveredToken && !g_coverPresented);
    g_coverArmedAt=armedBefore;g_disabled=1;CoverPresented(ticket,1,0);CHECK(!hf::coveredToken && !g_coverPresented);g_disabled=0;
    CoverPresented(ticket,1,0);CHECK(hf::coveredToken==42 && CoverCaptures(Now()));
    CHECK(!menu::CoverTipAllowed()); // AwaitPresent is never load-tip permission
    if (ServiceEntries()) return 1;
    menu::g_entryTip=1;CHECK(menu::CoverTipAllowed());menu::g_entryTip=0;CHECK(!menu::CoverTipAllowed()); // Training entry screen, no rematch lease
    hf::view.coverPhase=3;hf::view.workerTickMs=Now();OnPresentImpl();
    CHECK(!menu::CoverTipAllowed()); // require covered successful Present of Loading
    CoverPresented(ticket,1,0);CHECK(menu::CoverTipAllowed());
    const auto validTip=g_coverTipLease;
    g_coverTipLease.workerMs=Now()-1501;CHECK(!menu::CoverTipAllowed());g_coverTipLease=validTip;
    g_coverTipLease.presentedMs=Now()-1501;CHECK(!menu::CoverTipAllowed());g_coverTipLease=validTip;
    g_coverTipLease.deadlineMs=Now();CHECK(!menu::CoverTipAllowed());g_coverTipLease=validTip;
    g_coverTipLease.token++;CHECK(!menu::CoverTipAllowed());g_coverTipLease=validTip;
    g_coverTipLease.session++;CHECK(!menu::CoverTipAllowed());g_coverTipLease=validTip;
    AcquireSRWLockExclusive(&g_coverTipLock);CHECK(!menu::CoverTipAllowed());ReleaseSRWLockExclusive(&g_coverTipLock);
    g_disabled=1;CHECK(!menu::CoverTipAllowed());g_disabled=0;
    // Contradictory fresh provider snapshot cannot end or refresh the last coherent lease.
    const auto validView=hf::view;const auto knownWorker=g_rematchFreshAt;
    hf::view.flags&=~rmb::CoverActive;hf::view.workerTickMs=Now()+1;
    OnPresentImpl();CHECK(g_coverToken==42 && g_rematchFreshAt==knownWorker);
    hf::view=validView;
    uint8_t allKeys[256]{};allKeys[DIK_W]=0x80;allKeys[DIK_SPACE]=0x80;KeyFeed(allKeys,false);
    CHECK(!allKeys[DIK_W] && !allKeys[DIK_SPACE]);
    XINPUT_STATE coverPad{};coverPad.Gamepad.wButtons=XINPUT_GAMEPAD_A;coverPad.Gamepad.sThumbLX=20000;
    PadFeed(0,&coverPad,false);CHECK(!coverPad.Gamepad.wButtons && !coverPad.Gamepad.sThumbLX);
    // Worker loss must pass input even before another Present executes.
    g_coverWorker=Now()-2000;coverPad.Gamepad.wButtons=XINPUT_GAMEPAD_A;
    PadFeed(0,&coverPad,false);CHECK(coverPad.Gamepad.wButtons==XINPUT_GAMEPAD_A);
    g_coverWorker=Now();g_coverCancel=false;g_pad[0].prev=0;
    coverPad.Gamepad.wButtons=XINPUT_GAMEPAD_B;PadFeed(0,&coverPad,false);
    CHECK(g_coverCancel && !coverPad.Gamepad.wButtons && !menu::CoverTipAllowed());
    coverPad.Gamepad.wButtons=XINPUT_GAMEPAD_B;PadFeed(0,&coverPad,false);CHECK(!coverPad.Gamepad.wButtons);
    allKeys[DIK_ESCAPE]=0x80;KeyFeed(allKeys,false);CHECK(!allKeys[DIK_ESCAPE]);
    allKeys[DIK_ESCAPE]=0x80;KeyFeed(allKeys,false);CHECK(!allKeys[DIK_ESCAPE]);
    OnPresentImpl();CHECK(!g_coverToken && !g_open && !g_pad[0].latch);
    CHECK(!strcmp(g_coverNotice,"Loading screen hidden. The boss fight goes on.") && g_coverNoticeUntil>Now());
    OnPresentImpl();CHECK(!g_coverToken && !g_open); // same stale active token cannot resurrect
    hf::view.coverToken=43;hf::view.workerTickMs=Now();OnPresentImpl();CHECK(g_coverToken==43);
    g_rematchView.coverPhase=hf::view.coverPhase=3;
    g_coverPresented=Now()-2000;OnPresentImpl();CHECK(!strcmp(g_coverNotice,"The loading screen closed early. The boss fight goes on."));CHECK(!g_coverToken && !g_open); // stale rendered cover cannot persist over live input
    hf::view.coverToken=44;hf::view.coverDeadline=Now()+180000;hf::view.workerTickMs=Now()-1501;
    OnPresentImpl();CHECK(!g_coverToken && !g_open && !menu::CoverTipAllowed()); // long budget never relaxes stale worker
    hf::Gone();
    // Shift+1 for a mod is not also the game's 1: the hook in the game's keyboard read asks the Input tool
    {
        static int asked, sizeGiven;
        static const N3InputApi tool = {N3_SVC_HDR(N3InputApi, N3_INPUT_VERSION), nullptr, nullptr, nullptr, nullptr,
            [](uint8_t* k, uint32_t n) -> int32_t { ++asked; sizeGiven = (int)n; const int had = k[DIK_1] != 0; k[DIK_1] = 0; return had; }};
        auto was = g_findInput;
        GetDeviceState_t real = [](void*, DWORD cb, void* d) -> HRESULT { memset(d, 0, cb); auto* k = (uint8_t*)d; k[DIK_LSHIFT] = k[DIK_1] = k[DIK_W] = 0x80; return DI_OK; };
        uint8_t got[256];
        g_findInput = []() -> const N3InputApi* { return nullptr; };
        CHECK(DiHooked(real, nullptr, 256, got) == DI_OK && got[DIK_1] && got[DIK_LSHIFT] && got[DIK_W]);  // no Input tool: as before
        g_findInput = []() -> const N3InputApi* { return &tool; };
        Sleep(1050);  // looked for once a second
        CHECK(DiHooked(real, nullptr, 256, got) == DI_OK && !got[DIK_1] && got[DIK_LSHIFT] && got[DIK_W] && asked == 1 && sizeGiven == 256);
        CHECK(DiHooked([](void*, DWORD, void*) -> HRESULT { return E_FAIL; }, nullptr, 256, got) == E_FAIL && asked == 1);  // a failed read is left alone
        g_findInput = was;
    }
    // #13257 side panel: 58 columns (was 44), docked right, nothing drawn outside the panel, no text past its right edge,
    // long labels / notes wrap instead of clipping, values parsed into the right column, control hints moved to the prompt line.
    {
        rmb::Snapshot& v=g_rematchView; v={}; v.flags=rmb::HostedReady|rmb::Open; v.workerTickMs=Now(); g_rematchFreshAt=Now();
        const char* hostRows[]={"Practice - Boss summoning (1.9.0) - active: native practice with a long gate reason text that wraps",
            "-- Options --", "> Wait before attacking: 5 s     Left / Right", "  Summon into: Boss A (now: Tachibana Muneshige the Thunder God of Kyushu)",
            "  Cutscene on kill:        ON   A / Left / Right   (n/a: Final blow required is OFF)",
            "  0x00A1  RPT  Overhead slash into a delayed sweeping kick follow-up with grab (?)",
            "  0x4E30  REPEAT  Unlabelled action",  // user #13618: the repeating move row shows a REPEAT pill
            "  1 : Anim 1.0s  1Hit3  0x4E4E\tAttack  [OFF]",  // human #44361: TAB = right column, type text + a state pill
            "      Teleport to arena (fast load)   - not beaten on this journey and some more words to force a wrap",
            "  Return to where I was   <- boss defeated: A takes you back", "  Arenas   A: open",
            "  Kashin Koji                              Kyoto      beaten     Native         unverified"};
        v.rowCount=(uint32_t)(sizeof hostRows/sizeof hostRows[0]);
        for(uint32_t i=0;i<v.rowCount;++i){strcpy_s(v.rows[i].text,hostRows[i]);v.rows[i].color=0x00B4B4B4;v.rows[i].selected=i==2;}
        strcpy_s(v.footer,"Seconds a summoned boss stays passive (AI off) before it attacks. 0 = at once. Applies to the next summon, saved.");
        strcpy_s(v.toast,"Summoned: Boss A"); v.toastColor=0x0060FF60;
        for(unsigned width:{800u,1280u,1920u,2560u,3840u}) {
            const unsigned height=width==800u?600u:width*9/16;
            osd::drawnRects.clear();osd::drawnTexts.clear();osd::drawnTextX.clear();osd::drawnTextScale.clear();osd::drawnTextY.clear();osd::drawnTextColor.clear();
            const float sc=DrawRematchHost(width,height); CHECK(sc>0 && !osd::drawnRects.empty());
            // #38505: the panel body is drawn as rounded rows top to bottom; its bounds = the union of that first run of rects
            auto panel=osd::drawnRects[0];
            for(size_t k=1;k<osd::drawnRects.size()&&osd::drawnRects[k].y>osd::drawnRects[k-1].y;++k){
                const auto& q=osd::drawnRects[k]; const float r=std::max(panel.x+panel.w,q.x+q.w),b=std::max(panel.y+panel.h,q.y+q.h);
                panel.x=std::min(panel.x,q.x); panel.w=r-panel.x; panel.h=b-panel.y;
            }
            const float cw=osd::kGlyphW*sc;
            // v2.0.0: the hosted page uses the shared, player-sized panel (draw.h ComputePanelLayout: [Menu] width 58..104 columns,
            // default 84, docked right, 66% height); a wide panel can now pass the screen middle on small screens
            const PanelLayout lay=ComputePanelLayout(width,height);
            CHECK(panel.w/cw>=58.f && panel.x>=lay.x0-1.f && panel.x+panel.w<=lay.x0+lay.w+1.f && lay.x0+lay.w>=(float)width-13.f && panel.h<=0.70f*(float)height);
            for(const auto& r:osd::drawnRects)CHECK(r.x>=panel.x-1&&r.y>=panel.y-1&&r.x+r.w<=panel.x+panel.w+1&&r.y+r.h<=panel.y+panel.h+1);
            bool sawPill=false,sawWrap=false,sawHeader=false,sawRepeat=false,sawOn=false,sawOff=false,sawMoveLeft=false,sawType=false;
            for(size_t i=0;i<osd::drawnTexts.size();++i){
                if(!(osd::drawnTextX[i]>=panel.x && osd::drawnTextX[i]+(float)osd::drawnTexts[i].size()*cw<=panel.x+panel.w+0.5f))printf("W%u x=%.1f px=%.1f pw=%.1f cw=%.1f [%s]\n",width,osd::drawnTextX[i],panel.x,panel.w,cw,osd::drawnTexts[i].c_str());
                CHECK(osd::drawnTextX[i]>=panel.x && osd::drawnTextX[i]+(float)osd::drawnTexts[i].size()*cw<=panel.x+panel.w+0.5f);
                CHECK(osd::drawnTexts[i].find("Left / Right")==std::string::npos && osd::drawnTexts[i].find("A: open")==std::string::npos);
                sawPill|=osd::drawnTexts[i]=="ON"||osd::drawnTexts[i]=="RPT"; sawRepeat|=osd::drawnTexts[i]=="REPEAT"; sawWrap|=osd::drawnTexts[i].find("Kyushu)")!=std::string::npos;
                sawHeader|=osd::drawnTexts[i]=="Options"; CHECK(osd::drawnTexts[i].find("--")==std::string::npos);
                // v2.0.2 (menu_style.h Pill): the [ON] / [OFF] markers are drawn as pills whose text drops the brackets; ON / OFF
                // are never plain text, always in the pill's own colour
                const uint32_t rgb=osd::drawnTextColor[i]&0x00FFFFFFu;
                if(osd::drawnTexts[i]=="ON")CHECK(rgb==(menu_style::kOnText&0x00FFFFFFu));
                if(osd::drawnTexts[i]=="OFF")CHECK(rgb==(menu_style::kOffText&0x00FFFFFFu));
                sawOn|=osd::drawnTexts[i]=="ON"; sawOff|=osd::drawnTexts[i]=="OFF"; sawType|=osd::drawnTexts[i]=="Attack";
                sawMoveLeft|=osd::drawnTexts[i]=="1 : Anim 1.0s  1Hit3  0x4E4E"; CHECK(osd::drawnTexts[i].find('\t')==std::string::npos && osd::drawnTexts[i]!="[ON]" && osd::drawnTexts[i]!="[OFF]");
            }
            if(!sawPill||!sawWrap){printf("pill %d wrap %d\n",sawPill,sawWrap);for(auto&t:osd::drawnTexts)printf("  [%s]\n",t.c_str());}
            CHECK(sawPill && sawWrap && sawHeader && sawRepeat);
            if(!sawOn||!sawOff||!sawMoveLeft||!sawType){printf("on %d off %d left %d type %d\n",sawOn,sawOff,sawMoveLeft,sawType);for(auto&t:osd::drawnTexts)printf("  [%s]\n",t.c_str());}
            CHECK(sawOn && sawOff && sawMoveLeft && sawType);  // human #44361: ON / OFF as state pills, the move row split in two columns
            { uint32_t bg=0,fg=0; CHECK(menu_style::PillColors("[ON]",bg,fg) && bg==menu_style::kOnBg && fg==menu_style::kOnText); }
            { uint32_t bg=0,fg=0; CHECK(menu_style::PillColors("[OFF]",bg,fg) && bg==menu_style::kOffBg); }
            CHECK(!strcmp(menu_style::PillText("ON"),"[ON]") && !strcmp(menu_style::PillText("OFF"),"[OFF]") && !strcmp(menu_style::PillText("x1.00"),"x1.00"));
            static_assert((menu_style::kOnBg&0x00FF00FFu)!=0x0030003Cu, "the ON pill is not green");  // the ON pill is not green any more
            { uint32_t bg=0,fg=0; CHECK(menu_style::PillColors("REPEAT",bg,fg) && bg==menu_style::kRptBg); }
        }
        char* dump = nullptr; size_t dumpLen = 0;
        if (!_dupenv_s(&dump, &dumpLen, "N3_MENU_DUMP") && dump) {  // human #44361 preview: a move page drawn by the real host code, dumped for tests/menu_preview.py
            const char* moveRows[]={"Boss A - Minamoto no Yoritomo - 1 hit (5)", "-- 1 hit --",
                "  1 : Anim 1.2s  1Hit1  0x4E4E\tAttack  [ON]", "> 2 : Anim 0.9s  1Hit2  0x4E51\tAttack  [OFF]",
                "  3 : Anim 2.4s  1Hit3  0x4E55\tAttack  [REPEAT]", "  4 : Anim 1.6s  Grab1  0x4E7B\tGrab  [ON]",
                "  5 : Anim 3.1s  Unblockable2\tUnblockable  [ON]", "-- Boss settings --",
                "  Follow and target me: ON   A / Left / Right", "  Infinite health: OFF   A / Left / Right"};
            v.rowCount=(uint32_t)(sizeof moveRows/sizeof moveRows[0]);
            for(uint32_t i=0;i<v.rowCount;++i){strcpy_s(v.rows[i].text,moveRows[i]);v.rows[i].color=i==4?0x0040E6FF:0x00B4B4B4;v.rows[i].selected=i==3;}
            strcpy_s(v.footer,"0x4E51  Overhead slash. A: repeat | Left: block | Right: allow."); v.toast[0]=0;
            osd::drawnRects.clear();osd::drawnTexts.clear();osd::drawnTextX.clear();osd::drawnTextY.clear();osd::drawnTextColor.clear();osd::drawnTextScale.clear();
            const float sc=DrawRematchHost(1920u,1080u);
            FILE* f=nullptr;
            if (!fopen_s(&f,dump,"w") && f) {
                fprintf(f,"S %g %d %d\n",sc,osd::kGlyphW,osd::kGlyphH);
                for(const auto& r:osd::drawnRects)fprintf(f,"R %g %g %g %g %08X\n",r.x,r.y,r.w,r.h,r.color);
                for(size_t i=0;i<osd::drawnTexts.size();++i)fprintf(f,"T %g %g %g %08X %s\n",osd::drawnTextX[i],osd::drawnTextY[i],osd::drawnTextScale[i],osd::drawnTextColor[i],osd::drawnTexts[i].c_str());
                fclose(f);
            }
        }
        free(dump);
        g_rematchFreshAt=0; v={};
    }
    // Y/Triangle closes root, nested and hosted menus, but never steals edit input.
    host_fixture::Gone();g_rematchPage=false;g_rematchAwait=false;g_cfg.holdMask=0;g_dirty=false;
    g_disabled=0;g_pressed=0;g_toggleReq=0;
    for(auto& closePad:g_pad)closePad={};for(int i=0;i<4;++i){g_padHeld[i]=0;g_padHeldAt[i]=0;}g_keyHeld=0;g_keyHeldAt=0;
    CHECK(PadNav(XINPUT_GAMEPAD_Y)==N_CLOSE);
    Open("Y root");g_pressed=N_CLOSE;OnPresentImpl();CHECK(!g_open);
    Open("Y nested");EnterPage(pOvController);g_pressed=N_CLOSE;OnPresentImpl();CHECK(!g_open);
    Open("edit");CHECK(TryPadClose(N_CLOSE|N_RIGHT,Now())&&g_open);
    CHECK(TryPadClose(N_CLOSE|N_OK,Now())&&g_open);
    g_padHeld[0]=XINPUT_GAMEPAD_DPAD_LEFT;g_padHeldAt[0]=Now();CHECK(TryPadClose(N_CLOSE,Now())&&g_open);g_padHeld[0]=0;
    g_keyHeld=K_RIGHT;g_keyHeldAt=Now();CHECK(TryPadClose(N_CLOSE,Now())&&g_open);g_keyHeld=0;
    g_rematchPage=true;g_rematchView.flags=rmb::Open|rmb::Editing;
    CHECK(TryPadClose(N_CLOSE,Now())&&g_open); // explicit hosted text/slider edit
    g_rematchView.flags=rmb::Open;g_rematchAwait=true;CHECK(TryPadClose(N_CLOSE,Now())&&g_open);
    g_rematchAwait=false;CHECK(TryPadClose(N_CLOSE,Now())&&!g_open&&!g_rematchPage);
    // The close press cannot leak into gameplay until released; later Y passes unchanged.
    g_lastPresent=Now();XINPUT_STATE ypad{};ypad.Gamepad.wButtons=XINPUT_GAMEPAD_Y;
    PadFeed(0,&ypad,false);CHECK(ypad.Gamepad.wButtons==0);
    ypad={};PadFeed(0,&ypad,false);ypad.Gamepad.wButtons=XINPUT_GAMEPAD_Y;
    PadFeed(0,&ypad,false);CHECK(ypad.Gamepad.wButtons==XINPUT_GAMEPAD_Y);
    g_pressed=N_CLOSE;OnPresentImpl();CHECK(!g_open); // closed menu ignores Y
    // Existing Badge() maps Y to the correct glyph without spelling Triangle as text.
    for(int closeStyle=0;closeStyle<2;++closeStyle){menu_style::g_btnStyle=closeStyle;osd::drawnTexts.clear();
        menu_style::Badge(10,10,"Y",1,8,1,1);
        bool sawY=false;for(auto& text:osd::drawnTexts)sawY|=text=="Y";CHECK(sawY==(closeStyle==0));}
    // Inline action values use the same controller glyphs as the footer.
    for (int actionStyle = 0; actionStyle < 2; ++actionStyle) {
        menu_style::g_btnStyle = actionStyle;
        osd::drawnTexts.clear(); osd::drawnRects.clear();
        g_open = true; g_rematchPage = false; g_pages.Reset(); g_sel = kPageRow + pDisplay;
        g_cfg.layout = 0; DrawImpl(1920,1080);
        bool actionText = false;
        for (auto& text : osd::drawnTexts) {
            CHECK(text.find("Cross:") == std::string::npos);
            CHECK(text.find("A: open") == std::string::npos);
            actionText |= text == "open";
        }
        CHECK(actionText); CHECK(!osd::drawnRects.empty());
    }
    menu_style::g_btnStyle=0;
    char previewBase[1024]{};
    if(GetEnvironmentVariableA("N3_Y_CLOSE_PREVIEW",previewBase,sizeof previewBase)){
      for(int previewStyle=0;previewStyle<2;++previewStyle){
        g_open=true;g_rematchPage=false;g_cfg.layout=0;g_pages.Reset();g_sel=kPageRow+pDisplay;menu_style::g_btnStyle=previewStyle;
        osd::drawnRects.clear();osd::drawnTexts.clear();osd::drawnTextX.clear();osd::drawnTextY.clear();osd::drawnTextScale.clear();osd::drawnTextColor.clear();
        DrawImpl(1920,1080);char path[1100];snprintf(path,sizeof path,"%s-%d.tsv",previewBase,previewStyle);
        FILE* f=nullptr;fopen_s(&f,path,"w");CHECK(f);
        for(auto& r:osd::drawnRects)fprintf(f,"R\t%f\t%f\t%f\t%f\t%u\n",r.x,r.y,r.w,r.h,r.color);
        for(size_t i=0;i<osd::drawnTexts.size();++i)fprintf(f,"T\t%f\t%f\t%f\t%u\t%s\n",osd::drawnTextX[i],osd::drawnTextY[i],osd::drawnTextScale[i],osd::drawnTextColor[i],osd::drawnTexts[i].c_str());
        fclose(f);
      }
    }
    if (MenuSetRows()) return 1;
    puts("ALL PASSED: real settings pages, legacy order, back priority, paging, keys and pad isolation");
    return 0;
}
