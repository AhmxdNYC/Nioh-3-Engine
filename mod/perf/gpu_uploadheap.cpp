// gpu_uploadheap.cpp - GPU Upload Heap promotion for Nioh 3 (see gpu_uploadheap.h).
#ifndef NOMINMAX
#define NOMINMAX
#endif
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <d3d12.h>
#include <dxgi1_4.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>

#include "../shared/gamerva.h"
#include "../shared/freeze_guard.h"
#include "gpuclass.h"
#include "gpu_uploadheap.h"
#include "gpu_uploadheap_live.h"
#include "startwatch.h"

namespace gpu_uploadheap {
namespace {

// ---- v2.02 RVAs (resolved through Grva() so unknown builds auto-resolve via rvas_gen.h) ------------------------
constexpr uint32_t kRvaIatCreateDevice = 0x38E2E18;  // sl.interposer.dll!D3D12CreateDevice (called at 0x2EE31E8)
constexpr uint32_t kRvaGfxDevice       = 0x45BA588;  // GfxDevice* global (+0x4268 = ID3D12Device*)
constexpr uintptr_t kOffD3D12Device    = 0x4268;

// ---- D3D12 constants (compatible with older Windows SDK headers as well as 10.0.26100.0) -----------------------
constexpr D3D12_FEATURE kFeatureOptions16   = static_cast<D3D12_FEATURE>(45);   // D3D12_FEATURE_D3D12_OPTIONS16
constexpr D3D12_HEAP_TYPE kHeapTypeGpuUpload = static_cast<D3D12_HEAP_TYPE>(5); // D3D12_HEAP_TYPE_GPU_UPLOAD

struct Options16Compat {
    BOOL DynamicDepthBiasSupported;
    BOOL GPUUploadHeapSupported;
};

// ---- Policy & thresholds ---------------------------------------------------------------------------------------
constexpr uint64_t kMB                 = 1024ull * 1024ull;
constexpr int      kDefaultMaxMB       = 1024;
constexpr int      kMinMaxMB           = 64;
constexpr int      kMaxMaxMB           = 16384;
constexpr uint64_t kMinVramBudgetBytes = 5632ull * kMB;  // 5.5 GB minimum local VRAM budget (skips 4-6 GB cards)
constexpr uint64_t kMaxBudgetPct       = 85;             // keep CurrentUsage + alloc < 85% of DXGI local budget
constexpr uint64_t kProbeSizeBytes     = 64ull * 1024ull;

// ID3D12Device vtable slots (single-inheritance base ID3D12Device)
constexpr int kSlotCreateCommittedResource = 27;  // offset 0xD8
constexpr int kSlotCreateHeap              = 28;  // offset 0xE0
constexpr uint64_t kBigMove                = 256ull * kMB;  // the game's one large upload heap: the card's memory is noted around it
constexpr int kMaxHookedVtables            = 4;

enum class Mode : LONG {
    Unprobed            = 0,
    Disabled            = 1,  // passive: Wine, UMA, low VRAM, software adapter, or probe failed
    GpuUploadHeap       = 2,  // Option A: D3D12_HEAP_TYPE_GPU_UPLOAD (5)
    CustomWriteCombineL1 = 3, // Option B: D3D12_HEAP_TYPE_CUSTOM (4) + WRITE_COMBINE (2) + L1 (2)
};

using CreateDeviceFn = HRESULT(WINAPI*)(IUnknown*, D3D_FEATURE_LEVEL, REFIID, void**);
using CreateFactory1Fn = HRESULT(WINAPI*)(REFIID, void**);
using CreateCommittedFn = HRESULT(STDMETHODCALLTYPE*)(ID3D12Device*, const D3D12_HEAP_PROPERTIES*, D3D12_HEAP_FLAGS,
                                                      const D3D12_RESOURCE_DESC*, D3D12_RESOURCE_STATES,
                                                      const D3D12_CLEAR_VALUE*, REFIID, void**);
using CreateHeapFn = HRESULT(STDMETHODCALLTYPE*)(ID3D12Device*, const D3D12_HEAP_DESC*, REFIID, void**);

struct HookedVtable {
    void** vt = nullptr;
    CreateCommittedFn origCommitted = nullptr;
    CreateHeapFn origHeap = nullptr;
};

// ---- Global state ----------------------------------------------------------------------------------------------
SRWLOCK g_lock = SRWLOCK_INIT;
LogFn g_log = nullptr;
bool g_enabled = false;
bool g_autoCap = true;
uint64_t g_maxBytes = static_cast<uint64_t>(kDefaultMaxMB) * kMB;

uint8_t* g_base = nullptr;
size_t g_imageSize = 0;
bool g_bootStarted = false;
bool g_iatHooked = false;
CreateDeviceFn g_origCreateDevice = nullptr;

volatile LONG g_mode = static_cast<LONG>(Mode::Unprobed);
IDXGIAdapter3* g_adapter = nullptr;
char g_adapterName[128] = "unknown";

HookedVtable g_vtables[kMaxHookedVtables] = {};
int g_numVtables = 0;

// Re-entrancy guards (per thread)
thread_local bool t_inProbe = false;
thread_local bool t_inFallback = false;
thread_local int t_depth = 0;  // Streamline's device calls the real one, and both are hooked: a failure is noted once, by the outer call
struct Outer {
    const bool first = t_depth++ == 0;
    ~Outer() { --t_depth; }
};

// Statistics (lock-free atomics)
volatile LONG64 g_uploadHeapsSeen      = 0;
volatile LONG64 g_uploadComSeen        = 0;
volatile LONG64 g_promotedHeaps        = 0;
volatile LONG64 g_promotedHeapBytes    = 0;
volatile LONG64 g_promotedCom          = 0;
volatile LONG64 g_promotedComBytes     = 0;
volatile LONG64 g_promotedTotalBytes   = 0;  // in use now: given back when the game frees the memory (gpu_uploadheap_live.h)
volatile LONG64 g_skippedCap           = 0;
volatile LONG64 g_skippedCapBytes      = 0;
volatile LONG64 g_skippedBudget        = 0;
volatile LONG64 g_fallbacks            = 0;
volatile LONG   g_fallbackLogCount     = 0;
volatile LONG   g_capLogOnce           = 0;
volatile LONG   g_budgetLogCount       = 0;
volatile LONG   g_stopped              = 0;  // a moved request failed: nothing more is moved in this session

#define ULOG(...)                      \
    do {                               \
        if (g_log) g_log(__VA_ARGS__); \
    } while (0)

const char* ModeName(Mode m) {
    switch (m) {
        case Mode::GpuUploadHeap:        return "D3D12_HEAP_TYPE_GPU_UPLOAD (5)";
        case Mode::CustomWriteCombineL1: return "CUSTOM(WRITE_COMBINE, L1)";
        case Mode::Disabled:             return "passive";
        default:                         return "unprobed";
    }
}

bool DetectWine() {
    HMODULE nt = GetModuleHandleW(L"ntdll.dll");
    return nt != nullptr && GetProcAddress(nt, "wine_get_version") != nullptr;
}

// ---- SEH-safe memory helpers (no C++ objects with destructors inside __try) ------------------------------------
bool SafeReadPtr(const void* addr, void** out) {
    __try {
        *out = *reinterpret_cast<void* const volatile*>(addr);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        *out = nullptr;
        return false;
    }
}

bool ReadVtable(void* comObj, void*** outVt) {
    if (!comObj) return false;
    void* vt = nullptr;
    if (!SafeReadPtr(comObj, &vt) || !vt) return false;
    *outVt = reinterpret_cast<void**>(vt);
    return true;
}

bool ReadEngineDevice(uint8_t* base, size_t imageSize, void** outDev) {
    *outDev = nullptr;
    if (!base) return false;
    const uint32_t rva = Grva(kRvaGfxDevice);
    if (!rva || (imageSize != 0 && static_cast<size_t>(rva) + sizeof(void*) > imageSize)) return false;
    __try {
        const uintptr_t g = *reinterpret_cast<const volatile uintptr_t*>(base + rva);
        if (g < 0x10000) return false;
        void* dev = *reinterpret_cast<void* const volatile*>(g + kOffD3D12Device);
        if (!dev) return false;
        *outDev = dev;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        *outDev = nullptr;
        return false;
    }
}

// Dynamic PE import lookup for "D3D12CreateDevice" (works regardless of importing DLL name or game version).
void** FindCreateDeviceIatSlotPe(uint8_t* base, size_t imageSize) {
    if (!base) return nullptr;
    __try {
        const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
        if (dos->e_magic != IMAGE_DOS_SIGNATURE) return nullptr;
        const size_t ntOff = static_cast<size_t>(dos->e_lfanew);
        if (ntOff < sizeof(IMAGE_DOS_HEADER) || (imageSize != 0 && ntOff + sizeof(IMAGE_NT_HEADERS64) > imageSize))
            return nullptr;
        const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(base + ntOff);
        if (nt->Signature != IMAGE_NT_SIGNATURE) return nullptr;
        const size_t imgLimit = imageSize != 0 ? imageSize : static_cast<size_t>(nt->OptionalHeader.SizeOfImage);
        const IMAGE_DATA_DIRECTORY& dir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
        if (!dir.VirtualAddress || !dir.Size || static_cast<size_t>(dir.VirtualAddress) >= imgLimit) return nullptr;

        const auto* desc = reinterpret_cast<const IMAGE_IMPORT_DESCRIPTOR*>(base + dir.VirtualAddress);
        for (; desc->Name != 0 && desc->FirstThunk != 0; ++desc) {
            if (static_cast<size_t>(desc->FirstThunk) >= imgLimit) continue;
            const uint32_t oftRva = desc->OriginalFirstThunk ? desc->OriginalFirstThunk : desc->FirstThunk;
            if (static_cast<size_t>(oftRva) >= imgLimit) continue;

            const auto* origThunk = reinterpret_cast<const IMAGE_THUNK_DATA64*>(base + oftRva);
            auto* iatThunk = reinterpret_cast<IMAGE_THUNK_DATA64*>(base + desc->FirstThunk);
            for (size_t idx = 0; origThunk[idx].u1.AddressOfData != 0; ++idx) {
                if (IMAGE_SNAP_BY_ORDINAL64(origThunk[idx].u1.Ordinal)) continue;
                const uint64_t ibnRva = origThunk[idx].u1.AddressOfData;
                if (ibnRva == 0 || ibnRva + 24 >= imgLimit) continue;
                const auto* ibn = reinterpret_cast<const IMAGE_IMPORT_BY_NAME*>(base + ibnRva);
                if (strcmp(ibn->Name, "D3D12CreateDevice") == 0) {
                    return reinterpret_cast<void**>(&iatThunk[idx].u1.Function);
                }
            }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
    return nullptr;
}

bool PatchPointerSlot(void** slot, void* newFn, void** outOrig) {
    if (!slot || !newFn || !outOrig) return false;
    codepatch::PageUnlock page(slot, sizeof(void*), PAGE_READWRITE);
    if (!page) return false;
    *outOrig = *slot;
    MemoryBarrier();
    InterlockedExchangePointer(slot, newFn);
    page.Close();
    return true;
}

// ---- System32 DXGI adapter lookup (avoids proxy DLLs in the game directory) ------------------------------------
CreateFactory1Fn SystemCreateFactory1() {
    wchar_t path[MAX_PATH] = {};
    const UINT n = GetSystemDirectoryW(path, MAX_PATH);
    if (!n || n + 12 >= MAX_PATH) return nullptr;
    wcscat_s(path, L"\\dxgi.dll");
    HMODULE m = GetModuleHandleW(path);
    if (!m) m = LoadLibraryW(path);
    return m ? reinterpret_cast<CreateFactory1Fn>(GetProcAddress(m, "CreateDXGIFactory1")) : nullptr;
}

IDXGIAdapter3* FindAdapterForDevice(ID3D12Device* dev, DXGI_ADAPTER_DESC1* outDesc, bool* outByLuid) {
    *outByLuid = false;
    memset(outDesc, 0, sizeof(*outDesc));
    CreateFactory1Fn createFactory = SystemCreateFactory1();
    if (!createFactory) return nullptr;

    IDXGIFactory4* f4 = nullptr;
    if (FAILED(createFactory(__uuidof(IDXGIFactory4), reinterpret_cast<void**>(&f4))) || !f4) return nullptr;

    IDXGIAdapter3* out = nullptr;
    const LUID luid = dev->GetAdapterLuid();
    if (SUCCEEDED(f4->EnumAdapterByLuid(luid, __uuidof(IDXGIAdapter3), reinterpret_cast<void**>(&out))) && out) {
        *outByLuid = true;
    } else {
        IDXGIAdapter1* a1 = nullptr;
        for (UINT i = 0; f4->EnumAdapters1(i, &a1) != DXGI_ERROR_NOT_FOUND; ++i) {
            DXGI_ADAPTER_DESC1 d{};
            if (SUCCEEDED(a1->GetDesc1(&d)) &&
                d.AdapterLuid.LowPart == luid.LowPart && d.AdapterLuid.HighPart == luid.HighPart) {
                if (SUCCEEDED(a1->QueryInterface(__uuidof(IDXGIAdapter3), reinterpret_cast<void**>(&out))) && out) {
                    *outByLuid = true;
                    a1->Release();
                    break;
                }
            }
            a1->Release();
        }
    }
    f4->Release();
    if (out) out->GetDesc1(outDesc);
    return out;
}

// ---- Live 64 KB probe (exercises CreateHeap + CreatePlacedResource(GENERIC_READ) + Map/Unmap + Committed) ------
struct ProbeResult {
    bool ok = false;
    const char* stage = "none";
    HRESULT hr = S_OK;
};

ProbeResult RunLiveProbe(ID3D12Device* dev, const D3D12_HEAP_PROPERTIES& hp) {
    ProbeResult res{};

    D3D12_RESOURCE_DESC bufDesc{};
    bufDesc.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
    bufDesc.Alignment = 0;
    bufDesc.Width = kProbeSizeBytes;
    bufDesc.Height = 1;
    bufDesc.DepthOrArraySize = 1;
    bufDesc.MipLevels = 1;
    bufDesc.Format = DXGI_FORMAT_UNKNOWN;
    bufDesc.SampleDesc.Count = 1;
    bufDesc.SampleDesc.Quality = 0;
    bufDesc.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    bufDesc.Flags = D3D12_RESOURCE_FLAG_NONE;

    D3D12_HEAP_DESC heapDesc{};
    heapDesc.SizeInBytes = kProbeSizeBytes;
    heapDesc.Properties = hp;
    heapDesc.Alignment = D3D12_DEFAULT_RESOURCE_PLACEMENT_ALIGNMENT;
    heapDesc.Flags = D3D12_HEAP_FLAG_ALLOW_ONLY_BUFFERS;

    t_inProbe = true;

    // 1) Test CreateHeap + CreatePlacedResource(GENERIC_READ) + Map/Write/Unmap (KTGL 700 MB UPLOAD ring pattern)
    ID3D12Heap* heap = nullptr;
    HRESULT hr = dev->CreateHeap(&heapDesc, __uuidof(ID3D12Heap), reinterpret_cast<void**>(&heap));
    if (FAILED(hr) || !heap) {
        t_inProbe = false;
        res.stage = "CreateHeap";
        res.hr = FAILED(hr) ? hr : E_FAIL;
        return res;
    }

    ID3D12Resource* placed = nullptr;
    hr = dev->CreatePlacedResource(heap, 0, &bufDesc, D3D12_RESOURCE_STATE_GENERIC_READ, nullptr,
                                   __uuidof(ID3D12Resource), reinterpret_cast<void**>(&placed));
    if (FAILED(hr) || !placed) {
        heap->Release();
        t_inProbe = false;
        res.stage = "CreatePlacedResource(GENERIC_READ)";
        res.hr = FAILED(hr) ? hr : E_FAIL;
        return res;
    }

    void* ptr = nullptr;
    D3D12_RANGE emptyRead{0, 0};
    hr = placed->Map(0, &emptyRead, &ptr);
    if (FAILED(hr) || !ptr) {
        placed->Release();
        heap->Release();
        t_inProbe = false;
        res.stage = "PlacedMap";
        res.hr = FAILED(hr) ? hr : E_FAIL;
        return res;
    }
    *reinterpret_cast<volatile uint32_t*>(ptr) = 0x55AA33CCu;
    placed->Unmap(0, nullptr);
    placed->Release();
    heap->Release();

    // 2) Test CreateCommittedResource(GENERIC_READ) + Map/Write/Unmap (KTGL meshlet scene / committed upload buffers)
    ID3D12Resource* committed = nullptr;
    hr = dev->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &bufDesc, D3D12_RESOURCE_STATE_GENERIC_READ, nullptr,
                                      __uuidof(ID3D12Resource), reinterpret_cast<void**>(&committed));
    if (FAILED(hr) || !committed) {
        t_inProbe = false;
        res.stage = "CreateCommittedResource(GENERIC_READ)";
        res.hr = FAILED(hr) ? hr : E_FAIL;
        return res;
    }

    ptr = nullptr;
    hr = committed->Map(0, &emptyRead, &ptr);
    if (FAILED(hr) || !ptr) {
        committed->Release();
        t_inProbe = false;
        res.stage = "CommittedMap";
        res.hr = FAILED(hr) ? hr : E_FAIL;
        return res;
    }
    *reinterpret_cast<volatile uint32_t*>(ptr) = 0xCC33AA55u;
    committed->Unmap(0, nullptr);
    committed->Release();

    t_inProbe = false;
    res.ok = true;
    res.stage = "ok";
    res.hr = S_OK;
    return res;
}

// Runs once under g_lock BEFORE patching the device vtable (so probe calls hit the unhooked device).
Mode ProbeDeviceLocked(ID3D12Device* dev) {
    const Mode cur = static_cast<Mode>(g_mode);
    if (cur != Mode::Unprobed) return cur;

    if (!g_enabled) {
        InterlockedExchange(&g_mode, static_cast<LONG>(Mode::Disabled));
        return Mode::Disabled;
    }

    if (DetectWine()) {
        ULOG("GPUUP: Wine/Proton detected - staying passive (vkd3d-proton manages UPLOAD heap placement)");
        InterlockedExchange(&g_mode, static_cast<LONG>(Mode::Disabled));
        return Mode::Disabled;
    }

    // 1) Identify adapter via LUID
    DXGI_ADAPTER_DESC1 ad{};
    bool byLuid = false;
    IDXGIAdapter3* a3 = FindAdapterForDevice(dev, &ad, &byLuid);
    if (a3) {
        WideCharToMultiByte(CP_UTF8, 0, ad.Description, -1, g_adapterName, sizeof(g_adapterName), nullptr, nullptr);
        if (ad.Flags & DXGI_ADAPTER_FLAG_SOFTWARE) {
            ULOG("GPUUP: software/WARP adapter '%s' - staying passive", g_adapterName);
            a3->Release();
            InterlockedExchange(&g_mode, static_cast<LONG>(Mode::Disabled));
            return Mode::Disabled;
        }
    } else {
        ULOG("GPUUP: unable to resolve IDXGIAdapter3 by device LUID - staying passive (no VRAM budget telemetry)");
        InterlockedExchange(&g_mode, static_cast<LONG>(Mode::Disabled));
        return Mode::Disabled;
    }

    // 2) Check UMA (skip APUs / integrated GPUs where L0 == L1)
    const int cls = gpuclass::Of(dev, g_log);
    if (cls != gpuclass::kDiscrete) {
        ULOG("GPUUP: adapter '%s' is %s - staying passive (L0 == L1)", g_adapterName,
             cls == gpuclass::kIntegrated ? "UMA/APU" : "unknown architecture");
        a3->Release();
        InterlockedExchange(&g_mode, static_cast<LONG>(Mode::Disabled));
        return Mode::Disabled;
    }

    // 3) Check local VRAM budget floor (>= 5.5 GB)
    DXGI_QUERY_VIDEO_MEMORY_INFO vmi{};
    if (FAILED(a3->QueryVideoMemoryInfo(0, DXGI_MEMORY_SEGMENT_GROUP_LOCAL, &vmi))) {
        ULOG("GPUUP: '%s' QueryVideoMemoryInfo(LOCAL) failed - staying passive", g_adapterName);
        a3->Release();
        InterlockedExchange(&g_mode, static_cast<LONG>(Mode::Disabled));
        return Mode::Disabled;
    }
    if (vmi.Budget < kMinVramBudgetBytes) {
        ULOG("GPUUP: '%s' local VRAM budget %.0f MB < %.0f MB minimum (dedicated %.0f MB) - staying passive",
             g_adapterName, static_cast<double>(vmi.Budget) / static_cast<double>(kMB),
             static_cast<double>(kMinVramBudgetBytes) / static_cast<double>(kMB),
             static_cast<double>(ad.DedicatedVideoMemory) / static_cast<double>(kMB));
        a3->Release();
        InterlockedExchange(&g_mode, static_cast<LONG>(Mode::Disabled));
        return Mode::Disabled;
    }

    // Auto-size session cap from local VRAM budget so 12-24 GB ReBAR GPUs don't lock out after the 700 MB ring +
    // transient boot staging (live < 85% DXGI budget guard still runs on every promotion).
    if (g_autoCap) {
        uint64_t capMb = static_cast<uint64_t>(kDefaultMaxMB);
        if (vmi.Budget >= 14336ull * kMB) {        // >= 14 GB local budget (16-24 GB GPUs)
            capMb = std::min<uint64_t>((vmi.Budget / kMB) / 4ull, 4096ull);
        } else if (vmi.Budget >= 10240ull * kMB) { // >= 10 GB local budget (12 GB GPUs)
            capMb = 2048ull;
        }
        g_maxBytes = capMb * kMB;
    }

    // 4) Query D3D12_FEATURE_D3D12_OPTIONS16 (enum 45) for official GPUUploadHeapSupported
    Options16Compat o16{};
    const HRESULT hr16 = dev->CheckFeatureSupport(kFeatureOptions16, &o16, sizeof(o16));
    const bool o16Known = SUCCEEDED(hr16);
    const bool o16GpuUpload = o16Known && (o16.GPUUploadHeapSupported != FALSE);

    // 5) Option A: D3D12_HEAP_TYPE_GPU_UPLOAD (5) when OPTIONS16::GPUUploadHeapSupported == TRUE
    if (o16GpuUpload) {
        D3D12_HEAP_PROPERTIES hpA{};
        hpA.Type = kHeapTypeGpuUpload;
        hpA.CPUPageProperty = D3D12_CPU_PAGE_PROPERTY_UNKNOWN;
        hpA.MemoryPoolPreference = D3D12_MEMORY_POOL_UNKNOWN;
        hpA.CreationNodeMask = 1;
        hpA.VisibleNodeMask = 1;

        const ProbeResult pA = RunLiveProbe(dev, hpA);
        if (pA.ok) {
            g_adapter = a3;  // keep AddRef'd for budget checks
            InterlockedExchange(&g_mode, static_cast<LONG>(Mode::GpuUploadHeap));
            ULOG("GPUUP: ACTIVE (%s) on '%s' (dedicated %.0f MB, budget %.0f MB, used %.0f MB, UMA=0, "
                 "OPTIONS16.GPUUploadHeapSupported=1, cap=%llu MB)",
                 ModeName(Mode::GpuUploadHeap), g_adapterName,
                 static_cast<double>(ad.DedicatedVideoMemory) / static_cast<double>(kMB),
                 static_cast<double>(vmi.Budget) / static_cast<double>(kMB),
                 static_cast<double>(vmi.CurrentUsage) / static_cast<double>(kMB),
                 static_cast<unsigned long long>(g_maxBytes / kMB));
            return Mode::GpuUploadHeap;
        }
        ULOG("GPUUP: Option A D3D12_HEAP_TYPE_GPU_UPLOAD probe failed at %s (hr=0x%08lX) - trying Option B CUSTOM(WC,L1)",
             pA.stage, static_cast<unsigned long>(pA.hr));
    }

    // 6) Option B: D3D12_HEAP_TYPE_CUSTOM (4) + WRITE_COMBINE (2) + L1 (2) with live 64 KB probe.
    // Note: if OPTIONS16 succeeded and explicitly reported GPUUploadHeapSupported == FALSE, the runtime/driver
    // has already confirmed full ReBAR / CPU-visible L1 is unavailable (non-ReBAR 256 MB BAR); we still log the
    // probe HRESULT if it rejects CUSTOM(WC,L1), and refuse promotion if OPTIONS16 explicitly reported FALSE so
    // a 64 KB probe cannot accidentally slip inside a 256 MB non-ReBAR BAR aperture.
    D3D12_HEAP_PROPERTIES hpB{};
    hpB.Type = D3D12_HEAP_TYPE_CUSTOM;
    hpB.CPUPageProperty = D3D12_CPU_PAGE_PROPERTY_WRITE_COMBINE;
    hpB.MemoryPoolPreference = D3D12_MEMORY_POOL_L1;
    hpB.CreationNodeMask = 1;
    hpB.VisibleNodeMask = 1;

    const ProbeResult pB = RunLiveProbe(dev, hpB);
    if (!pB.ok) {
        ULOG("GPUUP: '%s' probe CUSTOM(WC,L1) failed at %s (hr=0x%08lX; OPTIONS16 hr=0x%08lX GPUUpload=%d) - staying 100%% passive",
             g_adapterName, pB.stage, static_cast<unsigned long>(pB.hr),
             static_cast<unsigned long>(hr16), o16GpuUpload ? 1 : 0);
        a3->Release();
        InterlockedExchange(&g_mode, static_cast<LONG>(Mode::Disabled));
        return Mode::Disabled;
    }

    if (o16Known && !o16GpuUpload) {
        ULOG("GPUUP: '%s' OPTIONS16 explicitly reported GPUUploadHeapSupported=0 (ReBAR off in BIOS/driver) - "
             "staying 100%% passive to avoid 256 MB BAR thrash",
             g_adapterName);
        a3->Release();
        InterlockedExchange(&g_mode, static_cast<LONG>(Mode::Disabled));
        return Mode::Disabled;
    }

    g_adapter = a3;  // keep AddRef'd for budget checks
    InterlockedExchange(&g_mode, static_cast<LONG>(Mode::CustomWriteCombineL1));
    ULOG("GPUUP: ACTIVE (%s) on '%s' (dedicated %.0f MB, budget %.0f MB, used %.0f MB, UMA=0, "
         "OPTIONS16 hr=0x%08lX, live 64 KB probe OK, cap=%llu MB)",
         ModeName(Mode::CustomWriteCombineL1), g_adapterName,
         static_cast<double>(ad.DedicatedVideoMemory) / static_cast<double>(kMB),
         static_cast<double>(vmi.Budget) / static_cast<double>(kMB),
         static_cast<double>(vmi.CurrentUsage) / static_cast<double>(kMB),
         static_cast<unsigned long>(hr16),
         static_cast<unsigned long long>(g_maxBytes / kMB));
    return Mode::CustomWriteCombineL1;
}

// ---- Promotion decision & property builder ---------------------------------------------------------------------
D3D12_HEAP_PROPERTIES MakePromotedProps(const D3D12_HEAP_PROPERTIES& orig, Mode mode) {
    D3D12_HEAP_PROPERTIES p = orig;
    if (mode == Mode::GpuUploadHeap) {
        p.Type = kHeapTypeGpuUpload;
        p.CPUPageProperty = D3D12_CPU_PAGE_PROPERTY_UNKNOWN;
        p.MemoryPoolPreference = D3D12_MEMORY_POOL_UNKNOWN;
    } else {
        p.Type = D3D12_HEAP_TYPE_CUSTOM;
        p.CPUPageProperty = D3D12_CPU_PAGE_PROPERTY_WRITE_COMBINE;
        p.MemoryPoolPreference = D3D12_MEMORY_POOL_L1;
    }
    return p;
}

bool LocalMemory(DXGI_QUERY_VIDEO_MEMORY_INFO& vmi) {
    IDXGIAdapter3* a3 = g_adapter;
    return a3 && SUCCEEDED(a3->QueryVideoMemoryInfo(0, DXGI_MEMORY_SEGMENT_GROUP_LOCAL, &vmi));
}

// A moved request failed, whatever the budget said: the card or its driver is out of room for these. The rest stays as the game asks.
void StopMoving() {
    if (InterlockedExchange(&g_stopped, 1) == 0) ULOG("GPUUP: a moved request failed - the game's requests stay as they are for the rest of this session");
}

bool CheckBudgetAndCap(uint64_t allocBytes) {
    if (allocBytes == 0 || g_stopped) return false;

    const uint64_t alreadyPromoted = static_cast<uint64_t>(InterlockedCompareExchange64(&g_promotedTotalBytes, 0, 0));
    if (allocBytes > g_maxBytes || alreadyPromoted + allocBytes > g_maxBytes) {
        InterlockedIncrement64(&g_skippedCap);
        InterlockedAdd64(&g_skippedCapBytes, static_cast<LONG64>(allocBytes));
        if (InterlockedCompareExchange(&g_capLogOnce, 1, 0) == 0) {
            ULOG("GPUUP: reached MaxMB cap (%llu MB; in use %.1f MB, next alloc %.2f MB) - UPLOAD allocations stay stock until some of it is freed",
                 static_cast<unsigned long long>(g_maxBytes / kMB),
                 static_cast<double>(alreadyPromoted) / static_cast<double>(kMB),
                 static_cast<double>(allocBytes) / static_cast<double>(kMB));
        }
        return false;
    }

    DXGI_QUERY_VIDEO_MEMORY_INFO vmi{};
    if (!LocalMemory(vmi)) {
        InterlockedIncrement64(&g_skippedBudget);
        return false;
    }

    const uint64_t limit = (vmi.Budget / 100ull) * kMaxBudgetPct;
    if (vmi.Budget < kMinVramBudgetBytes || vmi.CurrentUsage >= limit || allocBytes > (limit - vmi.CurrentUsage)) {
        InterlockedIncrement64(&g_skippedBudget);
        if (InterlockedIncrement(&g_budgetLogCount) <= 4) {
            ULOG("GPUUP: VRAM budget guard skipped %.2f MB UPLOAD promotion (local used %.0f / budget %.0f MB, 85%% limit %.0f MB)",
                 static_cast<double>(allocBytes) / static_cast<double>(kMB),
                 static_cast<double>(vmi.CurrentUsage) / static_cast<double>(kMB),
                 static_cast<double>(vmi.Budget) / static_cast<double>(kMB),
                 static_cast<double>(limit) / static_cast<double>(kMB));
        }
        return false;
    }
    return true;
}

const char* ResName(const D3D12_RESOURCE_DESC& d) { return d.Dimension == D3D12_RESOURCE_DIMENSION_BUFFER ? "Buffer" : "Texture"; }
uint64_t ResBytes(const D3D12_RESOURCE_DESC& d) {  // a texture: at 4 bytes a pixel, without its smaller levels
    return d.Dimension == D3D12_RESOURCE_DIMENSION_BUFFER ? d.Width : d.Width * d.Height * d.DepthOrArraySize * 4;
}

// ---- ID3D12Device vtable hooks (per-vtable template dispatch so up to 4 distinct vtables chain cleanly) --------
template <int Slot>
HRESULT STDMETHODCALLTYPE HkCreateHeap(ID3D12Device* dev, const D3D12_HEAP_DESC* pDesc, REFIID riid, void** ppvHeap) {
    const CreateHeapFn orig = g_vtables[Slot].origHeap;
    const Mode mode = static_cast<Mode>(g_mode);
    const Outer outer;

    if (t_inProbe || t_inFallback ||
        (mode != Mode::GpuUploadHeap && mode != Mode::CustomWriteCombineL1) ||
        !pDesc || !ppvHeap || pDesc->Properties.Type != D3D12_HEAP_TYPE_UPLOAD) {
        const HRESULT hr = orig(dev, pDesc, riid, ppvHeap);
        if (outer.first && FAILED(hr) && pDesc && !t_inProbe) startwatch::AllocFailed(dev, "CreateHeap", "stock", pDesc->SizeInBytes, pDesc->Properties.Type, pDesc->Flags, hr);
        return hr;
    }

    InterlockedIncrement64(&g_uploadHeapsSeen);
    const uint64_t allocBytes = pDesc->SizeInBytes;

    if (!CheckBudgetAndCap(allocBytes)) {
        const HRESULT hr = orig(dev, pDesc, riid, ppvHeap);
        if (outer.first && FAILED(hr)) startwatch::AllocFailed(dev, "CreateHeap", "stock", allocBytes, pDesc->Properties.Type, pDesc->Flags, hr);
        return hr;
    }
    DXGI_QUERY_VIDEO_MEMORY_INFO before{}, after{};
    const bool big = allocBytes >= kBigMove && LocalMemory(before);

    D3D12_HEAP_DESC promoted = *pDesc;
    promoted.Properties = MakePromotedProps(pDesc->Properties, mode);

    HRESULT hr = orig(dev, &promoted, riid, ppvHeap);
    if (SUCCEEDED(hr)) {
        InterlockedIncrement64(&g_promotedHeaps);
        InterlockedAdd64(&g_promotedHeapBytes, static_cast<LONG64>(allocBytes));
        CountWhileAlive(*ppvHeap, &g_promotedTotalBytes, static_cast<LONG64>(allocBytes));
        if (allocBytes >= 16ull * kMB) {
            ULOG("GPUUP: promoted UPLOAD heap %.1f MB (flags=0x%X) -> %s",
                 static_cast<double>(allocBytes) / static_cast<double>(kMB),
                 static_cast<unsigned>(pDesc->Flags), ModeName(mode));
        }
        if (big && LocalMemory(after)) startwatch::BigMove(allocBytes, after.Budget, before.CurrentUsage, after.CurrentUsage);
        return hr;
    }

    // Transparent fallback to stock D3D12_HEAP_TYPE_UPLOAD
    InterlockedIncrement64(&g_fallbacks);
    if (InterlockedIncrement(&g_fallbackLogCount) <= 8) {
        ULOG("GPUUP: promoted CreateHeap(%.2f MB, flags=0x%X) failed hr=0x%08lX -> falling back to stock UPLOAD",
             static_cast<double>(allocBytes) / static_cast<double>(kMB),
             static_cast<unsigned>(pDesc->Flags), static_cast<unsigned long>(hr));
    }
    if (outer.first) startwatch::AllocFailed(dev, "CreateHeap", "moved", allocBytes, promoted.Properties.Type, pDesc->Flags, hr);
    StopMoving();
    t_inFallback = true;
    hr = orig(dev, pDesc, riid, ppvHeap);
    t_inFallback = false;
    if (outer.first && FAILED(hr)) startwatch::AllocFailed(dev, "CreateHeap", "stock", allocBytes, pDesc->Properties.Type, pDesc->Flags, hr);
    if (SUCCEEDED(hr)) ULOG("GPUUP: the same heap as the game asked for it: made");
    return hr;
}

template <int Slot>
HRESULT STDMETHODCALLTYPE HkCreateCommitted(ID3D12Device* dev, const D3D12_HEAP_PROPERTIES* pHeapProps,
                                            D3D12_HEAP_FLAGS heapFlags, const D3D12_RESOURCE_DESC* pResDesc,
                                            D3D12_RESOURCE_STATES initialState,
                                            const D3D12_CLEAR_VALUE* pOptimizedClearValue,
                                            REFIID riidResource, void** ppvResource) {
    const CreateCommittedFn orig = g_vtables[Slot].origCommitted;
    const Mode mode = static_cast<Mode>(g_mode);
    const Outer outer;

    // Strictly buffers on D3D12_HEAP_TYPE_UPLOAD only; READBACK (3), DEFAULT (1), CUSTOM (4), and textures untouched.
    if (t_inProbe || t_inFallback ||
        (mode != Mode::GpuUploadHeap && mode != Mode::CustomWriteCombineL1) ||
        !pHeapProps || !pResDesc || !ppvResource ||
        pHeapProps->Type != D3D12_HEAP_TYPE_UPLOAD ||
        pResDesc->Dimension != D3D12_RESOURCE_DIMENSION_BUFFER ||
        pResDesc->Width == 0) {
        const HRESULT hr = orig(dev, pHeapProps, heapFlags, pResDesc, initialState, pOptimizedClearValue, riidResource, ppvResource);
        if (outer.first && FAILED(hr) && pHeapProps && pResDesc && !t_inProbe) startwatch::AllocFailed(dev, ResName(*pResDesc), "stock", ResBytes(*pResDesc), pHeapProps->Type, heapFlags, hr);
        return hr;
    }

    InterlockedIncrement64(&g_uploadComSeen);
    const uint64_t allocBytes = (pResDesc->Width + 65535ull) & ~65535ull;  // D3D12 64 KB buffer page granularity

    if (!CheckBudgetAndCap(allocBytes)) {
        const HRESULT hr = orig(dev, pHeapProps, heapFlags, pResDesc, initialState, pOptimizedClearValue, riidResource, ppvResource);
        if (outer.first && FAILED(hr)) startwatch::AllocFailed(dev, ResName(*pResDesc), "stock", allocBytes, pHeapProps->Type, heapFlags, hr);
        return hr;
    }

    const D3D12_HEAP_PROPERTIES promotedProps = MakePromotedProps(*pHeapProps, mode);
    HRESULT hr = orig(dev, &promotedProps, heapFlags, pResDesc, initialState, pOptimizedClearValue,
                      riidResource, ppvResource);
    if (SUCCEEDED(hr)) {
        InterlockedIncrement64(&g_promotedCom);
        InterlockedAdd64(&g_promotedComBytes, static_cast<LONG64>(allocBytes));
        CountWhileAlive(*ppvResource, &g_promotedTotalBytes, static_cast<LONG64>(allocBytes));
        return hr;
    }

    // Transparent fallback to stock D3D12_HEAP_TYPE_UPLOAD
    InterlockedIncrement64(&g_fallbacks);
    if (InterlockedIncrement(&g_fallbackLogCount) <= 8) {
        ULOG("GPUUP: promoted CreateCommittedResource(%.2f MB, flags=0x%X, state=0x%X) failed hr=0x%08lX -> falling back to stock UPLOAD",
             static_cast<double>(allocBytes) / static_cast<double>(kMB),
             static_cast<unsigned>(heapFlags), static_cast<unsigned>(initialState), static_cast<unsigned long>(hr));
    }
    if (outer.first) startwatch::AllocFailed(dev, ResName(*pResDesc), "moved", allocBytes, promotedProps.Type, heapFlags, hr);
    StopMoving();
    t_inFallback = true;
    hr = orig(dev, pHeapProps, heapFlags, pResDesc, initialState, pOptimizedClearValue, riidResource, ppvResource);
    t_inFallback = false;
    if (outer.first && FAILED(hr)) startwatch::AllocFailed(dev, ResName(*pResDesc), "stock", allocBytes, pHeapProps->Type, heapFlags, hr);
    if (SUCCEEDED(hr)) ULOG("GPUUP: the same buffer as the game asked for it: made");
    return hr;
}

CreateCommittedFn CommittedThunkFor(int slot) {
    switch (slot) {
        case 0: return &HkCreateCommitted<0>;
        case 1: return &HkCreateCommitted<1>;
        case 2: return &HkCreateCommitted<2>;
        case 3: return &HkCreateCommitted<3>;
        default: return nullptr;
    }
}

CreateHeapFn HeapThunkFor(int slot) {
    switch (slot) {
        case 0: return &HkCreateHeap<0>;
        case 1: return &HkCreateHeap<1>;
        case 2: return &HkCreateHeap<2>;
        case 3: return &HkCreateHeap<3>;
        default: return nullptr;
    }
}

// ---- D3D12CreateDevice IAT hook --------------------------------------------------------------------------------
HRESULT WINAPI HkCreateDevice(IUnknown* pAdapter, D3D_FEATURE_LEVEL minFL, REFIID riid, void** ppDevice) {
    const HRESULT hr = g_origCreateDevice(pAdapter, minFL, riid, ppDevice);
    if (ppDevice) startwatch::DeviceCreated(g_base, hr, g_log);  // without it: a question whether a device could be made
    if (SUCCEEDED(hr) && ppDevice && *ppDevice) {
        ID3D12Device* qiDev = nullptr;
        if (SUCCEEDED(static_cast<IUnknown*>(*ppDevice)->QueryInterface(__uuidof(ID3D12Device),
                                                                        reinterpret_cast<void**>(&qiDev))) &&
            qiDev) {
            HookDevice(qiDev);
            // If *ppDevice is a proxy / derived interface with a distinct vtable from qiDev, hook its vtable too.
            if (riid != __uuidof(IUnknown)) {
                void** vtRet = nullptr;
                void** vtQi = nullptr;
                if (ReadVtable(*ppDevice, &vtRet) && ReadVtable(qiDev, &vtQi) && vtRet != vtQi) {
                    HookDevice(static_cast<ID3D12Device*>(*ppDevice));
                }
            }
            qiDev->Release();
        }
    }
    return hr;
}

bool TryHookCreateDeviceIat() {
    AcquireSRWLockExclusive(&g_lock);
    if (g_iatHooked) {
        ReleaseSRWLockExclusive(&g_lock);
        return true;
    }
    uint8_t* base = g_base;
    size_t imageSize = g_imageSize;
    ReleaseSRWLockExclusive(&g_lock);

    if (!base) return false;

    // 1) Dynamic PE import scan (version-independent); fallback to v2.02 Grva(0x38E2E18)
    void** slot = FindCreateDeviceIatSlotPe(base, imageSize);
    const char* how = "PE import scan";
    if (!slot) {
        const uint32_t rva = Grva(kRvaIatCreateDevice);
        if (rva && (imageSize == 0 || static_cast<size_t>(rva) + sizeof(void*) <= imageSize)) {
            slot = reinterpret_cast<void**>(base + rva);
            how = "Grva(0x38E2E18)";
        }
    }
    if (!slot) return false;

    // Wait until SteamStub / Windows loader has resolved the IAT slot to a real module address
    void* cur = nullptr;
    if (!SafeReadPtr(slot, &cur) || !cur) return false;
    HMODULE mod = nullptr;
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                            reinterpret_cast<LPCWSTR>(cur), &mod) ||
        !mod) {
        return false;
    }

