// memstats_tick1s_diff.cpp - differential driver for memstats::Tick1s (M6 P5c split proof, cx-pc2 #160388).
// Build once per tree and diff stdout (every 'stats vs:' line, upmirror SetAuto/LogLine calls, 30 s caller lines):
//   cl /EHsc /std:c++17 /O2 /DUNICODE /D_UNICODE /D_CRT_SECURE_NO_WARNINGS /DMS_SRC=\"<tree>/mod/Nioh3EngineFix/src/memstats.cpp\"
//      memstats_tick1s_diff.cpp memstats_tick1s_stubs.cpp kernel32.lib user32.lib psapi.lib dxgi.lib d3d12.lib
// A fake IDXGIAdapter3 answers QueryVideoMemoryInfo from scripted values (or fails); a fake image at a fixed address
// carries the texture page pool chain; the D3D12 counters, g_hooked, g_level and upmirror::Wanted change at random.
#include MS_SRC
#include <cstdarg>

namespace drvstub {
extern bool g_wantUp;
}

static void Log(const char* f, ...) {
    va_list a;
    va_start(a, f);
    vprintf(f, a);
    va_end(a);
    printf("\n");
}
static uint64_t rs = 0x9E3779B97F4A7C15ull;
static uint64_t R() {
    rs ^= rs << 13;
    rs ^= rs >> 7;
    rs ^= rs << 17;
    return rs;
}

// scripted VRAM answers
static UINT64 g_use[2], g_bud[2];
static bool g_fail[2];
struct FakeAdapter : IDXGIAdapter3 {
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID, void**) override { return E_NOINTERFACE; }
    ULONG STDMETHODCALLTYPE AddRef() override { return 1; }
    ULONG STDMETHODCALLTYPE Release() override { return 1; }
    HRESULT STDMETHODCALLTYPE SetPrivateData(REFGUID, UINT, const void*) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE SetPrivateDataInterface(REFGUID, const IUnknown*) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE GetPrivateData(REFGUID, UINT*, void*) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE GetParent(REFIID, void**) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE EnumOutputs(UINT, IDXGIOutput**) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE GetDesc(DXGI_ADAPTER_DESC*) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE CheckInterfaceSupport(REFGUID, LARGE_INTEGER*) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE GetDesc1(DXGI_ADAPTER_DESC1*) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE GetDesc2(DXGI_ADAPTER_DESC2*) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE RegisterHardwareContentProtectionTeardownStatusEvent(HANDLE, DWORD*) override { return E_NOTIMPL; }
    void STDMETHODCALLTYPE UnregisterHardwareContentProtectionTeardownStatus(DWORD) override {}
    HRESULT STDMETHODCALLTYPE QueryVideoMemoryInfo(UINT, DXGI_MEMORY_SEGMENT_GROUP g,
                                                   DXGI_QUERY_VIDEO_MEMORY_INFO* i) override {
        const int k = g == DXGI_MEMORY_SEGMENT_GROUP_LOCAL ? 0 : 1;
        printf("  qvm %d\n", k);
        if (g_fail[k]) return E_FAIL;
        i->CurrentUsage = g_use[k];
        i->Budget = g_bud[k];
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE SetVideoMemoryReservation(UINT, DXGI_MEMORY_SEGMENT_GROUP, UINT64) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE RegisterVideoMemoryBudgetChangeNotificationEvent(HANDLE, DWORD*) override { return E_NOTIMPL; }
    void STDMETHODCALLTYPE UnregisterVideoMemoryBudgetChangeNotification(DWORD) override {}
};

