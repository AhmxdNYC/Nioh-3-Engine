#define _CRT_SECURE_NO_WARNINGS
// Exercise the real menu.cpp model and input feed; no game, graphics, hooks or files.
#include "../src/menu.cpp"
// test8: menu tests open the menu many times and expect the first tab each time; reopen-where-left is tested explicitly
// in menu_tabbar_test (g_cfg.rememberPos = 1 there).
static const int g_testRememberOff = (menu::g_cfg.rememberPos = 0, 0);
#include <cstdlib>
#include <string>
#include <vector>

namespace osd {
OverlaySettings& Overlay() { static OverlaySettings o; return o; }
LatencyStatus Latency() { return {}; }
const char* PositionName(int) { return "TopLeft"; }
int OffsetX() { return 0; }
int OffsetY() { return 0; }
int DefaultOffsetY(int) { return 0; }
float CounterScale(unsigned) { return 1; }
int FgStateText(const FgStatus&, char* b, size_t n) { snprintf(b, n, "OFF"); return 0; }
FgStatus FrameGen() { return {}; }
const char* FgTypeName(int) { return "OFF"; }
const char* FgReason(const FgStatus&) { return nullptr; }
void NoteFgSwitch() {}
struct Rect { float x,y,w,h; uint32_t color; };
std::vector<Rect> drawnRects;
std::vector<std::string> drawnTexts;
void DrawRect(float x, float y, float w, float h, uint32_t color) { drawnRects.push_back({x,y,w,h,color}); }
bool DrawCoverRect(float,float){return true;}
std::vector<float> drawnTextX, drawnTextScale, drawnTextY;
std::vector<uint32_t> drawnTextColor;
float DrawText(float x, float y, const char* text, uint32_t color, float s) { drawnTextY.push_back(y);drawnTextColor.push_back(color);drawnTexts.emplace_back(text);drawnTextX.push_back(x);drawnTextScale.push_back(s);return x; }
}
namespace savefiles {
bool testAllowed=false,testPending=false;int requests=0,cancels=0;
bool Pending(){return testPending;}
bool LivePending(){return false;}
void CancelPending(){if(testPending){++cancels;testPending=false;}}
void Configure(uint8_t*,bool,const wchar_t*,void (*)(const char*,...)){}
void Poll(){} bool Allowed(){return testAllowed;}
bool ActionAllowed(const char*){return testAllowed;}
std::string queuedName;
void RefreshSlots(){}
int SlotCount(){return 3;}
const char* SlotName(int i){static const char* names[]={"New Game","Yoritomo Practice","slot1"};return i>=0&&i<3?names[i]:"";}
bool QueueNamed(const char* name,bool){if(!testAllowed)return false;queuedName=name;++requests;return true;}
bool QueueNewBackup(){return QueueNamed("Backup-test",true);}
bool TakeMenuCloseRequest(){return false;}
bool testLive=false;std::string liveName;bool LiveAvailable(){return testLive;}
bool QueueLive(const char* name){if(!testAllowed||!testLive)return false;liveName=name;return true;}
bool Queue(int,bool){return false;}
bool Native(){return true;}
void OpenFolder(){}
bool IsActive(int){return false;}
int Progress(char*,size_t){return -1;}
const char* Note(){return testPending?"Switch queued: copy slot1.":"Copy-only test: choose a slot, then queue and quit normally.";}
}
namespace updatecheck {
std::string testNotice;
int pageOpens=0;
int v3PageOpens=0;
bool wine=false;
std::string folderNotice;
bool RunningUnderWine(){return wine;}
bool CopyFolderNotice(char* dst,size_t n,bool focused){snprintf(dst,n,"%s",focused?folderNotice.c_str():"");return focused&&!folderNotice.empty();}
void OpenPage() { ++pageOpens; }
void OpenV3ReleasePage() { ++v3PageOpens; }
bool CopyNotice(char* dst, size_t n) { snprintf(dst,n,"%s",testNotice.c_str());return !testNotice.empty(); }
}
namespace gpuopt {
State GetState() { return State::Off; }
bool Batching() { return false; }
int BarriersIni() { return 0; }
bool Rewrite(int) { return false; }
void SetBatching(bool) {}
void SetRewrite(int, bool) {}
int g_vrsSupportStub = 0, g_vrsBootStub = 0, g_vrsLiveCalls = 0; bool g_vrsTrackStub = false; vrsmenu::Values g_vrsLiveStub;
int VrsSupport() { return g_vrsSupportStub; }
int Vrs4x4() { return 1; }  // #150941 slider label; the harness GPU has 4x4
int VrsBootMode() { return g_vrsBootStub; }
bool VrsBootTracking() { return g_vrsTrackStub; }
void VrsSetLive(const vrsmenu::Values& v) { ++g_vrsLiveCalls; g_vrsLiveStub = v; }
}
namespace fwarp {
int g_modeStub = 0; bool g_fgStub = false, g_failStub = false;
int Mode() { return g_modeStub; }
void SetMode(int m) { g_modeStub = m < 0 ? 0 : m > 2 ? 2 : m; }
bool IsFgActive() { return g_fgStub; }
bool Failed() { return g_failStub; }
}
namespace psoswap {  // #194017 [Look] color filter rows (regression #194439: the menu harnesses failed to link)
bool g_lookArmedStub = false; int g_lookApplies = 0, g_lookLast[6] = {};
bool LookArmed() { return g_lookArmedStub; }
bool PtclArmed() { return false; }
void LookApply(int f, int s, int c, int b, int w, int sh) { ++g_lookApplies; int v[6] = {f, s, c, b, w, sh}; for (int i = 0; i < 6; ++i) g_lookLast[i] = v[i]; }
}
namespace crashreport {  // #38437 / #43461: the Report row opens the folder and the website
int g_snapshots = 0, g_urlOpens = 0, g_folderOpens = 0;
char g_folderPath[260] = {};
bool Snapshot(char* p, unsigned cap) { ++g_snapshots; snprintf(p, cap, "stub-report.txt"); return true; }
const char* ReportUrl() { return "https://example.invalid/report"; }
bool ReportOpenWanted() { return false; }
bool CopyReportUrl() { return true; }
void OpenReportUrl() { ++g_urlOpens; }
void OpenReportFolder(const char* path) { ++g_folderOpens; snprintf(g_folderPath, sizeof g_folderPath, "%s", path ? path : ""); }
void SetStateF(const char*, const char*, ...) {}  // #183 "game menu gate" snapshot line
}
namespace crashupload {  // 1.8.41 data-sharing opt-in (menu 'Share data' row)
bool g_share = false;
int g_shareSets = 0;
bool ShareData() { return g_share; }
void SetShareData(bool on) { g_share = on; ++g_shareSets; }
}
namespace reportsend {  // #64882: the Report box hands its text here
int g_sends = 0;
std::string g_lastText, g_lastVia;
State g_st = State::Idle;
bool Send(const char* t, const char* via, char* msg, size_t cap) {
    if (!t || !*t) { snprintf(msg, cap, "Type what went wrong first."); return false; }
    ++g_sends; g_lastText = t; g_lastVia = via ? via : ""; g_st = State::Sent; return true;
}
State Status(char* m, size_t c) { if (m && c) snprintf(m, c, "%s", g_st == State::Sent ? "Sent. Thank you!" : ""); return g_st; }
void ClearStatus() { g_st = State::Idle; }
const char* Endpoint() { return "https://example.invalid/api/report"; }
void NoteInput(const char*, const char*) {}
bool SteamEnabled() { return false; }
bool SteamShow(const char*, unsigned) { return false; }
int SteamPoll(char*, size_t) { return 0; }
std::string ReadOwnLog() { return {}; }
}
namespace extraperf {
bool Available(int) { return false; }
bool g_testAny = false;  // regression #157059: preset row available only inside its test
bool AnyAvailable() { return g_testAny; }
int Levels(int) { return 4; }
int Level(int) { return 0; }
const char* Key(int) { return "stub"; }
const char* LevelName(int, int) { return "OFF"; }
void SetLevel(int, int) {}
const char* g_testPresetName = "OFF";  // regression #157059: the preset row text under test
const char* PresetName(int) { return g_testPresetName; }
void ApplyPreset(int) {}
int MatchPreset() { return 0; }
int PendingRes() { return 0; }
bool g_testRestart = false;
bool ResRestartNeeded() { return g_testRestart; }
int RdPct() { return 0; }
float RdMul() { return 1.f; }
void SetRdPct(int) {}
void StepRd(int) {}
bool RdAvailable() { return false; }
int PamPct() { return 100; }           // ParticleAmount (fcaf741c): menu.cpp calls these, regression #174522
void SetPamPct(int) {}
void StepPam(int) {}
bool PamAvailable() { return false; }
int PvisPct() { return 100; }          // Particles sub-tab Visibility / Size (menu harnesses failed to link after the particle merge)
void SetPvisPct(int) {}
void StepPvis(int) {}
int SnapPvis(int v) { return v; }
bool PvisAvailable() { return false; }
int PsizePct() { return 100; }
void SetPsizePct(int) {}
void StepPsize(int) {}
int SnapPsize(int v) { return v; }
int SharpLevel() { return 0; }
void SetSharpLevel(int) {}
const char* SharpName(int) { return "OFF"; }
bool SharpAvailable() { return false; }
int SkipRenewFilterLevel() { return 0; }
void SetSkipRenewFilterLevel(int) {}
}
namespace inputlog {  // input ring: not under test here
void ObservePad(int, unsigned, int, int, int, int, int, int) {}
void ObserveKey(const char*, int, int) {}
void ObserveKeyboard(const unsigned char*, int) {}
void ObserveMouse(unsigned, int) {}
void NoteMenu(const char*, const char*, const char*, const char*, const char*) {}
}