    char modName[MAX_PATH] = "?";
    wchar_t wpath[MAX_PATH] = {};
    if (GetModuleFileNameW(mod, wpath, MAX_PATH) > 0) {
        const wchar_t* slash = wcsrchr(wpath, L'\\');
        WideCharToMultiByte(CP_UTF8, 0, slash ? slash + 1 : wpath, -1, modName, sizeof(modName), nullptr, nullptr);
    }

    AcquireSRWLockExclusive(&g_lock);
    if (g_iatHooked) {
        ReleaseSRWLockExclusive(&g_lock);
        return true;
    }
    const bool ok = PatchPointerSlot(slot, reinterpret_cast<void*>(&HkCreateDevice),
                                     reinterpret_cast<void**>(&g_origCreateDevice));
    if (ok) g_iatHooked = true;
    ReleaseSRWLockExclusive(&g_lock);

    if (ok) {
        void* existingDev = nullptr;
        const bool late = ReadEngineDevice(base, imageSize, &existingDev);
        ULOG("GPUUP: D3D12CreateDevice IAT hooked via %s (RVA 0x%llX, import from %s)%s",
             how, static_cast<unsigned long long>(reinterpret_cast<uintptr_t>(slot) - reinterpret_cast<uintptr_t>(base)),
             modName, late ? " [device already existed - catching late allocations]" : "");
        if (late && existingDev) {
            ID3D12Device* d = nullptr;
            if (SUCCEEDED(static_cast<IUnknown*>(existingDev)->QueryInterface(__uuidof(ID3D12Device),
                                                                              reinterpret_cast<void**>(&d))) &&
                d) {
                HookDevice(d);
                d->Release();
            }
        }
    }
    return ok;
}

DWORD WINAPI BootWatcherThread(void*) {
    // Poll every 1 ms for up to 60 s until the IAT resolves or the engine device appears.
    bool iatLogged = g_iatHooked;
    for (int i = 0; i < 60000; ++i) {
        if (!iatLogged && TryHookCreateDeviceIat()) {
            iatLogged = true;
            // Once IAT is hooked and device isn't created yet, our HkCreateDevice will fire synchronously
            // inside D3D12CreateDevice before any boot heap is created; exit watcher once a device is hooked
            // or after IAT is in place.
            return 0;
        }
        void* rawDev = nullptr;
        if (ReadEngineDevice(g_base, g_imageSize, &rawDev) && rawDev) {
            ID3D12Device* d = nullptr;
            if (SUCCEEDED(static_cast<IUnknown*>(rawDev)->QueryInterface(__uuidof(ID3D12Device),
                                                                         reinterpret_cast<void**>(&d))) &&
                d) {
                HookDevice(d);
                d->Release();
            }
            return 0;
        }
        Sleep(1);
    }
    if (!iatLogged && g_numVtables == 0) {
        ULOG("GPUUP: boot watcher timed out without seeing D3D12CreateDevice IAT or engine device");
    }
    return 0;
}

}  // namespace

