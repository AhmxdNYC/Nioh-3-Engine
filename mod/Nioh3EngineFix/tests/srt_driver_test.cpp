// srt_driver_test.cpp - perf/srt_driver_check.h: Windows' own software driver (WARP) passes or fails for a named reason, and descriptor
// memory that does not hold the descriptors is always refused. No game, no graphics card.
#include <cstdio>
#include <dxgi1_4.h>
#include "../../perf/srt_driver_check.h"
#pragma comment(lib, "d3d12.lib")
#pragma comment(lib, "dxgi.lib")
static int g_fail = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL %d: %s\n", __LINE__, #c); ++g_fail; } } while (0)
alignas(64) static uint8_t g_blank[65536];
static const uint8_t* Real(uint64_t h, uint32_t) { return reinterpret_cast<const uint8_t*>(h); }
static const uint8_t* Blank(uint64_t, uint32_t) { return g_blank; }           // a driver that keeps nothing there
static const uint8_t* Index(uint64_t, uint32_t) { return g_blank; }           // filled below: only the slot's number
static const uint8_t* NoPlace(uint64_t, uint32_t) { return nullptr; }
static const uint8_t* Bad(uint64_t, uint32_t) { return reinterpret_cast<const uint8_t*>(0x10); }
int main() {
    CHECK(srtcheck::FastToRead(g_blank));
    void* wc = VirtualAlloc(nullptr, 65536, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE | PAGE_WRITECOMBINE);
    if (wc) CHECK(!srtcheck::FastToRead(static_cast<uint8_t*>(wc)));
    IDXGIFactory4* f = nullptr;
    IDXGIAdapter* a = nullptr;
    ID3D12Device* d = nullptr;
    if (FAILED(CreateDXGIFactory2(0, IID_PPV_ARGS(&f))) || FAILED(f->EnumWarpAdapter(IID_PPV_ARGS(&a))) || FAILED(D3D12CreateDevice(a, D3D_FEATURE_LEVEL_12_0, IID_PPV_ARGS(&d)))) {
        puts("no WARP device here: only the memory check was tested PASS");
        return g_fail != 0;
    }
    const char* w = srtcheck::Ask(d, &Real);
    printf("WARP: %s\n", w ? w : "its descriptors can be compared");
    CHECK(srtcheck::Ask(d, &NoPlace) != nullptr);
    CHECK(srtcheck::Ask(d, &Bad) != nullptr);
    CHECK(srtcheck::Ask(d, &Blank) != nullptr);
    const UINT inc = d->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
    for (UINT i = 0; i < 256 && (i + 1) * inc <= sizeof g_blank; ++i) g_blank[i * inc] = (uint8_t)(i + 1);
    CHECK(srtcheck::Ask(d, &Index) != nullptr);
    if (!g_fail) puts("SRT driver check: refuses memory that does not hold the descriptors PASS");
    return g_fail != 0;
}
