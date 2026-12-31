// gpuclass_test.cpp - integrated or discrete (perf/gpuclass.h) with made-up adapters. With --show it reads this PC's real ones:
// a program without the game, no window, writes nothing; "gpuclass_test.exe --show" also runs under Proton.
#undef NDEBUG
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <d3d12.h>
#include <dxgi1_4.h>

#include <cassert>
#include <cstdarg>
#include <initializer_list>

#include "../../perf/gpuclass.h"
using namespace gpuclass;

static void Print(const char* fmt, ...) {
    va_list a;
    va_start(a, fmt);
    vprintf(fmt, a);
    va_end(a);
    printf("\n");
}

static int Show() {
    HMODULE dx = LoadLibraryW(L"dxgi.dll"), d3 = LoadLibraryW(L"d3d12.dll");
    const auto fac = dx ? reinterpret_cast<HRESULT(WINAPI*)(REFIID, void**)>(GetProcAddress(dx, "CreateDXGIFactory1")) : nullptr;
    const auto dev = d3 ? reinterpret_cast<PFN_D3D12_CREATE_DEVICE>(GetProcAddress(d3, "D3D12CreateDevice")) : nullptr;
    IDXGIFactory1* f = nullptr;
    if (!fac || !dev || FAILED(fac(IID_PPV_ARGS(&f)))) return printf("no DXGI / D3D12\n"), 1;
    IDXGIAdapter1* a = nullptr;
    for (UINT i = 0; SUCCEEDED(f->EnumAdapters1(i, &a)); ++i) {
        DXGI_ADAPTER_DESC1 d{};
        a->GetDesc1(&d);
        ID3D12Device* p = nullptr;
        printf("adapter %u: %ls%s\n  ", i, d.Description, d.Flags & DXGI_ADAPTER_FLAG_SOFTWARE ? " [software]" : "");
        if (SUCCEEDED(dev(a, D3D_FEATURE_LEVEL_11_0, IID_PPV_ARGS(&p))) && p) {
            char line[256];
            Line(Read(p), line, sizeof line);
            Print("%s", line);
            const int vk = Read(p, true).vkType;
            Print("  Vulkan type of this adapter: %d (1 integrated, 2 discrete, 4 CPU, -1 not found)", vk);
            p->Release();
        } else {
            printf("no D3D12 device\n");
        }
        a->Release();
    }
    f->Release();
    printf("the game's: ");
    fflush(stdout);
    printf("-> %s\n", Name(OfDefault(&Print)));
    return 0;
}

static Facts Gpu(bool wine, int uma, int vk, uint64_t dedicatedMB, uint64_t sharedMB) {
    Facts f;
    f.wine = wine;
    f.uma = f.coherent = uma;
    f.vkType = vk;
    f.dedicated = dedicatedMB << 20;
    f.shared = sharedMB << 20;
    return f;
}

int main(int argc, char** argv) {
    if (argc > 1 && !strcmp(argv[1], "--show")) return Show();

    // Windows: the UMA flag, whatever was carved out
    for (uint64_t carve : {0ull, 128ull, 512ull, 4096ull, 6144ull, 8192ull, 16384ull, 98304ull})
        assert(Decide(Gpu(false, 1, -1, carve, 8192)) == kIntegrated);
    for (uint64_t vram : {2048ull, 4096ull, 6144ull, 8192ull, 16384ull, 32768ull})
        assert(Decide(Gpu(false, 0, -1, vram, 16384)) == kDiscrete);
    assert(Decide(Gpu(false, -1, -1, 8192, 16384)) == kUnknown);

    // Proton: vkd3d-proton says "not UMA" for a handheld (Mesa's device-local-only memory type); Vulkan's type decides
    for (uint64_t carve : {512ull, 4096ull, 6144ull, 8192ull, 14336ull})
        for (int uma : {0, 1, -1}) assert(Decide(Gpu(true, uma, kVkIntegrated, carve, 7168)) == kIntegrated);
    for (uint64_t vram : {4096ull, 8192ull, 16384ull})
        for (int uma : {0, 1, -1}) assert(Decide(Gpu(true, uma, kVkDiscrete, vram, 16384)) == kDiscrete);
    // Vulkan gave no usable answer: UMA yes still proves integrated, UMA no proves nothing
    for (int vk : {-1, 0, 3, kVkCpu}) {
        assert(Decide(Gpu(true, 1, vk, 4096, 8192)) == kIntegrated);
        assert(Decide(Gpu(true, 0, vk, 4096, 8192)) == kUnknown);
        assert(Decide(Gpu(true, -1, vk, 4096, 8192)) == kUnknown);
    }

    // which of Vulkan's GPUs is the game's: two GPUs and a software renderer
    const uint8_t l1[8] = {1}, l2[8] = {2}, l9[8] = {9};
    VkGpu g[3];
    g[0].type = kVkIntegrated; g[0].vendor = 0x1111; g[0].device = 1; g[0].luidValid = true; g[0].luid[0] = 1;
    g[1].type = kVkDiscrete; g[1].vendor = 0x2222; g[1].device = 2; g[1].luidValid = true; g[1].luid[0] = 2;
    g[2].type = kVkCpu; g[2].vendor = 0x3333; g[2].device = 3;
    assert(PickType(g, 3, l1, 0x2222, 2) == kVkIntegrated);  // the LUID goes before the ids
    assert(PickType(g, 3, l2, 0, 0) == kVkDiscrete);
    assert(PickType(g, 3, l9, 0x1111, 1) == kVkIntegrated);  // a LUID DXVK made up: the ids
    assert(PickType(g, 3, l9, 0x9999, 9) == -1);             // and hidden ids: two kinds of GPU, no answer
    assert(PickType(g + 1, 2, l9, 0x9999, 9) == kVkDiscrete);  // one GPU beside the software renderer
    g[0].luidValid = g[1].luidValid = false;
    assert(PickType(g, 3, l1, 0x2222, 2) == kVkDiscrete);    // a LUID that is not valid is not compared
    assert(PickType(g, 0, l1, 0x2222, 2) == -1 && PickType(g + 2, 1, l1, 1, 1) == -1);

    char line[256];
    Facts ally = Gpu(true, 0, kVkIntegrated, 6144, 5120);
    ally.vendor = 0xABCD; ally.device = 0x12;
    Line(ally, line, sizeof line);
    assert(!strcmp(line, "GPU class: integrated (Wine / Proton; UMA no, CacheCoherentUMA no, Vulkan type integrated, dedicated 6144 MB, shared 5120 MB, id ABCD:0012)"));
    Line(Gpu(false, 0, -1, 16384, 32768), line, sizeof line);
    assert(!strcmp(line, "GPU class: discrete (Windows; UMA no, CacheCoherentUMA no, Vulkan type not asked, dedicated 16384 MB, shared 32768 MB, id 0000:0000)"));
    printf("gpuclass_test: all checks passed\n");
    return 0;
}