void Init(bool enable, int maxMb, LogFn log) {
    AcquireSRWLockExclusive(&g_lock);
    g_log = log;
    g_enabled = enable;
    g_autoCap = maxMb <= 0;
    const int clampedMb = g_autoCap ? kDefaultMaxMB : std::clamp(maxMb, kMinMaxMB, kMaxMaxMB);
    g_maxBytes = static_cast<uint64_t>(clampedMb) * kMB;
    ReleaseSRWLockExclusive(&g_lock);

    if (g_enabled) {
        if (g_autoCap) ULOG("GPUUP: enabled ([Patches] GpuUploadHeap = 1, MaxMB = auto)");
        else ULOG("GPUUP: enabled ([Patches] GpuUploadHeap = 1, MaxMB = %d)", clampedMb);
    }
}

void HookDevice(ID3D12Device* dev) {
    if (!dev) return;

    void** vt = nullptr;
    if (!ReadVtable(dev, &vt)) return;

    AcquireSRWLockExclusive(&g_lock);

    // 1) Probe once on the first discrete device BEFORE patching its vtable (zero recursion).
    // Not a card for it, or switched off: the same hooks, which then only note requests that fail.
    const Mode mode = g_enabled ? ProbeDeviceLocked(dev) : Mode::Disabled;

    // 2) Idempotency: check if this vtable is already hooked.
    for (int i = 0; i < g_numVtables; ++i) {
        if (g_vtables[i].vt == vt) {
            ReleaseSRWLockExclusive(&g_lock);
            return;
        }
    }
    if (g_numVtables >= kMaxHookedVtables) {
        ReleaseSRWLockExclusive(&g_lock);
        ULOG("GPUUP: max hooked vtable count (%d) reached - skipping vtable %p", kMaxHookedVtables,
             static_cast<void*>(vt));
        return;
    }

    const int slot = g_numVtables;
    CreateCommittedFn comThunk = CommittedThunkFor(slot);
    CreateHeapFn heapThunk = HeapThunkFor(slot);

    codepatch::PageUnlock page(&vt[kSlotCreateCommittedResource], 2 * sizeof(void*), PAGE_READWRITE);
    if (!page) {
        const DWORD err = GetLastError();
        ReleaseSRWLockExclusive(&g_lock);
        ULOG("GPUUP: VirtualProtect on ID3D12Device vtable %p failed (%lu)", static_cast<void*>(vt), err);
        return;
    }

    g_vtables[slot].vt = vt;
    g_vtables[slot].origCommitted = reinterpret_cast<CreateCommittedFn>(vt[kSlotCreateCommittedResource]);
    g_vtables[slot].origHeap = reinterpret_cast<CreateHeapFn>(vt[kSlotCreateHeap]);
    g_numVtables = slot + 1;
    MemoryBarrier();

    InterlockedExchangePointer(&vt[kSlotCreateCommittedResource], reinterpret_cast<void*>(comThunk));
    InterlockedExchangePointer(&vt[kSlotCreateHeap], reinterpret_cast<void*>(heapThunk));

    page.Close();

    ReleaseSRWLockExclusive(&g_lock);

    ULOG("GPUUP: hooked ID3D12Device %p (vtable %p, slot %d: CreateCommittedResource[27] + CreateHeap[28]) -> %s",
         static_cast<void*>(dev), static_cast<void*>(vt), slot, ModeName(mode));
}

