// osd_recorder.cpp - Engine Fix's real clients of the Present tool (mod/overlay/osd.cpp with menu_overlay.cpp, ef_status.cpp and ef_present.cpp, unchanged) on the real tool
// (tool_tu.c) in the fake game of mod/tools/present/tests/present_world.h: writes down what D3D12, DXGI and every other module see, in
// order. run.py compares it with mod/tools/present/tests/osd_sequence.txt.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <d3d12.h>
#include <dxgi1_4.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <mutex>
#include <string>
#include <vector>
#include "../../mod/n3engine/src/core_api.h"
#include "../../mod/shared/abi/present_abi.h"
#include "../../mod/shared/abi/efstatus_abi.h"
#include "../../mod/shared/abi/overlay_abi.h"
#include "../../mod/tools/present/tests/present_script.h"

// the real Present tool (tool_tu.c), reached the way every module reaches it: Core.dll -> svc_get
extern "C" const N3PresentApi* ToolApi(void);
extern "C" {
void ToolInit(uintptr_t exeLo, uintptr_t exeHi, void* present);  // present_drive.h
void ToolInstall(int known);
void ToolTicks(uint32_t n);
void ToolChain(void* sc);
void ToolForeign(void);
void ToolDelivers(uint32_t stages);
// what the tool's TU calls instead of Windows
BOOL ToolQpc(LARGE_INTEGER* t) { return FkQpc(t); }
BOOL ToolQpf(LARGE_INTEGER* t) { return FkQpf(t); }
DWORD ToolTick(void) { return FkTick(); }
void ToolSleep(DWORD ms) { FkSleep(ms); }
HMODULE ToolModule(const wchar_t* n) { return FkModule(n); }
HMODULE ToolLoad(const wchar_t* n) { return FkLoad(n); }
FARPROC ToolProc(HMODULE m, const char* n) { return FkProc(m, n); }
}
static int g_toolVersion = 3;  // 0 = the tool is missing
static N3OverlayApi g_menuTool;  // the Menu tool's "overlay" service, for Engine Fix's status only
static const void* FkSvcGet(const char* n, uint32_t v, uint32_t* size) {
    if (!strcmp(n, N3_OVERLAY_SVC) && g_menuTool.hdr.version >= v) {
        if (size) *size = sizeof g_menuTool;
        return &g_menuTool;
    }
    if (strcmp(n, N3_PRESENT_SVC) || (int)v > g_toolVersion) return nullptr;
    if (size) *size = sizeof(N3PresentApi);
    return ToolApi();
}
static void* FkCoreModule(const wchar_t*) { return nullptr; }
static Nioh3CoreApi g_core;
static const Nioh3CoreApi* FkGetApi(uint32_t) { return &g_core; }
static HMODULE EfModule(const wchar_t* n) { return n && !_wcsicmp(n, L"Core.dll") ? (HMODULE)&g_core : FkModule(n); }
static FARPROC EfProc(HMODULE m, const char* n) { return m == (HMODULE)&g_core ? (FARPROC)(void*)FkGetApi : FkProc(m, n); }
// nothing starts; the handle is only closed
static std::vector<std::pair<LPTHREAD_START_ROUTINE, void*>> g_threads;
static HANDLE FkThread(void*, size_t, LPTHREAD_START_ROUTINE fn, void* arg, DWORD, void*) {
    g_threads.push_back({fn, arg});
    return CreateEventW(nullptr, TRUE, FALSE, nullptr);
}

#define QueryPerformanceCounter FkQpc
#define QueryPerformanceFrequency FkQpf
#define GetTickCount FkTick
#define GetTickCount64 FkTick64
#define Sleep FkSleep
#define GetModuleHandleW EfModule
#define GetProcAddress EfProc
#define CreateThread FkThread
#include "../../mod/overlay/osd.cpp"
#include "../../mod/Nioh3EngineFix/src/ef_status.cpp"
#include "../../mod/tools/menu/menu_overlay.cpp"
#include "../../mod/Nioh3EngineFix/src/ef_present.cpp"
#include "../../mod/Nioh3EngineFix/src/max_latency.cpp"
#undef GetModuleHandleW
#undef GetProcAddress
#undef CreateThread
#undef Sleep