#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); return 1; } } while (0)
int g_fm = 0, g_kw = 0, g_psv[41] = {};  // g_psv: the other Training switches (frame-meter master rows)
int HarnessPstGet(int what) { return what == 7 ? g_fm : what == 21 ? g_kw : what >= 0 && what < 41 ? g_psv[what] : -1; }
int HarnessPstUnavailable(int) { return -1; }
int g_skyPersist = 0;
int HarnessPstSet(int what, int value, int persist) {
    int* p = what == 7 ? &g_fm : what == 21 ? &g_kw : what >= 0 && what < 41 ? &g_psv[what] : nullptr;
    if (!p) return -1;
    if (what == 12 || what == 13) { *p = std::clamp(value, 0, what == 12 ? 48 : 5); g_skyPersist += persist != 0; }
    else if (what == 34) *p=std::clamp(value,0,2);
    else if (what >= 38 && what <= 40) *p = menu::PstClamp(what, value);  // human #156704 size / position
    else if (what == 3) *p = menu::PstClamp(what, value < 0 ? *p : value);  // #177741 Boss Ki drain is Ki/sec, not a 0/1 toggle
    else *p = value < 0 ? !*p : (value ? 1 : 0);
    return *p;
}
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
void Complete(bool open) { ++view.generation; view.flags = mb::HostedReady | (open ? mb::Open : 0u); view.workerTickMs=GetTickCount64(); }
}
int V3NoticeChecks() {
    using namespace menu;
    // v2.0.31 -> v3.0.0 transition modal popup + persistent corner notice checks
    {
        g_open = 0; g_promptOn = 0; g_disabled = 0; g_rbOn = 0; g_lsOn = 0; g_holdSince = 0; g_coverNoticeUntil = 0;
        g_v3ModalOn = 0; g_v3ModalPressed = 0; g_v3ModalDone = false; g_v3FirstPresentAt = 0; g_v3ShownAt = 0; g_v3Sel = 0;
        updatecheck::v3PageOpens = 0;
        updatecheck::testNotice.clear();
        // Persistent subtle corner notice when no other update notice is set
        osd::drawnTexts.clear(); osd::drawnRects.clear();
        DrawCornerNote(1920, 1080, "Mod menu: F10 / Start x3", 0xFFFFFFFF);
        CHECK(osd::drawnTexts.size() == 2 && osd::drawnTexts[1] == "v3.0.0 Major Update - Reinstall Required (click)");
        // Does not appear while g_promptOn is active
        const ULONGLONG t0 = 50000;
        V3NoticeTick(t0);
        CHECK(!g_v3ModalOn);
        g_promptOn = 1;
        V3NoticeTick(t0 + kV3ShowDelayMs + 500);
        CHECK(!g_v3ModalOn);
        g_promptOn = 0;
        // Appears automatically once delay elapsed and g_promptOn is clear
        V3NoticeTick(t0 + kV3ShowDelayMs + 600);
        CHECK(g_v3ModalOn == 1 && g_v3Sel == 0 && !g_v3ModalDone);
        // Draws centered modal with title, badge, link, and both buttons
        osd::drawnTexts.clear(); osd::drawnRects.clear();
        const float sc = DrawV3Notice(1920, 1080, t0 + kV3ShowDelayMs + 600);
        CHECK(sc > 0.f && g_v3BtnW[0] > 0.f && g_v3BtnW[1] > 0.f);
        bool sawTitle = false, sawBadge = false, sawLink = false, sawOpen = false, sawDismiss = false;
        for (const auto& s : osd::drawnTexts) {
            sawTitle |= s == "Nioh 3 Engine Fix v3.0.0 - Major Update";
            sawBadge |= s == "FRESH REINSTALL REQUIRED";
            sawLink |= s == "github.com/AhmxdNYC/Nioh-3-Engine/releases/latest";
            sawOpen |= s == "Open Download Page";
            sawDismiss |= s == "Dismiss";
        }
        CHECK(sawTitle && sawBadge && sawLink && sawOpen && sawDismiss);
        // Input guard ignores immediate N_OK right after appearing
        InterlockedOr(&g_v3ModalPressed, (LONG)N_OK);
        V3NoticeTick(t0 + kV3ShowDelayMs + 650);
        CHECK(g_v3ModalOn == 1 && updatecheck::v3PageOpens == 0);
        // Left/Right toggles selection; after guard, Enter/A opens download page & marks done
        InterlockedOr(&g_v3ModalPressed, (LONG)N_RIGHT);
        V3NoticeTick(t0 + kV3ShowDelayMs + 1000);
        CHECK(g_v3Sel == 1 && g_v3ModalOn == 1);
        InterlockedOr(&g_v3ModalPressed, (LONG)N_LEFT);
        V3NoticeTick(t0 + kV3ShowDelayMs + 1050);
        CHECK(g_v3Sel == 0 && g_v3ModalOn == 1);
        InterlockedOr(&g_v3ModalPressed, (LONG)N_OK);
        V3NoticeTick(t0 + kV3ShowDelayMs + 1100);
        CHECK(!g_v3ModalOn && g_v3ModalDone && updatecheck::v3PageOpens == 1);
        // Never re-opens once dismissed/handled
        V3NoticeTick(t0 + kV3ShowDelayMs + 20000);
        CHECK(!g_v3ModalOn);
        // Mouse click on Dismiss button closes cleanly without opening browser
        g_v3ModalDone = false; g_v3FirstPresentAt = t0;
        V3NoticeTick(t0 + kV3ShowDelayMs + 100);
        CHECK(g_v3ModalOn == 1);
        DrawV3Notice(1920, 1080, t0 + kV3ShowDelayMs + 100);
        const bool clicked = V3NoticeHandleMouse(g_v3BtnX[1] + 5.f, g_v3BtnY[1] + 5.f, true, true, t0 + kV3ShowDelayMs + 100 + kV3InputGuardMs + 10);
        CHECK(clicked && !g_v3ModalOn && g_v3ModalDone && updatecheck::v3PageOpens == 1);
    }
    char previewBase[1024]{};
    if(GetEnvironmentVariableA("N3_V3_PREVIEW",previewBase,sizeof previewBase)){
      for(int padStyle=0;padStyle<2;++padStyle){
        g_open=0;g_promptOn=0;menu_style::g_btnStyle=padStyle;g_v3ModalOn=1;g_v3Sel=0;g_v3MouseHover=-1;g_v3MouseVisible=false;
        osd::drawnRects.clear();osd::drawnTexts.clear();osd::drawnTextX.clear();osd::drawnTextY.clear();osd::drawnTextScale.clear();osd::drawnTextColor.clear();
        DrawImpl(1920,1080);char path[1100];snprintf(path,sizeof path,"%s-%d.tsv",previewBase,padStyle);
        FILE* f=nullptr;fopen_s(&f,path,"w");CHECK(f);
        for(auto& r:osd::drawnRects)fprintf(f,"R\t%f\t%f\t%f\t%f\t%u\n",r.x,r.y,r.w,r.h,r.color);
        for(size_t i=0;i<osd::drawnTexts.size();++i)fprintf(f,"T\t%f\t%f\t%f\t%u\t%s\n",osd::drawnTextX[i],osd::drawnTextY[i],osd::drawnTextScale[i],osd::drawnTextColor[i],osd::drawnTexts[i].c_str());
        fclose(f);
      }
      g_v3ModalOn=0;
    }
    return 0;
}
int main() {
    if (GetEnvironmentVariableA("N3_V3_ONLY", nullptr, 0)) { if (int rc = V3NoticeChecks()) return rc; puts("PASSED: v3.0.0 notice"); return 0; }
    { using namespace menu;
      int rows[kMenuRowCap];g_pages.Reset();savefiles::testAllowed=false;
      int n=PageRows(rows,true);bool visible=false;for(int i=0;i<n;++i)visible|=rows[i]==kSaveFilesRow;CHECK(visible);
      Change(kSaveFilesRow,0);CHECK(g_pages.page==pRoot);
      savefiles::testAllowed=true;n=PageRows(rows,true);bool found=false;for(int i=0;i<n;++i)found|=rows[i]==kSaveFilesRow;CHECK(found);
      Change(kSaveFilesRow,0);CHECK(g_pages.page==pSaveFiles);
      n=PageRows(rows,true);for(int i=0;i<3;++i){bool seen=false;for(int j=0;j<n;++j)seen|=rows[j]==kSaveNamedFirst+i;CHECK(seen);}
      Change(kSaveNamedFirst+1,0);CHECK(g_pages.page==pSaveFiles);Change(kSaveNamedFirst+1,0);CHECK(g_pages.page==pSaveActions);  // A twice (65817b40)CHECK(g_saveName=="Yoritomo Practice");
      Change(kSaveSwitchRow,0);CHECK(savefiles::requests==0);
      savefiles::testAllowed=false;Change(kSaveSwitchRow,0);CHECK(savefiles::requests==0);
      savefiles::testAllowed=true;Change(kSaveSwitchRow,0);Change(kSaveSwitchRow,0);CHECK(savefiles::requests==1);CHECK(savefiles::queuedName=="Yoritomo Practice");
      n=PageRows(rows,true);for(int i=0;i<n;++i)CHECK(rows[i]!=kSaveCancelRow+1);
      Change(kSaveCancelRow+1,0);CHECK(savefiles::requests==1);
      CHECK(savefiles::queuedName=="Yoritomo Practice");
      n=PageRows(rows,true);{bool live=false;for(int i=0;i<n;++i)live|=rows[i]==kSaveLiveRow;CHECK(!live);}
      savefiles::testLive=true;n=PageRows(rows,true);{bool live=false;for(int i=0;i<n;++i)live|=rows[i]==kSaveLiveRow;CHECK(live);}
      Change(kSaveLiveRow,0);CHECK(savefiles::liveName=="Yoritomo Practice");savefiles::testLive=false;savefiles::liveName.clear();
      savefiles::testAllowed=false;savefiles::testPending=true;g_pages.Reset();
      Change(kSaveFilesRow,0);CHECK(g_pages.page==pSaveFiles);
      n=PageRows(rows,true);bool cancelFound=false;
      for(int i=0;i<n;++i){cancelFound|=rows[i]==kSaveCancelRow;CHECK(rows[i]!=kSaveSwitchRow&&rows[i]!=kSaveBackupRow);}
      CHECK(cancelFound);Change(kSaveSwitchRow,0);CHECK(savefiles::requests==1);
      Change(kSaveCancelRow,0);CHECK(!savefiles::testPending&&savefiles::cancels==1);
      savefiles::testAllowed=false;g_pages.Reset();g_saveConfirm=0;
    }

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
    CHECK(g_pages.page == pRoot && g_sel == kPageRow + pDisplay);
    int rootN = PageRows(rows, true);
    // #38437 top rows: Mod menu, Close, Report; 1.8.41 Share data (root only); then Display Overlays, Camera settings, Settings, Close
    CHECK(rootN == 13 && rows[0] == kModMenuRow && rows[1] == kCloseTopRow && rows[2] == kReportRow && rows[3] == kShareDataRow && rows[4] == kPageRow + pDisplay &&
          rows[5] == kPageRow + pCamera && rows[6] == kPageRow + pSettings && rows[7] == kSaveFilesRow && rows[8] == kUpdatePageRow && rows[9] == kModsTabRow && rows[10] == kPatchNotesRow && rows[11] == kReverseModsRow && rows[12] == kClose);  // TASK #197309 Mods
    {  // 1.8.41 data-sharing opt-in: OFF by default, never the landing row, A flips, Left / Right set, nothing else touches it
        CHECK(!crashupload::g_share && crashupload::g_shareSets == 0 && FirstOwnRow(rows, rootN) == kPageRow + pDisplay);
        Change(kShareDataRow, -1); CHECK(!crashupload::g_share && crashupload::g_shareSets == 0);   // already off: no write
        Change(kShareDataRow, 0);  CHECK(crashupload::g_share && crashupload::g_shareSets == 1);
        Change(kShareDataRow, 1);  CHECK(crashupload::g_share && crashupload::g_shareSets == 1);
        Change(kShareDataRow, -1); CHECK(!crashupload::g_share && crashupload::g_shareSets == 2);
        char lab[64]; RowLabel(kShareDataRow, lab, sizeof lab); CHECK(!strcmp(lab, "Share data"));
        crashupload::g_shareSets = 0;
        osd::drawnTexts.clear(); osd::drawnTextX.clear(); osd::drawnTextY.clear(); osd::drawnTextColor.clear(); osd::drawnTextScale.clear(); osd::drawnRects.clear();
        DrawImpl(1920u, 1080u);  // the row is on the drawn first page, showing OFF
        bool seen = false; for (auto& t : osd::drawnTexts) seen |= t.find("Share data") != std::string::npos;
        if (!seen) for (auto& t : osd::drawnTexts) printf("  ROOT[%s]\n", t.c_str());
        CHECK(seen);
    }
    CHECK(strcmp(PageName(pDisplay), "Display Overlays") == 0 && strcmp(PageName(pFrameGen), "Frame Gen") == 0);
    // every page keeps the three top rows first and ends with Back (stable layout: nothing else is added dynamically)
    for (int p : {pSettings, pDisplay, pOvController, pOvFrameMeter, pOvInput, pOvFps, pOvLook, pOvHud, pCamera, pSCpu, pSGpu, pSGame, pFrameGen}) {
        g_pages.page = p;
        const int n = PageRows(rows, true);
        CHECK(n >= 4 && rows[0] == kModMenuRow && rows[1] == kCloseTopRow && rows[2] == kReportRow && rows[n - 1] == kBackRow);
    }
    g_pages.Reset();
    // Display Overlays: sub-pages (incl. Color filter & Game HUD), global sky controls and loading-screen auto-click
    Change(kPageRow + pDisplay, 0);
    {
        const int n = PageRows(rows, true);
        CHECK(g_pages.page == pDisplay && n == 15 && rows[3] == kPageRow + pOvController && rows[4] == kPageRow + pOvFrameMeter &&
              rows[5] == kPageRow + pOvInput && rows[6] == kPageRow + pOvFps && rows[7] == kTimeOfDayRow && rows[8] == kWeatherRow &&
              rows[9] == kPageRow + pOvLook && rows[10] == kPageRow + pOvHud &&
              rows[11] >= kSettingRow && !strcmp(kConfigSettings[rows[11] - kSettingRow].key, "HideOverlaysInGameMenus") &&  // human #156704
              rows[12] == kAutoCont && rows[13] == kResetPageRow && rows[14] == kBackRow);
    }
    {   // 'Color filter' sub-page: all 6 Look rows, Reset to defaults, then Back
        const int saved = g_pages.page;
        g_pages.page = pOvLook;
        const int n = PageRows(rows, true);
        CHECK(n == 3 + kLookRowN + 2 && rows[n - 2] == kResetPageRow && rows[n - 1] == kBackRow);
        for (int i = 0; i < kLookRowN; ++i) CHECK(rows[3 + i] == kLookRowFirst + i);
        g_pages.page = saved;
    }
    {   // 'Game HUD >' page: master Hide game HUD on top, then every per-element row once (hudhide::kElems), then Back
        const int saved = g_pages.page;
        g_pages.page = pOvHud;
        const int n = PageRows(rows, true);
        CHECK(n == 3 + 1 + hudhide::kElemN + 2 && rows[3] == HideHudSettingRow() && rows[n - 1] == kBackRow);
        for (int e = 0; e < hudhide::kElemN; ++e) {
            int seen = 0;
            for (int r = 4; r < n - 2; ++r) seen += !strcmp(kConfigSettings[rows[r] - kSettingRow].key, hudhide::kElems[e].key);
            CHECK(seen == 1);
        }
        g_pages.page = saved;
    }
    // FPS page: FPS rows and timing diagnostics, no performance rows
    g_pages.page = pOvFps;
    {
        const int n = PageRows(rows, false);
        bool fps = false, xts = false, perf = false;
        for (int i = 0; i < n; ++i) { fps |= rows[i] == kFps; xts |= rows[i] == kXTS; perf |= rows[i] == kLat || rows[i] == kEpPre; }
        CHECK(fps && xts && !perf);
    }
    // Controller / Input display pages split the config keys
    auto cfgIndex = [&](const char* key) { for (int i = 0; i < kConfigN; ++i) if (!strcmp(kConfigSettings[i].key, key)) return i; return -1; };
    const int pad = cfgIndex("ControllerDisplay"), padColor = cfgIndex("ControllerDisplayPressColor"), style = cfgIndex("ButtonStyle");
    const int inp = cfgIndex("InputDisplay"), inpRows = cfgIndex("InputDisplayRows");
    CHECK(pad >= 0 && padColor >= 0 && style >= 0 && inp >= 0 && inpRows >= 0);
    auto has = [&](int page, int id) {
        g_pages.page = page;
        const int n = PageRows(rows, false);
        for (int i = 0; i < n; ++i) if (rows[i] == id) return true;
        return false;
    };
    CHECK(has(pOvController, kSettingRow + pad) && has(pOvController, kSettingRow + padColor) && has(pOvController, kSettingRow + style));
    CHECK(!has(pOvController, kSettingRow + inp) && has(pOvInput, kSettingRow + inp) && has(pOvInput, kSettingRow + inpRows) && !has(pOvInput, kSettingRow + pad));
    {  // #98294: the pad debug row must be reachable in layout 0 (Input display page), where its lines are drawn
        const int dbg = cfgIndex("PadDebug");
        CHECK(dbg >= 0 && has(pOvInput, kSettingRow + dbg) && !has(pOvController, kSettingRow + dbg) && PadDebugSettingRow() == kSettingRow + dbg);
    }
    // Frame meter page: meter, Ki window and every Training toggle row
    {
        g_pages.page = pOvFrameMeter;
        const int n = PageRows(rows, true);
        // human 2026-12-19: no 'Frame meter' on/off row (the Mods page is the only switch)
        CHECK(n == 3 + 4 + kPsToggleN + 3 + 3 && rows[3] == kFrameMeterStyleRow && rows[4] == kFrameMeterSizeRow &&
              rows[5] == kFrameMeterScaleRow && rows[6] == kFrameMeterXRow && rows[7] == kFrameMeterYRow &&  // human #156704
              rows[8] == kPsAllRowsRow && rows[9] == kKiWindowRow && rows[10] == kPsRowFirst &&
              rows[17] == kPsAllKeysRow && rows[18] == kPsRowFirst + 7 && rows[n - 3] == kPsRowFirst + kPsToggleN - 1);
        bool master = false; for (int i = 0; i < n; ++i) master = master || rows[i] == kFrameMeterRow;
        CHECK(!master);
    }
    g_pstGet = HarnessPstGet;
    g_pstSet = HarnessPstSet;
    CHECK(has(pOvFrameMeter,kFrameMeterSizeRow) && kFrameMeterSizeWhat==34);
    Change(kFrameMeterSizeRow,1);CHECK(g_psv[34]==1);
    Change(kFrameMeterSizeRow,1);CHECK(g_psv[34]==2);
    Change(kFrameMeterSizeRow,1);CHECK(g_psv[34]==2);
    Change(kFrameMeterSizeRow,0);CHECK(g_psv[34]==0);
    Change(kFrameMeterSizeRow,-1);CHECK(g_psv[34]==0);
    // human #156704: Meter size / Position X / Position Y rows step Training's PracticeStat 38..40 with PstStep
    g_psv[38]=100;g_psv[39]=-1;g_psv[40]=-1;
    Change(kFrameMeterScaleRow,1);CHECK(g_psv[38]==110);
    Change(kFrameMeterScaleRow,-1);Change(kFrameMeterScaleRow,-1);CHECK(g_psv[38]==90);
    Change(kFrameMeterScaleRow,0);CHECK(g_psv[38]==100);
    Change(kFrameMeterXRow,1);CHECK(g_psv[39]==55);
    Change(kFrameMeterXRow,1);CHECK(g_psv[39]==60);
    Change(kFrameMeterXRow,0);CHECK(g_psv[39]==-1);
    Change(kFrameMeterYRow,-1);CHECK(g_psv[40]==60);
    CHECK(DefaultPsWhat(kFrameMeterScaleRow)==38 && DefaultPsWhat(kFrameMeterYRow)==40);
    g_psv[38]=0;Change(kFrameMeterXRow,1);CHECK(g_psv[39]==-1);  // older Training (scale 0 / missing): row does nothing
    g_psv[38]=100;g_psv[40]=-1;
    {   // human #156704: overlays hide only while a game menu is open and the mod menu is closed, unless switched off
        g_ovMenuGate=1;g_open=0;g_cfg.ovMenuHide=1;CHECK(OverlaysHiddenForGameMenu());
        g_open=1;CHECK(!OverlaysHiddenForGameMenu());g_open=0;
        g_cfg.ovMenuHide=0;CHECK(!OverlaysHiddenForGameMenu());g_cfg.ovMenuHide=1;
        g_ovMenuGate=0;CHECK(!OverlaysHiddenForGameMenu());
        g_ovMenuGate=0;g_gameMenuOpen=1;CHECK(!OverlaysHiddenForGameMenu());g_gameMenuOpen=0;  // #156832: stop flags alone (Practice freeze) keep overlays
        int ovRow=-1;for(int i=0;i<kConfigN;++i)if(!strcmp(kConfigSettings[i].key,"HideOverlaysInGameMenus"))ovRow=kSettingRow+i;
        CHECK(ovRow>=0&&has(pDisplay,ovRow));
    }
    {   // regression #157059 (8ae47264, #156832): the REAL PauseDetect, fed a fake frame manager whose stop flag 58B is up while frames
        // advance (the Training Practice freeze / F9), must open the pause gate (g_gameMenuOpen, hold-repeat) but NOT the overlay hide gate;
        // only the game menu signal or control-off bit 0 may hide overlays. Both game signals are unverified here (g_menuSigOk / g_ctlSigOk 0).
        alignas(16) static uint8_t fakeG[0x700] = {};
        static uint64_t gSlot = 0; gSlot = (uint64_t)(uintptr_t)fakeG;
        const auto savedBase = g_host.base; const auto savedKnown = g_host.knownBuild; const bool savedMenuOk = g_menuSigOk, savedCtlOk = g_ctlSigOk;
        const AnyBuildOk savedAnyb = g_anyb;
        g_host.base = reinterpret_cast<decltype(g_host.base)>(reinterpret_cast<uint8_t*>(&gSlot) - kRvaFrameMgrPtr); g_host.knownBuild = true;
        g_anyb.pause = true;
        g_menuSigOk = false; g_ctlSigOk = false; g_cfg.ovMenuHide = 1; g_open = 0;
        ULONGLONG t = 1000000; uint32_t fc = 1;
        auto tick = [&](uint8_t flags, ULONGLONG dt) {
            for (int i = 0; i < 6; ++i) fakeG[kOffStopFlags + i] = (uint8_t)((flags >> i) & 1);
            memcpy(fakeG + kOffFrameCounter, &fc, 4); ++fc; t += dt; PauseDetect(t);
        };
        tick(0, 16); tick(0, 16);
        CHECK(!g_stopPaused && !g_gameMenuOpen && !g_ovMenuGate && !OverlaysHiddenForGameMenu());
        for (int i = 0; i < 25; ++i) tick(0x08, 16);   // 58B held 400 ms with the frame counter moving: a Practice freeze
        CHECK(g_stopPaused && g_gameMenuOpen == 1);    // the stop-flag pause path itself still works (hold-repeat gate)
        CHECK(g_ovMenuGate == 0 && !OverlaysHiddenForGameMenu());  // ...but the frame meter / FPS / input overlays stay on
        for (int i = 0; i < 25; ++i) tick(0x10, 16);   // 58C (the other game-time stop) behaves the same
        CHECK(g_stopPaused && g_ovMenuGate == 0 && !OverlaysHiddenForGameMenu());
        for (int i = 0; i < 25; ++i) tick(0x18, 16);
        CHECK(g_ovMenuGate == 0 && !OverlaysHiddenForGameMenu());
        tick(0, 16); tick(0, 16);
        CHECK(!g_stopPaused && !g_gameMenuOpen && !g_ovMenuGate);
        g_host.base = savedBase; g_host.knownBuild = savedKnown; g_menuSigOk = savedMenuOk; g_ctlSigOk = savedCtlOk; g_anyb = savedAnyb;
        g_stopPaused = false; g_gameMenuOpen = 0; g_ovMenuGate = 0; g_pauseCandSince = 0;
    }
    // #79098 Variable rate shading page: reachable, one row per value, nothing moves until a row is touched, reset works.
    {
        const int savedPage = g_pages.page, savedDepth = g_pages.depth, savedSel = g_sel;
        const bool dirtyWas = g_dirty, editedWas = g_vrsEdited;
        CHECK(has(pSGpu, kVrs) && !has(pSGpu, kVrsPageRow) && !has(pExtra, kVrsPageRow) && !has(pDisplay, kVrsPageRow));  // #79450 one switch, no values page
        {  // #179193: a missing kItems row zero-fills kVrs. GPU then draws (null) and Change crashes on tech[0].
            char lab[64];
            RowLabel(kVrs, lab, (int)sizeof lab);
            CHECK(!strcmp(lab, "World shading strength"));
            const int gpuPage = g_pages.page, gpuSel = g_sel;
            const LONG wasOpen = g_open;
            g_pages.page = pSGpu;
            g_sel = kVrs;
            g_open = 1;
            osd::drawnTexts.clear();
            DrawImpl(1920u, 1080u);
            bool named = false, nul = false;
            for (const auto& d : osd::drawnTexts) {
                if (d.find("World shading") != std::string::npos) named = true;
                if (d.find("(null)") != std::string::npos) nul = true;
            }
            if (!named || nul) for (const auto& d : osd::drawnTexts) printf("  GPU[%s]\n", d.c_str());
            CHECK(named && !nul);
            g_open = wasOpen;
            g_pages.page = gpuPage;
            g_sel = gpuSel;
        }
        CHECK(std::string(PageName(pVrsTune)) == "Variable rate shading");
        g_vrsVals = vrsmenu::Values{}; g_bootVrs = false; g_vrsEdited = false; g_dirty = false; gpuopt::g_vrsLiveCalls = 0;
        gpuopt::g_vrsSupportStub = -1; Change(kVrsPageRow, 0); CHECK(g_pages.page != pVrsTune);  // no hardware VRS: page stays shut
        gpuopt::g_vrsSupportStub = 1; g_dirty = false;
        Change(kVrsPageRow, 0); CHECK(g_pages.page == pVrsTune);
        CHECK(!g_vrsEdited && !g_dirty && gpuopt::g_vrsLiveCalls == 0);  // opening the page changes nothing
        int r[kMenuRowCap]; int rn = PageRows(r, true);
        CHECK(!g_vrsAdvanced && rn == 3 + 3 + 2 && r[3] == kVrsRowFirst + vrsmenu::kRowStrength && r[4] == kVrsRowFirst + vrsmenu::kRowLevel && r[5] == kVrsRowFirst + vrsmenu::kRowAdvanced && r[rn - 1] == kBackRow);  // #150941 strength first  // #79382 simple page: level + advanced only
        Change(kVrsRowFirst + vrsmenu::kRowLevel, 1); CHECK(vrsmenu::LevelOf(g_vrsVals) == vrsmenu::kLevelMedium && g_vrsEdited && g_dirty && gpuopt::g_vrsLiveCalls == 1 && gpuopt::g_vrsLiveStub.rate == 0 && gpuopt::g_vrsLiveStub.layouts == 7 && g_bootVrs);
        Change(kVrsRowFirst + vrsmenu::kRowLevel, -1); CHECK(g_vrsVals.mode == 0 && !g_bootVrs && gpuopt::g_vrsLiveStub.mode == 0);
        g_vrsEdited = false; g_dirty = false; gpuopt::g_vrsLiveCalls = 0;
        Change(kVrsRowFirst + vrsmenu::kRowAdvanced, 0); CHECK(g_vrsAdvanced && !g_vrsEdited && !g_dirty && gpuopt::g_vrsLiveCalls == 0);  // showing rows is not an edit
        rn = PageRows(r, true);
        CHECK(rn == 3 + vrsmenu::kRowN + 1 && r[3] == kVrsRowFirst && r[3 + vrsmenu::kRowReset] == kVrsRowFirst + vrsmenu::kRowReset && r[rn - 1] == kBackRow);
        CHECK(g_sel == kVrsRowFirst);
        Change(kVrsRowFirst + vrsmenu::kRowReset, 1); CHECK(!g_vrsEdited && gpuopt::g_vrsLiveCalls == 0);  // reset takes A only
        Change(kVrsRowFirst + vrsmenu::kRowMode, -1); CHECK(g_vrsVals.mode == 0 && !g_vrsEdited);  // already at the end: no change, no save
        Change(kVrsRowFirst + vrsmenu::kRowRate, 1);
        CHECK(g_vrsVals.rate == 1 && g_vrsEdited && g_dirty && gpuopt::g_vrsLiveCalls == 1 && gpuopt::g_vrsLiveStub.rate == 1);
        Change(kVrsRowFirst + vrsmenu::kRowMode, 1); CHECK(g_vrsVals.mode == 1 && g_bootVrs && gpuopt::g_vrsLiveStub.mode == 1);
        Change(kVrsRowFirst + vrsmenu::kRowSkip, 1); CHECK(!g_vrsVals.skip && !gpuopt::g_vrsLiveStub.skip);
        Change(kVrsRowFirst + vrsmenu::kRowWide, 1); CHECK(g_vrsVals.wide == 6 && gpuopt::g_vrsLiveStub.wide == 6);
        Change(kVrsRowFirst + vrsmenu::kRowReset, 0);
        CHECK(g_vrsVals.mode == 0 && g_vrsVals.layouts == 7 && g_vrsVals.rate == 0 && g_vrsVals.skip && g_vrsVals.keep && g_vrsVals.wide == 0 && !g_bootVrs && gpuopt::g_vrsLiveStub.mode == 0 && gpuopt::g_vrsLiveStub.wide == 0);
        Change(kVrs, 0); CHECK(g_bootVrs && g_vrsPresetOn && g_vrsVals.mode == 1 && g_vrsVals.wide == vrsmenu::kWideSharpChars && gpuopt::g_vrsLiveStub.mode == 1 && gpuopt::g_vrsLiveStub.wide == vrsmenu::kWideSharpChars);  // #151155 ON = 2x2 + glitter guard + sharp chars (70)
        Change(kVrsRowFirst + vrsmenu::kRowLayouts, -1); CHECK(g_vrsVals.layouts == 6 && !g_vrsPresetOn);
        Change(kVrs, 0); CHECK(!g_bootVrs && !g_vrsPresetOn && g_vrsVals.mode == 0 && g_vrsVals.layouts == 6);
        // #151081 the strength slider is on the GPU page row itself (the VRS page has no link): Left/Right walk Off..6 and stop at the ends
        g_vrsVals = vrsmenu::Values{}; g_bootVrs = false; g_vrsPresetOn = false;
        Change(kVrs, -1); CHECK(vrsmenu::StrengthOf(g_vrsVals) == 0 && !g_bootVrs);
        for (int s = 1; s <= vrsmenu::kStrengthTop; ++s) { Change(kVrs, 1); CHECK(vrsmenu::StrengthOf(g_vrsVals) == s && g_bootVrs && !g_vrsPresetOn && gpuopt::g_vrsLiveStub.mode == g_vrsVals.mode && gpuopt::g_vrsLiveStub.wide == g_vrsVals.wide); }
        Change(kVrs, 1); CHECK(vrsmenu::StrengthOf(g_vrsVals) == vrsmenu::kStrengthTop);
        for (int s = vrsmenu::kStrengthTop - 1; s >= 0; --s) { Change(kVrs, -1); CHECK(vrsmenu::StrengthOf(g_vrsVals) == s); }
        CHECK(!g_bootVrs && gpuopt::g_vrsLiveStub.mode == 0);
        { char vb[64]; uint32_t vc = 0; Change(kVrs, 1); Change(kVrs, 1); Change(kVrs, 1); Value(kVrs, vb, sizeof vb, vc); CHECK(strstr(vb, "3 2x2, moving sharp") != nullptr); }
        Change(kVrs, 0); CHECK(!g_bootVrs && g_vrsVals.mode == 0);  // A turns any strength Off
        g_vrsVals = vrsmenu::Values{}; g_vrsVals.mode = 3; g_vrsVals.layouts = 5; g_pages.page = savedPage; Change(kVrsPageRow, 0); CHECK(g_vrsAdvanced);  // saved Custom values open with their rows showing
        g_vrsAdvanced = false;
        g_vrsVals = vrsmenu::Values{}; g_bootVrs = false; g_vrsPresetOn = false; g_vrsEdited = editedWas; g_dirty = dirtyWas;
        gpuopt::g_vrsSupportStub = 0; gpuopt::g_vrsLiveCalls = 0;
        g_pages.page = savedPage; g_pages.depth = savedDepth; g_sel = savedSel;
    }
    // Style is persistent, directional, append-only, and unavailable on an older Training module.
    CHECK(has(pOvFrameMeter,kFrameMeterStyleRow) && !has(pDisplay,kFrameMeterStyleRow));
    CHECK(kFrameMeterStyleWhat==33 && g_psv[33]==0);
    Change(kFrameMeterStyleRow,1); CHECK(g_psv[33]==1);
    Change(kFrameMeterStyleRow,1); CHECK(g_psv[33]==1);
    Change(kPsAllRowsRow,-1); CHECK(g_psv[33]==1);
    Change(kPsAllKeysRow,1); CHECK(g_psv[33]==1);
    Change(kFrameMeterStyleRow,-1); CHECK(g_psv[33]==0);
    Change(kFrameMeterStyleRow,0); CHECK(g_psv[33]==1);
    g_pstGet=HarnessPstUnavailable;
    Change(kFrameMeterStyleRow,-1); CHECK(g_psv[33]==1 && strstr(g_psNote,"Needs"));
    g_pstGet=HarnessPstGet; Change(kFrameMeterStyleRow,-1); CHECK(g_psv[33]==0);
    for(int i=0;i<35;++i)g_psv[i]=0; g_psNote[0]=0;
    // Display sky sliders use the persistent Nioh3Weather ABI (not Training, #204526), including midnight/noon and endpoint clamps.
    g_wxGet = HarnessPstGet; g_wxSet = HarnessPstSet;
    CHECK(has(pDisplay, kTimeOfDayRow) && has(pDisplay, kWeatherRow));
    CHECK(!has(pOvFrameMeter, kTimeOfDayRow) && !has(pSettings, kWeatherRow));
    char skyText[32];
    SkyValueText(kTimeOfDayRow, 0, skyText, sizeof(skyText)); CHECK(!strcmp(skyText, "Stock"));
    Change(kTimeOfDayRow, 1); CHECK(g_psv[12] == 1 && g_skyPersist == 1);
    SkyValueText(kTimeOfDayRow, g_psv[12], skyText, sizeof(skyText)); CHECK(!strcmp(skyText, "12:00 am"));
    Change(kTimeOfDayRow, 1); CHECK(g_psv[12] == 2);
    SkyValueText(kTimeOfDayRow, 2, skyText, sizeof(skyText)); CHECK(!strcmp(skyText, "12:30 am"));
    SkyValueText(kTimeOfDayRow, 25, skyText, sizeof(skyText)); CHECK(!strcmp(skyText, "12:00 pm"));
    SkyValueText(kTimeOfDayRow, 48, skyText, sizeof(skyText)); CHECK(!strcmp(skyText, "11:30 pm"));
    g_psv[12] = 48; Change(kTimeOfDayRow, 1); CHECK(g_psv[12] == 48);
    Change(kTimeOfDayRow, -1); CHECK(g_psv[12] == 47);
    Change(kTimeOfDayRow, 0); CHECK(g_psv[12] == 0);
    const int saved = g_skyPersist; Change(kTimeOfDayRow, -1); CHECK(g_psv[12] == 0 && g_skyPersist == saved);
    const char* weather[] = {"Stock", "Clear", "Overcast", "Rain", "Storm", "Snow"};
    for (int i = 0; i < 6; ++i) { SkyValueText(kWeatherRow, i, skyText, sizeof(skyText)); CHECK(!strcmp(skyText, weather[i])); }
    for (int i = 0; i < 9; ++i) Change(kWeatherRow, 1);
    CHECK(g_psv[13] == 5); Change(kWeatherRow, -1); CHECK(g_psv[13] == 4);
    Change(kWeatherRow, 0); CHECK(g_psv[13] == 0);
    g_cfg.layout = 1; CHECK(has(pDisplay, kTimeOfDayRow) && has(pDisplay, kWeatherRow)); g_cfg.layout = 0;
    g_wxGet = nullptr; g_wxSet = nullptr;  // Nioh3Weather missing: no speculative writes, Training is never used for the sky
    const int noWrite = g_skyPersist;
    Change(kTimeOfDayRow, 1); Change(kWeatherRow, 1);
    CHECK(g_psv[12] == 0 && g_psv[13] == 0 && g_skyPersist == noWrite);
    CHECK(strstr(g_skyNote, "Needs the Weather"));
    SkyValueText(kTimeOfDayRow, -1, skyText, sizeof(skyText)); CHECK(!strcmp(skyText, "needs Weather"));
    g_wxGet = [](int) { return -2; }; g_wxSet = [](int, int, int) { ++g_skyPersist; return -2; };  // hook failed on this game version
    Change(kWeatherRow, 1); CHECK(g_skyPersist == noWrite && strstr(g_skyNote, "could not hook"));
    SkyValueText(kWeatherRow, SkyGet(kWeatherWhat), skyText, sizeof(skyText)); CHECK(!strcmp(skyText, "off: game version"));
    g_wxGet = nullptr; g_wxSet = nullptr; g_skyNote[0] = 0;
    // the masters moved from Practice: Right = all ON, Left = all OFF. Not the boss meter / frame meter on-off (7): Mods page only (human 2026-12-19)
    g_fm = 1;
    Change(kPsAllRowsRow, 1);
    CHECK(g_fm == 1 && PsMasterState(false) == 1 && g_psv[10] == 1);
    Change(kPsAllRowsRow, -1);
    CHECK(g_fm == 1 && PsMasterState(false) == 0 && g_psv[10] == 0);
    g_psv[24] = 1;
    CHECK(PsMasterState(true) == 2);
    Change(kPsAllKeysRow, 0);
    CHECK(PsMasterState(true) == 1 && g_psv[18] == 1 && g_psv[32] == 1 && g_psv[10] == 0);
    g_fm = 0;
    Change(kFrameMeterRow, 0);
    CHECK(g_fm == 1);
    Change(kFrameMeterRow, -1);
    CHECK(g_fm == 0);
    g_kw = 1;
    Change(kKiWindowRow, 0);
    CHECK(g_kw == 0);
    Change(kKiWindowRow, 0);
    CHECK(g_kw == 1);
    g_pstGet = nullptr;
    g_pstSet = nullptr;
    // Camera page: the existing camera-effects option
    CHECK(has(pCamera, kEp9) && !has(pCamera, kLat));
    // The Camera page always draws a panel (every row + Back) at several screen sizes, and B leaves it
    {
        g_pages.Reset(); g_sel = TopLevelSel();
        const LONG wasOpen = g_open; g_open = 1;
        EnterPage(pCamera);
        CHECK(g_pages.page == pCamera && g_sel >= kCamRowFirst && g_sel < kCamRowFirst + kCamRowN);
        for (unsigned width : {800u, 1280u, 1920u, 3840u}) {
            const unsigned height = width == 800u ? 600u : width * 9 / 16;
            osd::drawnRects.clear(); osd::drawnTexts.clear();
            CHECK(DrawImpl(width, height) > 0 && !osd::drawnRects.empty() && !osd::drawnTexts.empty());
            bool title = false, back = false, reset = false;
            for (const auto& t : osd::drawnTexts) { title |= t == "Camera settings"; back |= t == "Back"; reset |= t == "Return to default camera"; }
            if (!(title && back && reset)) { printf("camera page W%u title %d back %d reset %d\n", width, title, back, reset); for (auto& t : osd::drawnTexts) printf("  [%s]\n", t.c_str()); }
            CHECK(title);
        }
        for (int i = 0; i < 20; ++i) Move(+1);  // walk the whole page incl. wrap, drawing each step
        for (int i = 0; i < 14; ++i) { Move(+1); osd::drawnTexts.clear(); CHECK(DrawImpl(1280, 720) > 0 && !osd::drawnTexts.empty()); }
        g_sel = kBackRow; osd::drawnTexts.clear();
        CHECK(DrawImpl(1280, 720) > 0);
        bool back = false; for (const auto& t : osd::drawnTexts) back |= t == "Back";
        CHECK(back);
        Back();
        CHECK(g_pages.page == pRoot && g_open);
        g_open = wasOpen; g_pages.Reset(); g_sel = TopLevelSel();
    }
    // Camera controls write the real probe keys, preserve the other axis, and reset both.
    {
        g_camProbePresentForTest = 0;
        Change(kCamRowFirst + kCamRight, -1);
        CHECK(g_camRight == 0.f && strstr(g_camNote, "CamKiProbe"));
        g_pages.Reset(); EnterPage(pCamera); g_sel = kCamRowFirst + kCamRight; g_open = 1;
        osd::drawnTexts.clear();
        CHECK(DrawImpl(1920, 1080) > 0);
        bool need = false;
        for (const auto& t : osd::drawnTexts) need |= t.find("CamKiProbe.asi not loa") != std::string::npos;
        CHECK(need);
        g_camProbePresentForTest = 1;
        wchar_t temp[MAX_PATH], folder[MAX_PATH];
        GetTempPathW(MAX_PATH, temp); GetTempFileNameW(temp, L"cam", 0, folder);
        DeleteFileW(folder); CHECK(CreateDirectoryW(folder, nullptr));
        const auto savedIni = g_ini;
        g_ini = std::wstring(folder) + L"\\EngineFix.ini";
        const auto probe = CamIniPath();
        WritePrivateProfileStringW(L"CamKiProbe", L"CamOffsetUp", L"80", probe.c_str());
        Change(kCamRowFirst + kCamRight, -1);
        CHECK(GetPrivateProfileIntW(L"CamKiProbe", L"CamOffsetRight", 999, probe.c_str()) == -20);
        CHECK(g_camUp == 80.f);
        for (int i = 0; i < 30; ++i) Change(kCamRowFirst + kCamRight, 1);
        CHECK(g_camRight == 400.f);
        Change(kCamRowFirst + kCamUp, -1); CHECK(g_camUp == 60.f);
        Change(kCamRowFirst + kCamRight, 0); CHECK(g_camRight == 0.f && g_camUp == 60.f);
        Change(kCamRowFirst + kCamReset, 0);
        CHECK(!CamAny());
        CHECK(GetPrivateProfileIntW(L"CamKiProbe", L"CamOffsetUp", 999, probe.c_str()) == 999);
        CHECK(GetPrivateProfileIntW(L"CamKiProbe", L"CamOffsetRight", 999, probe.c_str()) == 999);
        CHECK(has(pCamera, kCamRowFirst + kCamRight) && has(pCamera, kCamRowFirst + kCamUp));
        CHECK(kCamRowN == 5 && has(pCamera, kCamRowFirst + kCamDistance) && has(pCamera, kCamRowFirst + kCamLens));
        CHECK(has(pCamera, kLockOnCamRow) && !has(pSGame, kLockOnCamRow));
        Change(kLockOnCamRow, -1); CHECK(g_lockOn == 90);
        CHECK(GetPrivateProfileIntW(L"CamKiProbe", L"LockOnStrength", 999, probe.c_str()) == 90);
        Change(kLockOnCamRow, 0); CHECK(g_lockOn == 100 && !CamAny());
        Change(kLockOnCamRow, 1); CHECK(g_lockOn == 100);
        for (int i = 0; i < 20; ++i) Change(kLockOnCamRow, -1);
        CHECK(g_lockOn == 0);
        g_pages.page = pCamera;  // has() above left the page on Game; the reset row resets the CURRENT page
        Change(kCamRowFirst + kCamReset, 0); CHECK(g_lockOn == 100 && !CamAny());
        CHECK(has(pCamera, kCamYawRow) && has(pCamera, kCamPitchRow));
        CHECK(!has(pSGame, kCamYawRow) && !has(pSGame, kCamPitchRow));
        Change(kCamYawRow, 1); CHECK(g_camYaw == 5.f);
        CHECK(GetPrivateProfileIntW(L"CamKiProbe", L"CamYawDeg", 999, probe.c_str()) == 5);
        Change(kCamYawRow, 0); CHECK(g_camYaw == 0.f && !CamAny());
        Change(kCamPitchRow, -1); CHECK(g_camPitch == -5.f);
        CHECK(GetPrivateProfileIntW(L"CamKiProbe", L"CamPitchDeg", 999, probe.c_str()) == -5);
        g_pages.page = pCamera;
        Change(kCamRowFirst + kCamReset, 0); CHECK(g_camYaw == 0.f && g_camPitch == 0.f && g_lockOn == 100 && !CamAny());
        // Every slider crosses the actual unset center; restarting preserves saved values.
        for (int axis : {kCamRight, kCamUp, kCamDistance, kCamLens}) {
            Change(kCamRowFirst + axis, -1); CHECK(CamValue(axis) < 0.f);
            CamReadIni(); CHECK(CamValue(axis) < 0.f);
            Change(kCamRowFirst + axis, 1); CHECK(CamValue(axis) == 0.f && !CamAny());
            Change(kCamRowFirst + axis, 1); CHECK(CamValue(axis) > 0.f);
            Change(kCamRowFirst + axis, -1); CHECK(CamValue(axis) == 0.f && !CamAny());
            Change(kCamRowFirst + axis, 1); Change(kCamRowFirst + axis, 0); CHECK(!CamAny());
        }
        CHECK(GetPrivateProfileIntW(L"CamKiProbe", L"CamDist", 999, probe.c_str()) == 999);
        CHECK(GetPrivateProfileIntW(L"CamKiProbe", L"CamFovDeg", 999, probe.c_str()) == 999);
        Change(kCamRowFirst + kCamDistance, -1); CHECK(g_camDist == kCamDistDefault - kCamDistStep);
        Change(kCamRowFirst + kCamLens, 1); CHECK(g_camFov == kCamFovDefault + kCamFovStep);
        CHECK(g_camDist == kCamDistDefault - kCamDistStep); // preserve other axis
        for (int i = 0; i < 100; ++i) { Change(kCamRowFirst + kCamDistance, -1); Change(kCamRowFirst + kCamLens, -1); }
        CHECK(g_camDist == kCamDistMin && g_camFov == kCamFovMin);
        for (int i = 0; i < 200; ++i) { Change(kCamRowFirst + kCamDistance, 1); Change(kCamRowFirst + kCamLens, 1); }
        CHECK(g_camDist == kCamDistMax && g_camFov == kCamFovMax);
        Change(kCamRowFirst + kCamReset, 0); CHECK(!CamAny());
        // Old off-grid absolute overrides still reach zero rather than skipping it.
        WritePrivateProfileStringW(L"CamKiProbe", L"CamDist", L"470", probe.c_str());
        WritePrivateProfileStringW(L"CamKiProbe", L"CamFovDeg", L"46", probe.c_str());
        Change(kCamRowFirst + kCamDistance, 1); CHECK(g_camDist == 530.f);
        Change(kCamRowFirst + kCamDistance, 1); CHECK(g_camDist == 0.f);
        Change(kCamRowFirst + kCamLens, 1); CHECK(g_camFov == 0.f && !CamAny());
        DeleteFileW(probe.c_str()); RemoveDirectoryW(folder); g_ini = savedIni;
    }
    // Settings: CPU / GPU / Game / Frame Gen, performance only
    g_pages.Reset();
    {
        g_pages.page = pSettings;
        const int n = PageRows(rows, true);
        CHECK(n == 3 + 1 + 4 + 3 && rows[3] == kEpPre && rows[4] == kPageRow + pSCpu && rows[5] == kPageRow + pSGpu && rows[6] == kPageRow + pSGame && rows[7] == kPageRow + pFrameGen && rows[8] == kSave && rows[9] == kResetPageRow && rows[10] == kBackRow);
        CHECK(!has(pSettings, kFps) && !has(pSettings, kXTS) && !has(pSettings, kAutoCont) && !has(pSettings, kLat));
    }
    CHECK(has(pSCpu, kW3) && has(pSCpu, kXIK) && !has(pSCpu, kLat) && !has(pSCpu, kEpPre));
    CHECK(has(pSettings, kEpPre) && !has(pSGpu, kGpu) && /* kGpu is hidden while gpuopt is Off (stub) */ !has(pSGpu, kEpPre) && !has(pSGpu, kEp9) && has(pSGpu, kXVSMA) && has(pSGpu, kEp0));
    CHECK(has(pSGame, kLat) && has(pSGame, kFrameWarp) && has(pSGame, kVrr) && !has(pSGame, kW3));
    {  // v1.9.20: FrameWarp live toggle on Settings > Game, OFF by default, auto-supports FSR FG
        CHECK(fwarp::Mode() == 0 && FindItem("FrameWarp") == kFrameWarp);
        Change(kFrameWarp, 0);
        int v = -1;
        CHECK(fwarp::Mode() == 1 && RemoteValue(kFrameWarp, v) && v == 1);
        const int fw = cfgIndex("FrameWarp");
        CHECK(fw >= 0 && kConfigSettings[fw].legacy == kFrameWarp && g_configValues.values[(size_t)fw].text == "1");
        Change(kFrameWarp, 0);
        CHECK(fwarp::Mode() == 0 && g_configValues.values[(size_t)fw].text == "0");
    }
    {  // GH #159: HitStopFix live row right after VRR on Settings > Game; writes vrr_hsOn; remote + catalog paths agree
        volatile uint32_t vrrOn = 1, hsOn = 0;
        auto* savedVrr = g_host.vrrEnable; auto* savedHs = g_host.hitStopOn;
        CHECK(!Available(kHitStop) || savedHs);
        g_host.vrrEnable = &vrrOn; g_host.hitStopOn = &hsOn;
        g_pages.page = pSGame;
        const int n = PageRows(rows, false);
        int at = -1;
        for (int i = 0; i + 1 < n; ++i) if (rows[i] == kVrr) at = rows[i + 1] == kHitStop ? i : -2;
        CHECK(at >= 0 && Available(kHitStop) && !LiveBool(kHitStop) && FindItem("HitStopFix") == kHitStop);
        Change(kHitStop, 0);
        int v = -1;
        CHECK(hsOn == 1 && LiveBool(kHitStop) && RemoteValue(kHitStop, v) && v == 1);
        const int hs = cfgIndex("HitStopFix");
        CHECK(hs >= 0 && kConfigSettings[hs].legacy == kHitStop && g_configValues.values[(size_t)hs].text == "1");
        g_configValues.values[(size_t)hs].text = "0"; ApplyConfigValue(hs);
        CHECK(hsOn == 0 && !LiveBool(kHitStop));
        g_host.vrrEnable = savedVrr; g_host.hitStopOn = savedHs;
    }
    {  // #121260: Held attack fix (General.HoldKeyGap) is reachable in layout 0 on Settings > Game only
        int hkg = -1;
        for (int i = 0; i < kConfigN; ++i) if (!strcmp(kConfigSettings[i].section, "General") && !strcmp(kConfigSettings[i].key, "HoldKeyGap")) hkg = i;
        CHECK(hkg >= 0 && has(pSGame, kSettingRow + hkg) && !has(pSCpu, kSettingRow + hkg) && !has(pSGpu, kSettingRow + hkg));
    }
    {  // #177741: Boss Ki fix + Full 120 fps are Game toggles; Boss Ki drain and Hold Ki break sit on that same page
        int ai = -1, fr = -1;
        for (int i = 0; i < kConfigN; ++i) {
            if (!strcmp(kConfigSettings[i].section, "General") && !strcmp(kConfigSettings[i].key, "AiStepReal")) ai = i;
            if (!strcmp(kConfigSettings[i].section, "General") && !strcmp(kConfigSettings[i].key, "FullRate120")) fr = i;
        }
        CHECK(ai >= 0 && fr >= 0 && !strcmp(kConfigSettings[ai].label, "Boss Ki + enemy attack fix (120 fps cap)") && !strcmp(kConfigSettings[fr].label, "Full 120 fps"));
        CHECK(has(pSGame, kSettingRow + ai) && !has(pSCpu, kSettingRow + ai) && !has(pSGpu, kSettingRow + ai) && !has(pFrameGen, kSettingRow + ai));
        CHECK(has(pSGame, kSettingRow + fr) && !has(pSCpu, kSettingRow + fr) && !has(pSGpu, kSettingRow + fr) && !has(pFrameGen, kSettingRow + fr));
        int ap = -1;  // #196781: AiApproachReal A/B row sits with AiStepReal on Settings > Game, default 1
        for (int i = 0; i < kConfigN; ++i)
            if (!strcmp(kConfigSettings[i].section, "General") && !strcmp(kConfigSettings[i].key, "AiApproachReal")) ap = i;
        CHECK(ap == ai + 1 && !strcmp(kConfigSettings[ap].label, "Enemy approach-speed fix (120 cap)") && !strcmp(kConfigSettings[ap].initial, "1"));
        CHECK(has(pSGame, kSettingRow + ap) && !has(pSCpu, kSettingRow + ap) && !has(pSGpu, kSettingRow + ap) && !has(pFrameGen, kSettingRow + ap));
        CHECK(has(pSGame, kBossKiDrainRow) && has(pSGame, kHoldKiBreakRow) && has(pSGame, kPlayerLogRow));
        CHECK(!has(pSCpu, kBossKiDrainRow) && !has(pSGpu, kBossKiDrainRow) && !has(pFrameGen, kBossKiDrainRow));
        CHECK(!has(pSCpu, kHoldKiBreakRow) && !has(pSGpu, kHoldKiBreakRow) && !has(pOvFrameMeter, kBossKiDrainRow));
        g_pstGet = HarnessPstGet; g_pstSet = HarnessPstSet;
        g_psv[3] = 0; Change(kBossKiDrainRow, 1); CHECK(g_psv[3] == 5);
        Change(kBossKiDrainRow, 1); CHECK(g_psv[3] == 10);
        Change(kBossKiDrainRow, -1); CHECK(g_psv[3] == 5);
        Change(kBossKiDrainRow, 0); CHECK(g_psv[3] == 5);
        g_psv[11] = 0; Change(kHoldKiBreakRow, 0); CHECK(g_psv[11] == 1);
        Change(kHoldKiBreakRow, -1); CHECK(g_psv[11] == 0);
        CHECK(DefaultPsWhat(kBossKiDrainRow) == 3 && DefaultPsWhat(kHoldKiBreakRow) == 11);
    }
    CHECK(has(pFrameGen, kF1) && !has(pFrameGen, kFps));
    // navigation: Move wraps through the top rows; Mod menu row returns to the root; Report row writes a snapshot via crashreport
    g_pages.Reset();
    Change(kPageRow + pSettings, 0);
    CHECK(g_pages.page == pSettings && g_sel == kEpPre);
    {   // regression #157059 (9ea897ab, #155320 / #155516): restart note FIRST, yellow; the long value starts left of the value column so
        // the whole "Restart needed: <preset>" stays visible on the fixed 58-column panel; no restart -> just the preset name.
        auto drawnValue = [&](const char* want, float& x) {
            osd::drawnTexts.clear(); osd::drawnTextX.clear(); osd::drawnTextY.clear(); osd::drawnTextColor.clear(); osd::drawnTextScale.clear(); osd::drawnRects.clear();
            DrawImpl(1920u, 1080u);
            for (size_t i = 0; i < osd::drawnTexts.size(); ++i) if (osd::drawnTexts[i] == want) { x = osd::drawnTextX[i]; return true; }
            for (auto& d : osd::drawnTexts) if (d.find("Handheld") != std::string::npos) printf("  PRESET[%s]\n", d.c_str());
            return false;
        };
        extraperf::g_testAny = true; extraperf::g_testPresetName = "Handheld max fps"; extraperf::g_testRestart = false;
        char vb[96]; uint32_t vc = 0; Value(kEpPre, vb, sizeof vb, vc);
        CHECK(!strcmp(vb, "Handheld max fps") && vc != cYellow);
        float xPlain = -1, xRestart = -1;
        CHECK(drawnValue("Handheld max fps", xPlain));
        extraperf::g_testRestart = true; vc = 0; Value(kEpPre, vb, sizeof vb, vc);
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
    }
    Move(-1);
    CHECK(g_sel == kReportRow);
    Move(-1);
    CHECK(g_sel == kCloseTopRow);
    Move(-1);
    CHECK(g_sel == kModMenuRow);
    Move(-1);
    CHECK(g_sel == kBackRow);
    Move(1);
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
        CHECK(reportsend::g_sends == 1 && reportsend::g_lastText == "hi\nx" && reportsend::g_lastVia == "keyboard");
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
        CHECK(reportsend::g_sends == 2 && reportsend::g_lastText == "qw W" && reportsend::g_lastVia == "pad");
        rbox::Handle(N_BACK, N_BACK, 0, Now());   // B on a row: cancel
        CHECK(!rbox::g_on);
        // empty text: Send refuses with a hint, nothing sent
        Change(kReportRow, 0);
        rbox::g_focus = rbox::fSend;
        rbox::Handle(N_OK, N_OK, 0, Now());
        CHECK(reportsend::g_sends == 2 && strstr(rbox::g_hint, "Type what"));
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
    CHECK(crashreport::g_snapshots == 1 && crashreport::g_urlOpens == 1 && crashreport::g_folderOpens == 1
        && strstr(crashreport::g_folderPath, "stub-report.txt") && g_pages.page == pSettings
        && strstr(g_reportNote, "stub-report.txt") && strstr(g_reportNote, "example.invalid"));
    updatecheck::wine = true;
    if (reportWebsite()) return 1;
    CHECK(crashreport::g_snapshots == 2 && crashreport::g_urlOpens == 2 && crashreport::g_folderOpens == 1
        && strstr(g_reportNote, "stub-report.txt") && strstr(g_reportNote, "Wine"));
    updatecheck::wine = false;
    Change(kModMenuRow, 0);  // #38077: Mod menu = the top-level page
    CHECK(g_pages.page == pRoot && g_sel == kPageRow + pDisplay);
    Change(kPageRow + pSettings, 0);
    Change(kCloseTopRow, 0);  // #38077: Close closes the menu
    CHECK(!g_open);
    Open("harness");
    Close("harness");
    Open("harness");
    CHECK(g_sel == kPageRow + pDisplay);
    Close("harness");
    Open("harness");
    g_rematchSession = 7;
    int bossN = PageRows(rows, true);
    CHECK(bossN == 16 && rows[3] == kShareDataRow && rows[4] == kRematchRow && rows[5] == kPracticeRow && rows[6] == kPlayerRow && rows[7] == kPageRow + pDisplay &&
          rows[8] == kPageRow + pCamera && rows[9] == kPageRow + pSettings && rows[10] == kSaveFilesRow && rows[11] == kUpdatePageRow && rows[12] == kModsTabRow && rows[13] == kPatchNotesRow && rows[14] == kReverseModsRow && rows[15] == kClose);
    g_rematchSession = 0;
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
    CHECK(g_sel == kClose && !allHasSwitcher);  // grouped All hides the two-page switcher
    Move(1);
    CHECK(g_sel == kModMenuRow);  // wraps from the last row to the new top
    Move(1);
    Move(1);
    Move(1);
    CHECK(g_sel == kFps);
    MovePage(1);
    CHECK(g_sel == rows[13]);  // #38437: Mod menu + Close + Report sit above the 10 steps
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
    CHECK(FindItem("R1") == kR1 && FindItem("FPS") == kFps && FindItem("AutoContinueLoad") == kAutoCont);
    // #37433: status readouts and timing diagnostics are not performance fixes: they live on Gameplay / Overlays, not Settings
    CHECK(SettingsPage(kFgState) == pDisplay && SettingsPage(kUpscaler) == pDisplay);
    CHECK(SettingsPage(kXTS) == pDisplay && SettingsPage(kXWS) == pDisplay);
    CHECK(SettingsPage(kFg) == pFrameGen && SettingsPage(kLat) == pSafe && SettingsPage(kXIK) == pCpu);
    CHECK(OverlayRow(kFgState) && OverlayRow(kUpscaler) && OverlayRow(kXTS) && OverlayRow(kXWS) && OverlayRow(kAutoCont));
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
    // All catalog keys are reachable exactly once through their section pages.
    int seen[kConfigN] = {};
    for (int i = 0; i < kConfigN; ++i) g_configValues.values[(size_t)i] = {kConfigSettings[i].initial, false};
    for (int group = 0; group < kConfigGroupN; ++group) {
        g_pages.page = pCfgFirst + group;
        n = PageRows(rows, true);
        CHECK(n > 2 && rows[n - 3] == kSave && rows[n - 2] == kResetPageRow && rows[n - 1] == kBackRow);
        for (int i = 0; i < n; ++i)
            if (rows[i] >= kSettingRow) ++seen[rows[i] - kSettingRow];
    }
    for (int i = 0; i < kConfigN; ++i) {
        CHECK(seen[i] == 1);
        const auto& d = kConfigSettings[i];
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
    int enabled = -1, brightness = -1, fps = -1;
    for (int i = 0; i < kConfigN; ++i) {
        const auto& d = kConfigSettings[i];
        if (!strcmp(d.section, "General") && !strcmp(d.key, "Enabled")) enabled = i;
        if (!strcmp(d.section, "Overlay") && !strcmp(d.key, "Brightness")) brightness = i;
        if (d.legacy == kFps) fps = i;
    }
    CHECK(enabled >= 0 && brightness >= 0 && fps >= 0);
    const int menuEnabled = g_cfg.enabled;
    ChangeConfig(enabled, 0);
    CHECK(g_configValues.values[(size_t)enabled].changed && g_cfg.enabled == menuEnabled);
    ChangeConfig(brightness, 1);
    CHECK(std::fabs(osd::Overlay().brightness - 1.1f) < 0.0001f);
    ChangeConfig(fps, 0);
    CHECK(g_configValues.values[(size_t)fps].changed);
    Change(kFps, 0);
    CHECK(!g_configValues.values[(size_t)fps].changed);  // last explicit live edit wins at Save
    int writes = 0;
    g_configValues.Save(kConfigSettings, [&](const wchar_t*, const wchar_t*, const std::wstring&) { ++writes; });
    CHECK(writes == 2);  // only explicitly edited, controller-supported rows
    // Actual host page routing: worker acknowledgement, Back priority, close
    // retry, and no fallthrough into a performance setting or native command.
    namespace hf = host_fixture;
    hf::view.size=sizeof(hf::view); hf::view.version=rmb::kVersion;
    hf::view.session=7; hf::view.generation=1; hf::view.flags=rmb::HostedReady;
    hf::view.workerTickMs=Now();
    g_rematchApi={sizeof(rmb::Api),rmb::kVersion,rmb::kRequiredCapabilities,0,hf::Attach,hf::Detach,hf::Post,hf::Copy,hf::Covered};
    g_rematchSession=7;
    const uint64_t beforeCopy=Now();while(Now()<=beforeCopy)Sleep(1);
    hf::view.workerTickMs=Now();
    CHECK(RefreshRematchHost(beforeCopy)); // worker legitimately published after caller sampled time
    hf::view.workerTickMs=Now()+60000;CHECK(!RefreshRematchHost(Now()));
    hf::view.workerTickMs=Now()-1500;CHECK(!RefreshRematchHost(Now()));
    hf::view.workerTickMs=Now();CHECK(RefreshRematchHost(Now()));

    Open("host fixture");
    n=PageRows(rows,true); bool found=false; for(int i=0;i<n;++i) found |= rows[i]==kRematchRow;
    // #13223 first page: Settings / Boss Rematch / Practice / Close (no Save row)
    CHECK(g_pages.page==pRoot && n==14 && rows[3]==kShareDataRow && rows[4]==kPageRow+pSettings && rows[5]==kRematchRow && rows[6]==kPracticeRow && rows[7]==kPlayerRow && rows[8]==kSaveFilesRow && rows[9]==kUpdatePageRow && rows[10]==kModsTabRow && rows[11]==kPatchNotesRow && rows[12]==kReverseModsRow && rows[13]==kClose);
    CHECK(found);
    Change(kRematchRow,0);
    CHECK(g_rematchPage && g_rematchAwait && hf::posted==rmb::OpenRematch);  // #13223: opens the Boss Rematch page directly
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
    {   // held D-pad Down on the hosted Boss Match page repeats the Down action (it used to post one per press)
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
            g_rematchView.coverPhase=phase;osd::drawnRects.clear();osd::drawnTexts.clear();
            CHECK(DrawImpl(width,height)>0 && g_coverDrawnToken==42);
            CHECK(osd::drawnRects.size()==2 && osd::drawnTexts.size()==3);
            for(const auto& r:osd::drawnRects)CHECK(r.x>=0&&r.y>=0&&r.w>0&&r.h>0&&r.x+r.w<=width&&r.y+r.h<=height);
            CHECK(osd::drawnTexts[0]=="Loading boss match");
            CHECK(osd::drawnTexts[1]==(phase==1?"Preparing...":phase==2?"Starting boss match...":"Entering boss arena..."));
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
    OnPresentImpl();CHECK(!g_coverToken && !g_open); // same stale active token cannot resurrect
    hf::view.coverToken=43;hf::view.workerTickMs=Now();OnPresentImpl();CHECK(g_coverToken==43);
    g_coverPresented=Now()-2000;OnPresentImpl();CHECK(!g_coverToken && !g_open); // stale rendered cover cannot persist over live input
    hf::view.coverToken=44;hf::view.coverDeadline=Now()+180000;hf::view.workerTickMs=Now()-1501;
    OnPresentImpl();CHECK(!g_coverToken && !g_open && !menu::CoverTipAllowed()); // long budget never relaxes stale worker
    g_rematchSession=0;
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
            osd::drawnRects.clear();osd::drawnTexts.clear();osd::drawnTextX.clear();osd::drawnTextScale.clear();
            const float sc=DrawRematchHost(width,height); CHECK(sc>0 && !osd::drawnRects.empty());
            // #38505: the panel body is drawn as rounded rows top to bottom; its bounds = the union of that first run of rects
            auto panel=osd::drawnRects[0];
            for(size_t k=1;k<osd::drawnRects.size()&&osd::drawnRects[k].y>osd::drawnRects[k-1].y;++k){
                const auto& q=osd::drawnRects[k]; const float r=std::max(panel.x+panel.w,q.x+q.w),b=std::max(panel.y+panel.h,q.y+q.h);
                panel.x=std::min(panel.x,q.x); panel.w=r-panel.x; panel.h=b-panel.y;
            }
            const float cw=osd::kGlyphW*sc;
            CHECK(panel.w/cw>=58.f && panel.x>=(float)width*0.5f && panel.h<=0.70f*(float)height);
            for(const auto& r:osd::drawnRects)CHECK(r.x>=panel.x-1&&r.y>=panel.y-1&&r.x+r.w<=panel.x+panel.w+1&&r.y+r.h<=panel.y+panel.h+1);
            bool sawPill=false,sawWrap=false,sawHeader=false,sawRepeat=false,sawOn=false,sawOff=false,sawMoveLeft=false,sawType=false;
            for(size_t i=0;i<osd::drawnTexts.size();++i){
                if(!(osd::drawnTextX[i]>=panel.x && osd::drawnTextX[i]+(float)osd::drawnTexts[i].size()*cw<=panel.x+panel.w+0.5f))printf("W%u x=%.1f px=%.1f pw=%.1f cw=%.1f [%s]\n",width,osd::drawnTextX[i],panel.x,panel.w,cw,osd::drawnTexts[i].c_str());
                CHECK(osd::drawnTextX[i]>=panel.x && osd::drawnTextX[i]+(float)osd::drawnTexts[i].size()*cw<=panel.x+panel.w+0.5f);
                CHECK(osd::drawnTexts[i].find("Left / Right")==std::string::npos && osd::drawnTexts[i].find("A: open")==std::string::npos);
                sawPill|=osd::drawnTexts[i]=="ON"||osd::drawnTexts[i]=="RPT"; sawRepeat|=osd::drawnTexts[i]=="REPEAT"; sawWrap|=osd::drawnTexts[i].find("Kyushu)")!=std::string::npos;
                sawHeader|=osd::drawnTexts[i]=="Options"; CHECK(osd::drawnTexts[i].find("--")==std::string::npos);
                sawOn|=osd::drawnTexts[i]=="[ON]"; sawOff|=osd::drawnTexts[i]=="[OFF]"; sawType|=osd::drawnTexts[i]=="Attack";
                sawMoveLeft|=osd::drawnTexts[i]=="1 : Anim 1.0s  1Hit3  0x4E4E"; CHECK(osd::drawnTexts[i].find('\t')==std::string::npos && osd::drawnTexts[i]!="ON");
            }
            if(!sawPill||!sawWrap){printf("pill %d wrap %d\n",sawPill,sawWrap);for(auto&t:osd::drawnTexts)printf("  [%s]\n",t.c_str());}
            CHECK(sawPill && sawWrap && sawHeader && sawRepeat);
            if(!sawOn||!sawOff||!sawMoveLeft||!sawType){printf("on %d off %d left %d type %d\n",sawOn,sawOff,sawMoveLeft,sawType);for(auto&t:osd::drawnTexts)printf("  [%s]\n",t.c_str());}
            CHECK(sawOn && sawOff && sawMoveLeft && sawType);  // human #44361: ON / OFF as [ON] / [OFF] text markers, the move row split in two columns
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
    g_rematchSession=0;g_rematchPage=false;g_rematchAwait=false;g_cfg.holdMask=0;g_dirty=false;
    g_disabled=0;g_pressed=0;g_toggleReq=0;
    for(auto& closePad:g_pad)closePad={};for(int i=0;i<4;++i){g_padHeld[i]=0;g_padHeldAt[i]=0;}g_keyHeld=0;g_keyHeldAt=0;
    CHECK(PadNav(XINPUT_GAMEPAD_Y)==N_CLOSE);
    Open("Y root");g_pressed=N_CLOSE;OnPresentImpl();CHECK(!g_open);
    Open("Y nested");EnterPage(pCamera);g_pressed=N_CLOSE;OnPresentImpl();CHECK(!g_open);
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
    if (int rc = V3NoticeChecks()) return rc;
    char previewBase[1024]{};
    if(GetEnvironmentVariableA("N3_Y_CLOSE_PREVIEW",previewBase,sizeof previewBase)){
      for(int previewStyle=0;previewStyle<2;++previewStyle){
        g_open=true;g_rematchPage=false;g_cfg.layout=0;g_pages.Reset();g_sel=kPageRow+pDisplay;menu_style::g_btnStyle=previewStyle;
        if(GetEnvironmentVariableA("N3_SAVE_PREVIEW",nullptr,0)){
          savefiles::testAllowed=true;savefiles::testPending=previewStyle==1;
          EnterPage(pSaveFiles);g_sel=previewStyle==1?kSaveCancelRow:kSaveNamedFirst+1;
          if(GetEnvironmentVariableA("N3_SAVE_ACTIONS_PREVIEW",nullptr,0)){
            savefiles::testPending=false;g_saveName="Yoritomo Practice";EnterPage(pSaveActions);savefiles::testLive=true;g_sel=kSaveLiveRow;
          }
        }
        osd::drawnRects.clear();osd::drawnTexts.clear();osd::drawnTextX.clear();osd::drawnTextY.clear();osd::drawnTextScale.clear();osd::drawnTextColor.clear();
        DrawImpl(1920,1080);char path[1100];snprintf(path,sizeof path,"%s-%d.tsv",previewBase,previewStyle);
        FILE* f=nullptr;fopen_s(&f,path,"w");CHECK(f);
        for(auto& r:osd::drawnRects)fprintf(f,"R\t%f\t%f\t%f\t%f\t%u\n",r.x,r.y,r.w,r.h,r.color);
        for(size_t i=0;i<osd::drawnTexts.size();++i)fprintf(f,"T\t%f\t%f\t%f\t%u\t%s\n",osd::drawnTextX[i],osd::drawnTextY[i],osd::drawnTextScale[i],osd::drawnTextColor[i],osd::drawnTexts[i].c_str());
        fclose(f);
      }
    }
    puts("ALL PASSED: real settings pages, legacy order, back priority, paging, keys and pad isolation");
    return 0;
}