void BootInit(uint8_t* base, size_t imageSize) {
    if (!base) return;

    if (DetectWine()) {
        AcquireSRWLockExclusive(&g_lock);
        const bool first = !g_bootStarted;
        g_bootStarted = true;
        if (first) InterlockedExchange(&g_mode, static_cast<LONG>(Mode::Disabled));
        ReleaseSRWLockExclusive(&g_lock);
        if (first) {
            ULOG("GPUUP: Wine/Proton detected - boot hook skipped (vkd3d-proton manages UPLOAD heap placement)");
        }
        return;
    }

    AcquireSRWLockExclusive(&g_lock);
    if (g_bootStarted) {
        ReleaseSRWLockExclusive(&g_lock);
        return;
    }
    g_base = base;
    g_imageSize = imageSize;
    g_bootStarted = true;
    ReleaseSRWLockExclusive(&g_lock);

    // Try synchronously right away (zero delay if SteamStub already resolved the IAT)
    if (TryHookCreateDeviceIat()) return;

    // Otherwise poll every 1 ms at ABOVE_NORMAL priority until the IAT resolves before D3D12CreateDevice runs
    if (HANDLE h = CreateThread(nullptr, 0, BootWatcherThread, nullptr, 0, nullptr)) {
        SetThreadPriority(h, THREAD_PRIORITY_ABOVE_NORMAL);
        CloseHandle(h);
    }
}