int main(int argc, char** argv) {
    const int ticks = argc > 1 ? atoi(argv[1]) : 3000;
    if (argc > 2) rs = strtoull(argv[2], nullptr, 0) | 1;
    using namespace memstats;
    g_log = Log;
    static FakeAdapter fa;
    g_adapter = &fa;
    vs::g_hookTried = true;   // no real D3D12 hooks
    vs::g_hooked = true;
    // fake image: pool root -> +530 -> +F8 -> +70 = pool page
    uint8_t* img = (uint8_t*)VirtualAlloc((void*)0x500000000ull, 0x4760000, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    uint8_t* heap = (uint8_t*)VirtualAlloc((void*)0x600000000ull, 0x20000, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    if (!img || !heap) return 2;
    uint8_t* n1 = heap;
    uint8_t* n2 = heap + 0x1000;
    uint8_t* n3 = heap + 0x2000;
    uint8_t* pool = heap + 0x8000;
    *(uintptr_t*)(img + vs::kRvaPoolRoot) = (uintptr_t)n1;
    *(uintptr_t*)(n1 + 0x530) = (uintptr_t)n2;
    *(uintptr_t*)(n2 + 0xF8) = (uintptr_t)n3;
    *(uintptr_t*)(n3 + 0x70) = (uintptr_t)pool;
    for (int t = 0; t < ticks; ++t) {
        if (R() % 40 == 0) g_level = (int)(R() % 3);
        if (t == 0) g_level = 2;
        if (R() % 25 == 0) drvstub::g_wantUp = !drvstub::g_wantUp;
        if (R() % 30 == 0) vs::g_hooked = !vs::g_hooked;
        if (R() % 50 == 0) g_known = !g_known;
        g_base = R() % 60 == 0 ? 0 : (uintptr_t)img;
        if (R() % 70 == 0) vs::g_uma = !vs::g_uma;
        if (R() % 70 == 0) vs::g_gpuUploadHeap = !vs::g_gpuUploadHeap;
        for (int k = 0; k < 2; ++k) {
            g_fail[k] = R() % 15 == 0;
            g_use[k] = (R() % 9000) * 1048576ull + R() % 1048576;
            g_bud[k] = (R() % 12000) * 1048576ull;
        }
        // pool chain broken now and then; page fields random
        *(uintptr_t*)(n3 + 0x70) = R() % 20 == 0 ? 0 : (uintptr_t)pool;
        static const uint32_t kOffs[] = {0x40ECu, 0x40F0u, 0x40CCu, 0x6CD0u, 0x756Cu, 0x7570u, 0x7584u, 0x757Cu, 0x7578u, 0x7560u, 0x7590u,
                             0x75A8u, 0x61A0u + 0xA18u, 0x61A0u + 0xA24u, 0x61A0u + 0xA30u, 0x61A0u + 0xA34u};
        for (uint32_t off : kOffs)
            *(uint32_t*)(pool + off) = (uint32_t)(R() % 3000);
        // a pool whose occupancy lands around the 85 % mark: sets 1000..1100, setsLo 0, ways 16, used ~ 13000-17600
        *(uint32_t*)(pool + 0x40EC) = 1000 + (uint32_t)(R() % 100);
        *(uint32_t*)(pool + 0x40F0) = R() % 10 == 0 ? 2000 : 0;   // sets < setsLo: negative size
        *(uint32_t*)(pool + 0x40CC) = R() % 20 == 0 ? 0 : 16;
        *(uint32_t*)(pool + 0x6CD0) = 13000 + (uint32_t)(R() % 4600);
        *(uintptr_t*)(img + kRvaGfxDevice) = R() % 2 ? (uintptr_t)pool : (uintptr_t)n1;
        vs::c_mrCalls += R() % 500; vs::c_mrObjs += R() % 5000; vs::c_evCalls += R() % 50; vs::c_evObjs += R() % 500;
        vs::c_heapN += R() % 5; vs::c_heapLocal += R() % 50000000; vs::c_heapSys += R() % 5000000;
        vs::c_comN += R() % 20; vs::c_comLocal += R() % 90000000; vs::c_comSys += R() % 9000000;
        vs::c_resvN += R() % 3; vs::c_plN += R() % 30; vs::c_plSysN += R() % 4; vs::c_plSys += R() % 7000000;
        vs::c_forced += R() % 2;
        printf("tick %d lvl %d up %d hooked %d known %d base %d\n", t, g_level, (int)drvstub::g_wantUp, (int)vs::g_hooked,
               (int)g_known, g_base ? 1 : 0);
        Tick1s();
    }
    return 0;
}
