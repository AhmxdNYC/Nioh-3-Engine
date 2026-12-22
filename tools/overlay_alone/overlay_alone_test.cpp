// overlay_alone_test.cpp - the overlay (osd.cpp, unchanged) and the real Present tool in the fake game, with no Engine Fix and no menu.
// run.py builds it in a copy of the source tree that has no Engine Fix file.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <d3d12.h>
#include <dxgi1_4.h>
#include <string>
#include <vector>
#include "../../mod/n3engine/src/core_api.h"
#include "../../mod/shared/abi/present_abi.h"
#include "../../mod/tools/present/tests/present_script.h"

extern "C" const N3PresentApi* ToolApi(void);
extern "C" {
void ToolInit(uintptr_t exeLo, uintptr_t exeHi, void* present);
void ToolInstall(int known);
void ToolTicks(uint32_t n);
void ToolChain(void* sc);
void ToolForeign(void);
BOOL ToolQpc(LARGE_INTEGER* t) { return FkQpc(t); }
BOOL ToolQpf(LARGE_INTEGER* t) { return FkQpf(t); }
DWORD ToolTick(void) { return FkTick(); }
void ToolSleep(DWORD ms) { FkSleep(ms); }
HMODULE ToolModule(const wchar_t* n) { return FkModule(n); }
HMODULE ToolLoad(const wchar_t* n) { return FkLoad(n); }
FARPROC ToolProc(HMODULE m, const char* n) { return FkProc(m, n); }
}

#define QueryPerformanceCounter FkQpc
#define QueryPerformanceFrequency FkQpf
#define GetTickCount FkTick
#define GetTickCount64 FkTick64
#define GetModuleHandleW FkModule
#define GetProcAddress FkProc
#include "../../mod/overlay/osd.cpp"
#undef GetModuleHandleW
#undef GetProcAddress

static int g_bad;
#define OK(c) do { if (!(c)) { ++g_bad; printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); } } while (0)

// ---- Core: the Present tool; Engine Fix's values only when the test puts them there ----
static const N3EfStatus* g_status;
static uint32_t g_statusSize;
static int64_t g_speed;
static const void* SvcGet(const char* n, uint32_t v, uint32_t* size) {
    if (!strcmp(n, N3_PRESENT_SVC)) { *size = sizeof(N3PresentApi); return ToolApi(); }
    if (!strcmp(n, N3_EFSTATUS_SVC) && g_status && v <= N3_EFSTATUS_VERSION) { *size = g_statusSize; return g_status; }
    return nullptr;
}
static int64_t CtxGet(const char* k, int64_t def) { return g_speed && !strcmp(k, N3CTX_EF_VRR_SPEED) ? g_speed : def; }

static std::string g_log;
static void Log(const char* f, ...) {
    char b[1024];
    va_list a;
    va_start(a, f);
    vsnprintf(b, sizeof b, f, a);
    va_end(a);
    g_log += b;
    g_log += '\n';
}
static std::string Text(const osd::Line* l, int n) {
    std::string s;
    for (int i = 0; i < n; ++i, s += '\n')
        for (int k = 0; k < l[i].n; ++k) s += l[i].s[k].t;
    return s;
}
static std::string Popup() {
    osd::Line l[10];
    int n = 0;
    float a = 0;
    osd::PopupLines(l, n, a, osd::g_firstDraw + (int64_t)((osd::g_cfg.popupDelay + 2.0) * 1e7));
    OK(a == 1.0f);
    for (int i = 0; i < n; ++i) OK(l[i].n > 0);  // no empty line leaves a gap
    return Text(l, n);
}
static std::string Counter() { osd::Line l; osd::CounterLine(l); return Text(&l, 1); }
static bool Has(const std::string& s, const char* t) { return s.find(t) != s.npos; }