void LogStats() {
    if (!g_enabled) return;
    const Mode mode = static_cast<Mode>(g_mode);
    const LONG64 hProm = InterlockedCompareExchange64(&g_promotedHeaps, 0, 0);
    const LONG64 hSeen = InterlockedCompareExchange64(&g_uploadHeapsSeen, 0, 0);
    const LONG64 hBytes = InterlockedCompareExchange64(&g_promotedHeapBytes, 0, 0);
    const LONG64 cProm = InterlockedCompareExchange64(&g_promotedCom, 0, 0);
    const LONG64 cSeen = InterlockedCompareExchange64(&g_uploadComSeen, 0, 0);
    const LONG64 cBytes = InterlockedCompareExchange64(&g_promotedComBytes, 0, 0);
    const LONG64 skipCap = InterlockedCompareExchange64(&g_skippedCap, 0, 0);
    const LONG64 skipCapBytes = InterlockedCompareExchange64(&g_skippedCapBytes, 0, 0);
    const LONG64 skipBud = InterlockedCompareExchange64(&g_skippedBudget, 0, 0);
    const LONG64 fb = InterlockedCompareExchange64(&g_fallbacks, 0, 0);

    double localUsedMb = -1.0, localBudgetMb = 0.0, nonLocalUsedMb = -1.0;
    if (IDXGIAdapter3* a3 = g_adapter) {
        DXGI_QUERY_VIDEO_MEMORY_INFO lv{}, nv{};
        if (SUCCEEDED(a3->QueryVideoMemoryInfo(0, DXGI_MEMORY_SEGMENT_GROUP_LOCAL, &lv))) {
            localUsedMb = static_cast<double>(lv.CurrentUsage) / static_cast<double>(kMB);
            localBudgetMb = static_cast<double>(lv.Budget) / static_cast<double>(kMB);
        }
        if (SUCCEEDED(a3->QueryVideoMemoryInfo(0, DXGI_MEMORY_SEGMENT_GROUP_NON_LOCAL, &nv))) {
            nonLocalUsedMb = static_cast<double>(nv.CurrentUsage) / static_cast<double>(kMB);
        }
    }

    ULOG("stats gpuup: mode=%s | heaps %lld/%lld (%.1f MB) committed %lld/%lld (%.1f MB) in use now %.1f of %llu MB | "
         "skip cap=%lld (%.1f MB) budget=%lld fallback=%lld | VRAM local %.0f/%.0f MB non-local %.0f MB",
         ModeName(mode), static_cast<long long>(hProm), static_cast<long long>(hSeen),
         static_cast<double>(hBytes) / static_cast<double>(kMB),
         static_cast<long long>(cProm), static_cast<long long>(cSeen),
         static_cast<double>(cBytes) / static_cast<double>(kMB),
         static_cast<double>(InterlockedCompareExchange64(&g_promotedTotalBytes, 0, 0)) / static_cast<double>(kMB),
         static_cast<unsigned long long>(g_maxBytes / kMB),
         static_cast<long long>(skipCap),
         static_cast<double>(skipCapBytes) / static_cast<double>(kMB),
         static_cast<long long>(skipBud), static_cast<long long>(fb),
         localUsedMb, localBudgetMb, nonLocalUsedMb);
}

}  // namespace gpu_uploadheap
