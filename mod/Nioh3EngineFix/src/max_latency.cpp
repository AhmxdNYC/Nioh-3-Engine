// max_latency.cpp - see max_latency.h.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <dxgi1_3.h>
#include "max_latency.h"

namespace maxlatency {
namespace {
Setting g_set;
bool g_wine = false;
void (*g_log)(const char* fmt, ...) = nullptr;
#define MLOG(...)                      \
    do {                               \
        if (g_log) g_log(__VA_ARGS__); \
    } while (0)

struct Entry {
    IDXGISwapChain* sc = nullptr;
    int64_t checked = 0;
    int want = -1, game = 0, cur = 0, applied = 0, state = 0;
};
Entry g_e[4];
IDXGISwapChain* g_last = nullptr;  // presented last
IDXGISwapChain* g_game = nullptr;  // the game's own: what the menu reports, when it is one of these
int64_t g_qpf = 1;

void Apply(IDXGISwapChain* sc, int64_t now) {
    Entry* e = nullptr;
    for (Entry& x : g_e)
        if (x.sc == sc) e = &x;
    const bool fresh = e == nullptr;
    if (fresh) {
        e = &g_e[0];
        for (Entry& x : g_e)
            if (x.checked < e->checked) e = &x;  // reuse the least recently checked entry
        *e = Entry{};
        e->sc = sc;
    }
    g_last = sc;
    const int want = g_set.want;
    if (!fresh && e->want == want && now - e->checked < 2 * g_qpf) return;
    const bool wantChanged = e->want != want;
    e->checked = now;
    e->want = want;
    const bool wasNa = e->state == 2;  // not applicable last time: re-checked quietly (the address may be a new chain)
    IDXGISwapChain2* s2 = nullptr;
    if (FAILED(sc->QueryInterface(IID_PPV_ARGS(&s2))) || !s2) {
        if (want && !wasNa) MLOG("MaxFrameLatency: swapchain %p has no IDXGISwapChain2 - not applicable", (void*)sc);
        e->state = 2;
        return;
    }
    DXGI_SWAP_CHAIN_DESC1 d{};
    if (FAILED(s2->GetDesc1(&d)) || !(d.Flags & DXGI_SWAP_CHAIN_FLAG_FRAME_LATENCY_WAITABLE_OBJECT)) {
        if (!wasNa) MLOG("MaxFrameLatency: swapchain %p (flags %X) was not created with FRAME_LATENCY_WAITABLE_OBJECT - not applicable%s",
             (void*)sc, d.Flags, want ? "" : " (setting is 0 anyway)");
        e->state = 2;
        s2->Release();
        return;
    }
    UINT cur = 0;
    if (FAILED(s2->GetMaximumFrameLatency(&cur))) cur = 0;
    if (fresh || wasNa || (int)cur != e->applied) {  // first look, or the game (or a rebuilt chain) changed it: that is its value
        if (!fresh) MLOG("MaxFrameLatency: swapchain %p value is now %u (set by the game)", (void*)sc, cur);
        else MLOG("MaxFrameLatency: swapchain %p (flags %X) - the game's maximum frame latency is %u", (void*)sc, d.Flags, cur);
        e->game = (int)cur;
    }
    const int target = want ? want : e->game;
    if (target > 0 && (int)cur != target) {
        const HRESULT hr = s2->SetMaximumFrameLatency((UINT)target);
        MLOG("MaxFrameLatency: swapchain %p %u -> %d (%s)%s", (void*)sc, cur, target, want ? "setting" : "game's value restored",
             SUCCEEDED(hr) ? "" : " FAILED");
        if (SUCCEEDED(hr)) cur = (UINT)target;
    } else if (wantChanged && !fresh) {
        MLOG("MaxFrameLatency: swapchain %p stays %u", (void*)sc, cur);
    }
    e->applied = (int)cur;
    e->cur = (int)cur;
    e->state = 1;
    s2->Release();
}
}  // namespace

void Start(const wchar_t* iniPath, bool wine, void (*log)(const char* fmt, ...)) {
    g_log = log;
    g_wine = wine;
    LARGE_INTEGER f;
    if (QueryPerformanceFrequency(&f)) g_qpf = f.QuadPart;
    g_set.SetIni(iniPath ? (int)GetPrivateProfileIntW(L"Latency", L"MaxFrameLatency", 0, iniPath) : 0, wine);
    if (g_set.isAuto) MLOG("auto MaxFrameLatency = %d (%s)", g_set.want, wine ? "Proton/Wine" : "native Windows");
    if (g_set.want) MLOG("MaxFrameLatency=%d (applied to waitable swapchains as they present)", g_set.want);
}
int Want() { return g_set.want; }
void SetWant(int v) { g_set.want = v < 0 ? 0 : v > 16 ? 16 : v; }
void SetIni(int v) { g_set.SetIni(v, g_wine); }
int Ini() { return g_set.Ini(); }

Status Now() {
    Status s;
    s.want = g_set.want;
    // prefer the game's own chain, else the swapchain that presented last
    const Entry* e = nullptr;
    for (const Entry& x : g_e)
        if (x.sc && x.sc == g_game && x.state) e = &x;
    if (!e)
        for (const Entry& x : g_e)
            if (x.sc && x.sc == g_last) e = &x;
    if (!e) return s;
    // a waitable chain anywhere counts as applicable (with FG the presenter's inner chain may not be waitable)
    for (const Entry& x : g_e)
        if (x.sc && x.state == 1 && e->state != 1) e = &x;
    s.game = e->game;
    s.cur = e->cur;
    s.state = e->state;
    return s;
}

void OnPresented(IDXGISwapChain* sc, bool game, int64_t qpc) {
    if (!sc) return;
    if (game) g_game = sc;
    __try {
        Apply(sc, qpc);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
}

}  // namespace maxlatency