// ---- the modules osd.cpp calls ----
extern "C" {
float vrr_scale = 1.0f;
uint32_t vrr_fpsOut, vrr_tier, vrr_floorOn, vrr_floorEnters, vrr_ovrFrames, vrr_ovrVal, vrr_teFrames, vrr_clampFrames, vrr_teArm, vrr_capCur;
uint64_t vrr_clampLostNs;
void GovTraceTick() {}
}
template <class T> static Obj* O(T* p) { return reinterpret_cast<Obj*>(p); }
static Obj* const* L(ID3D12CommandList* const* l) { return reinterpret_cast<Obj* const*>(l); }
namespace fgstamp {
volatile long g_on = 1;
bool Before(ID3D12CommandQueue* q, UINT& n, ID3D12CommandList* const*& lists, void*, Call& c) {
    const UINT m = EfStampBefore(O(q), n, L(lists), reinterpret_cast<Obj**>(c.arr));
    if (!m) return false;
    c.q = q;
    n = m;
    lists = c.arr;
    return true;
}
void After(Call& c) { EfStampAfter(O(c.q)); }
void OnFrame() { Say("ef frame: fgstamp"); }
}
namespace tilestats {
bool WantsHooks() { return false; }
void Stop() {}
bool InstallOnQueueVtable(void**, bool) { return false; }
void OnEcl(ID3D12CommandQueue* q, unsigned n, bool game) { EfTiles(O(q), n, game); }
void OnFrame() {}
}
namespace cbvupload {
bool WantsSubmits() { return true; }
bool OnSubmit(ID3D12CommandQueue* q, unsigned n, ID3D12CommandList* const* l, EclFn next) { return EfCbv(O(q), n, L(l), (EclFnW)next) != 0; }
void StopSubmits() { Say("ef cbvupload stopped"); }
}
namespace upmirror {
bool WantsPresentHook() { return true; }
bool Wanted() { return true; }
void Stop() { Say("ef upmirror stopped"); }
bool OnEcl(ID3D12CommandQueue* q, unsigned n, ID3D12CommandList* const* l, EclFn orig) { return EfMirror(O(q), n, L(l), (EclFnW)orig) != 0; }
}
namespace scenemirror {
bool Wanted() { return true; }
void Stop() { Say("ef scenemirror stopped"); }
void OnEcl(ID3D12CommandQueue* q) { EfScene(O(q)); }
}
namespace gpuopt {
State GetState() { return static_cast<State>(1); }
bool InstallNow() { Say("ef gpuopt install at %lld ms", (long long)SleptMs()); return true; }
void OnFrame() { Say("ef frame: gpuopt"); }
void ObserveVrsDevice(ID3D12Device*) { Say("ef new device"); }
}
namespace psotool { bool InstallNow() { Say("ef pso install"); return true; } }
namespace gimerge { void OnFrame() { Say("ef frame: gimerge"); } }
namespace dsubcount { void OnFrame() {} }
namespace samelook { void OnPresent() { Say("ef frame: samelook"); } }
namespace reports {
void SetStateF(const char*, const char*, ...) {}
size_t GpuRemovedText(char* b, size_t n) { if (n) b[0] = 0; return 0; }
}
namespace fwarp {
void Init(void (*)(const char*, ...), const Cfg&, uintptr_t) {}
bool On() { return g_ef.warp != 0; }
void SetMode(int) {}
bool NeedsProxyTick() { return g_ef.warp != 0; }
bool Apply(ID3D12Device*, ID3D12CommandQueue* q, IDXGISwapChain3* sc, int64_t) { EfWarpApply(O(q), O(sc)); return true; }
void OnBottomPresent() { EfWarpBottom(); }
void OnProxyPresent(ID3D12Device*, ID3D12CommandQueue* q, int64_t) { EfWarpProxy(O(q)); }
void Reset() { Say("ef framewarp reset"); }
}
namespace menu {
static bool g_on = true;
bool Enabled() { return g_on; }
bool IsOpen() { return false; }
bool OverlaysHidden(const void*) { return false; }
bool LayerHidden(int) { return false; }
const char* OpenHint() { return ""; }
float Draw(unsigned, unsigned) { osd::DrawRect(0, 0, 10, 10, ~0u); Say("overlay draw"); return 1.0f; }
int GamePauseReason() { return 0; }
void OnPresent() { Say("menu tick"); }
void Disable(const char*) { Say("menu off: no hook"); }
void InstallInputHooks() { Say("menu input hooks"); }
cover_present::Identity CoverDrawn(uint64_t sc, uint64_t gen) { Say("menu cover drawn on %s", ((Obj*)sc)->name); return {1, 1, sc, gen}; }
void CoverPresented(const cover_present::Ticket& t, uint64_t gen, int32_t hr) {
    if (t.submitted) Say("menu cover presented %08X same%d", (unsigned)hr, gen == t.id.contextGeneration);
}
}

