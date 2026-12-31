// max_latency_test.cpp - src/max_latency.cpp on made-up swapchains: automatic value, saving, a waitable chain and one that is not, the
// game changing its own value, giving it back. No game, no overlay, no menu. Run: py -I tests/run_max_latency_test.py
#include "../src/max_latency.cpp"
#include <cstdarg>
#include <cstdio>
#include <string>

static int g_fail = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL %d: %s\n", __LINE__, #c); ++g_fail; } } while (0)
static std::string g_said;
static void LogTo(const char* f, ...) {
    char b[512];
    va_list a;
    va_start(a, f);
    vsnprintf(b, sizeof b, f, a);
    va_end(a);
    g_said += std::string(b) + "\n";
}
static bool Said(const char* s) {
    const bool y = g_said.find(s) != std::string::npos;
    g_said.clear();
    return y;
}

struct Chain {  // laid out like the COM object: the table first
    void** vt;
    UINT flags, latency;
    int sets = 0, refs = 0;
    bool old = false, crash = false;
};
static HRESULT STDMETHODCALLTYPE Query(Chain* c, REFIID id, void** out) {
    if (c->crash) *(volatile int*)nullptr = 1;
    *out = nullptr;
    if (c->old || id != __uuidof(IDXGISwapChain2)) return E_NOINTERFACE;
    ++c->refs;
    *out = c;
    return S_OK;
}
static ULONG STDMETHODCALLTYPE Drop(Chain* c) { return (ULONG)--c->refs; }
static HRESULT STDMETHODCALLTYPE Desc(Chain* c, DXGI_SWAP_CHAIN_DESC1* d) { *d = {}; d->Flags = c->flags; return S_OK; }
static HRESULT STDMETHODCALLTYPE Set(Chain* c, UINT n) { ++c->sets; c->latency = n; return S_OK; }
static HRESULT STDMETHODCALLTYPE Get(Chain* c, UINT* n) { *n = c->latency; return S_OK; }
static void* g_vt[40];
static Chain Make(UINT flags, UINT latency) {
    g_vt[0] = (void*)Query, g_vt[2] = (void*)Drop, g_vt[18] = (void*)Desc, g_vt[31] = (void*)Set, g_vt[32] = (void*)Get;
    return {g_vt, flags, latency};
}
static int64_t g_t = 0;
static void Present(Chain& c, bool game = true, double after = 0.01) {
    g_t += (int64_t)(after * (double)maxlatency::g_qpf);
    maxlatency::OnPresented(reinterpret_cast<IDXGISwapChain*>(&c), game, g_t);
}
static void Ini(const wchar_t* ini, const wchar_t* v, bool wine) {
    WritePrivateProfileStringW(L"Latency", L"MaxFrameLatency", v, ini);
    maxlatency::Start(ini, wine, LogTo);
}

int wmain(int, wchar_t** argv) {
    using namespace maxlatency;
    const wchar_t* ini = argv[1];
    // the setting
    Ini(ini, L"-1", false);
    CHECK(Want() == 0 && maxlatency::Ini() == -1 && Said("auto MaxFrameLatency = 0 (native Windows)"));
    Ini(ini, L"-1", true);
    CHECK(Want() == 1 && maxlatency::Ini() == -1 && Said("auto MaxFrameLatency = 1 (Proton/Wine)\nMaxFrameLatency=1 (applied"));
    SetWant(2);
    CHECK(Want() == 2 && maxlatency::Ini() == 2);
    SetWant(1);
    CHECK(maxlatency::Ini() == -1);  // back at what automatic gave
    SetIni(3);
    CHECK(Want() == 3 && maxlatency::Ini() == 3);
    SetIni(-1);
    CHECK(Want() == 1 && maxlatency::Ini() == -1);
    Ini(ini, L"99", false);
    CHECK(Want() == 16);
    Ini(ini, nullptr, true);
    CHECK(Want() == 0 && maxlatency::Ini() == 0);
    Start(nullptr, true, nullptr);
    CHECK(Want() == 0);
    // the swapchains
    Ini(ini, L"1", false);
    CHECK(Now().want == 1 && Now().state == 0);  // none seen yet
    Chain plain = Make(0x2, 3), wait = Make(0x842, 3);
    Present(plain, false);
    CHECK(plain.sets == 0 && plain.refs == 0 && Now().state == 2 && Said("not created with FRAME_LATENCY_WAITABLE_OBJECT"));
    Present(wait);
    CHECK(wait.latency == 1 && wait.sets == 1 && wait.refs == 0);
    CHECK(Now().state == 1 && Now().game == 3 && Now().cur == 1);
    CHECK(Said("3 -> 1 (setting)"));
    Present(plain, false);
    CHECK(Now().state == 1 && Now().game == 3);  // the game's own chain is what counts
    wait.latency = 2;                             // the game sets its own again
    Present(wait);
    CHECK(wait.latency == 2);                     // looked at every 2 s
    Present(wait, true, 2.5);
    CHECK(wait.latency == 1 && Now().game == 2 && Said("value is now 2 (set by the game)"));
    SetWant(3);
    Present(wait);
    CHECK(wait.latency == 3);                     // a change counts at once
    SetWant(0);
    Present(wait);
    CHECK(wait.latency == 2 && Now().want == 0 && Said("game's value restored"));
    Chain old = Make(0, 1), bad = Make(0x842, 3);
    old.old = bad.crash = true;
    SetWant(1);
    Present(old, false);
    CHECK(old.sets == 0 && Said("no IDXGISwapChain2"));
    Present(bad, false);
    CHECK(bad.sets == 0);                         // a chain that is already gone does not take the game with it
    OnPresented(nullptr, true, g_t);
    printf("max_latency: %s\n", g_fail ? "FAILED" : "ALL PASSED");
    return g_fail != 0;
}