int main() {
    WorldInit();
    ThreadsStart();
    static Nioh3CoreApi core;
    core.size = sizeof core;
    core.version = NIOH3_CORE_API_VERSION;
    core.svc_get = SvcGet;
    core.ctx_get = CtxGet;
    uintptr_t lo = 0, hi = 0;
    GameRange(&lo, &hi);
    ToolInit(lo, hi, (void*)W_Present);

    // no Core and no menu: nothing is drawn, nothing breaks (the player is told by a message box when something was wanted)
    osd::Overlay().popup = osd::Overlay().fpsCounter = 0;
    osd::StartupInfo none;
    osd::Start(none);
    OK(osd::LayerLive() == 0 && osd::FadeAlpha() == -1);

    osd::Overlay().popup = osd::Overlay().fpsCounter = 1;
    osd::StartupInfo si;
    si.core = &core;
    si.log = Log;
    osd::Start(si);
    g_h = Harness{ToolInstall, ToolTicks, [](Obj* sc) { ToolChain(sc); }, ToolForeign};
    g_txt[g_len = 0] = 0;
    Script();  // the whole recorded session: resizes, frame generation, a removed device
    OK(Has(g_log, "first overlay frame drawn"));
    OK(!Has(g_log, "failed (see"));
    OK(osd::g_st.draws > 0 && osd::g_firstDraw != 0);

    // Engine Fix is off: the popup and the counter say nothing about it
    std::string p = Popup(), c = Counter();
    OK(!Has(p, "Engine Fix") && !Has(p, "VRR") && !Has(p, "Mod menu"));
    OK(Has(c, "FPS: ") && !Has(c, "x"));

    // a table too short for the values (a broken publisher) counts as none
    static N3EfStatus st = {N3_SVC_HDR(N3EfStatus, N3_EFSTATUS_VERSION), "9.9", "W2c L1", 11, 2, 1, 0};
    st.hdr.size = g_statusSize = sizeof(N3SvcHeader);
    g_status = &st;
    OK(!osd::EfStatus() && !Has(Popup(), "Engine Fix"));

    // the same session once Engine Fix has published
    st.hdr.size = g_statusSize = sizeof st;
    p = Popup();
    OK(Has(p, "Nioh 3 Engine Fix v9.9 - 11/13 fixes active (skipped: W2c L1)\n") && Has(p, "VRR: On"));
    st.skipped = 0;
    st.vrr = 0;
    p = Popup();
    OK(Has(p, "Nioh 3 Engine Fix v9.9 - Active\n") && Has(p, "VRR: Off") && !Has(p, "skipped"));
    g_speed = 1010;
    g_h.game_chain(&O_scA);
    osd::g_st.window = 0;
    N3PrRates r{};
    r.window = 9999;
    r.rendered = r.displayed = 60;
    N3PrFrame f{};
    f.qpc = g_now;
    f.flags = N3PR_FF_TICKS;
    f.rates = &r;
    osd::UpdateStats(f);
    OK(Has(Counter(), "1.01x"));
    g_speed = 0;
    r.window = 10000;
    osd::UpdateStats(f);
    OK(!Has(Counter(), "x"));

    // the drawing that other mods ask for needs neither of the two
    static const uint32_t px[4] = {~0u, ~0u, ~0u, ~0u};
    OK(osd::LayerSet(0, 0, 0, 2, 2, 1920, 1080, px, 8, 1.0f) == 1);
    osd::LayerHide(0);
    OK(osd::Fade(1, 1) == 1);
    const char* lines[] = {"one", "two"};
    OK(osd::ShowNotice(lines, 2, 5.0f) && !osd::NoticeDone());

    // a menu that is there is asked, and shown in the popup
    static osd::MenuHost m = osd::kNoMenu;
    m.enabled = [] { return true; };
    m.open_hint = [] { return "F10"; };
    osd::g_menu = &m;
    OK(Has(Popup(), "Mod menu: F10"));

    // it crashed: the menu lets go of the input, and the log says whether the GPU was gone
    static std::string why;
    m.disable = [](const char* w) { why = w; };
    g_log.clear();
    osd::OnOff(nullptr, 0);
    OK(why == "it failed" && Has(g_log, "OSD: gpu ") && osd::FadeAlpha() == -1);

    printf("overlay_alone_test: %s\n", g_bad ? "FAILED" : "OK");
    fflush(stdout);
    ExitProcess(g_bad != 0);
}