// ---- the Present tool's other users: Diagnostics' observer and Frame Pacing's filter ----
static void DiagEvent(void*, int32_t ev, int64_t a, int64_t b) { ModEvent(ev, a, b); }
static int32_t PaceFilter(void*, void*, uint32_t* s, uint32_t* f, const void*, int32_t role) { return ModFilter(s, f, role); }
static void PaceRefused(void*, void*, int32_t) { Say("filter refused"); }

// ---- the harness ----
static void SetChain(Obj* sc) { ToolChain(sc); }

static int g_bad;
#define CHECK(c) do { if (!(c)) { ++g_bad; printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); } } while (0)

static void ToolLog(const char* f, ...) {
    if (!getenv("OSD_LOG")) return;
    va_list a;
    va_start(a, f);
    vfprintf(stderr, f, a);
    fputc('\n', stderr);
    va_end(a);
}
// The notice box through the table the overlay service calls: one at a time, the caller's text is copied, shown for its time, then done.
static void Notice() {
    menuoverlay::Bind();
    char a[] = "first", b[] = "second";
    const char* two[] = {a, b};
    CHECK(menu::g_overlay->notice_show(nullptr, 2, 25.0f) == 0 && menu::g_overlay->notice_show(two, 0, 25.0f) == 0 && menu::g_overlay->notice_done() == 0);
    CHECK(menu::g_overlay->notice_show(two, 2, 25.0f) == 1);
    memset(a, 'x', 5);
    two[1] = nullptr;
    CHECK(osd::g_noticeText[0] == "first" && osd::g_noticeText[1] == "second" && osd::g_noticeLines == 2 && osd::g_noticeSecs == 25.0f);
    CHECK(menu::g_overlay->notice_show(two, 1, 25.0f) == 0 && menu::g_overlay->notice_done() == 0 && osd::g_noticeText[0] == "first");  // one waits
    osd::g_noticeState = 3;  // what fade.h sets after its time, or when the menu was opened over it
    CHECK(menu::g_overlay->notice_done() == 1);
    const char* six[] = {"1", nullptr, "3", "4", "5", "6"};
    CHECK(menu::g_overlay->notice_show(six, 6, 999.0f) == 1 && menu::g_overlay->notice_done() == 0);  // a finished one does not block the next
    CHECK(osd::g_noticeLines == 4 && osd::g_noticeText[1].empty() && osd::g_noticeText[3] == "4" && osd::g_noticeSecs == 120.0f);
    osd::g_noticeState = 0;
}
// The Present tool is missing or too old: what waits for its hooks stops, and the player is told.
static int Missing() {
    efpresent::StartInfo pi;
    menuoverlay::StartInfo si;
    si.core = &g_core;
    pi.log = si.log = ToolLog;
    auto start = [&](int version, bool wanted) {
        g_toolVersion = version;
        g_threads.clear();
        g_len = 0;
        menu::g_on = wanted;
        osd::g_cfg.popup = osd::g_cfg.fpsCounter = wanted;
        efpresent::Start(pi);
        menuoverlay::Start(si);
        const std::string said(g_txt, g_len);
        CHECK(said.find("menu off: no hook") != std::string::npos);
        CHECK(said.find("ef upmirror stopped") != std::string::npos && said.find("ef scenemirror stopped") != std::string::npos &&
              said.find("ef cbvupload stopped") != std::string::npos);
        CHECK(!osd::LayerLive() && osd::FadeAlpha() == -1);  // the meters use their own windows
        CHECK(efpresent::Frames() == 0 && efpresent::LastPresent() == 0);
        return g_threads.size() == 1 && g_threads[0].first == osd::MissingToolThread ? std::wstring((const wchar_t*)g_threads[0].second)
                                                                                    : std::wstring(g_threads.size(), L'?');
    };
    ToolDelivers(0);  // 3: one that hooks nothing itself
    for (const int v : {0, 2, 3}) {
        const std::wstring t = start(v, true);
        CHECK(t.find(L"Mods\\Tools\\Present\\Nioh3Present.dll") != t.npos && t.find(L"Nioh3-Setup.exe") != t.npos);
        CHECK((t.find(L"older version") != t.npos) == (v != 0) && (t.find(L"missing") != t.npos) == (v == 0));
        CHECK(start(v, false).empty());  // menu, counter and popup are off: nothing the player misses
    }
    Notice();
    printf("osd_recorder: without the Present tool: %d wrong\n", g_bad);
    return g_bad != 0;
}
int main(int argc, char** argv) {
    WorldInit();
    ThreadsStart();
    g_core.size = sizeof g_core;
    g_core.version = NIOH3_CORE_API_VERSION;
    g_core.module = FkCoreModule;
    g_core.svc_get = FkSvcGet;
    g_menuTool.hdr = N3_SVC_HDR(N3OverlayApi, N3_OVERLAY_VERSION);
    g_menuTool.ef_status = osd::SetEfStatus;
    if (argc > 1 && !strcmp(argv[1], "--missing")) return Missing();
    ToolApi()->observer_add(100, DiagEvent, nullptr, nullptr, 1, "Diagnostics");
    ToolApi()->filter_add(0, PaceFilter, PaceRefused, nullptr, nullptr, "FramePacing");
    uintptr_t lo = 0, hi = 0;
    GameRange(&lo, &hi);
    ToolInit(lo, hi, (void*)W_Present);
    efpresent::StartInfo pi;
    pi.log = ToolLog;
    pi.onRates = &EfRates;
    efpresent::Start(pi);
    menuoverlay::StartInfo si;
    si.core = &g_core;
    si.log = ToolLog;
    efstatus::Info es;
    es.core = &g_core;
    es.log = ToolLog;
    es.version = "9.9";
    es.applied = 11;
    es.skipped = 2;
    es.skippedNames = "W2c L1 ";
    es.vrr = true;
    efstatus::SetGameNote("before");
    efstatus::Publish(es);
    menuoverlay::Start(si);
    CHECK(osd::EfStatus() && !strcmp(osd::EfStatus()->mod_version, "9.9") && !strcmp(osd::EfStatus()->skipped_names, "W2c L1"));
    CHECK(osd::EfStatus() && osd::EfStatus()->applied == 11 && osd::EfStatus()->skipped == 2 && osd::EfStatus()->vrr == 1);
    char note[8] = "x";
    CHECK(osd::EfStatus() && osd::EfStatus()->game_note(note, sizeof note) == 1 && !strcmp(note, "before"));
    efstatus::SetGameNote("longer than that");
    CHECK(osd::EfStatus() && osd::EfStatus()->game_note(note, sizeof note) == 1 && !strcmp(note, "longer "));
    efstatus::SetGameNote(nullptr);
    CHECK(osd::EfStatus() && osd::EfStatus()->game_note(note, sizeof note) == 0 && !note[0]);
    osd::g_cfg.popup = 0;
    static N3ProbeSink sink = diag::kNone;
    static volatile long heads = 1;
    sink.list_heads = &heads;
    sink.on_ecl = [](void* q, uint32_t n, void* const*, void*, int32_t game) { if (g_ef.heads) EfHead((Obj*)q, n, game != 0); };
    sink.on_ecl_done = []() { if (g_ef.heads) EfHeadDone(); };
    diag::g_sink = &sink;
    g_h = Harness{ToolInstall, ToolTicks, SetChain, ToolForeign};
    CHECK(maxlatency::Now().state == 0);
    Script();
    CHECK(maxlatency::Now().state != 0);  // ef_present.cpp showed it the swapchains
    if (argc > 1)
        if (FILE* f = fopen(argv[1], "wb")) {
            fwrite(g_txt, 1, g_len, f);
            fclose(f);
        }
    printf("osd_recorder: %u bytes recorded\n", (unsigned)g_len);
    return g_bad != 0;
}
