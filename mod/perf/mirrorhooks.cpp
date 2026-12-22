// mirrorhooks.cpp - see mirrorhooks.h.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <intrin.h>
#include <d3d12.h>
#include <dxgi1_4.h>

#include "mirrorhooks.h"
#include "scenemirror.h"
#include "upmirror.h"
#include "../n3engine/src/core_api.h"
#include "../shared/abi/pso_abi.h"
#include "../shared/freeze_guard.h"
#pragma intrinsic(_ReturnAddress)

namespace mirrorhooks {
namespace {

lever::LogFn g_log = nullptr;

const Nioh3CoreApi* Core() {
    HMODULE m = GetModuleHandleW(L"Core.dll");
    auto get = m ? reinterpret_cast<Nioh3Core_GetApi_t>(GetProcAddress(m, "Nioh3Core_GetApi")) : nullptr;
    return get ? get(NIOH3_CORE_API_VERSION) : nullptr;
}
SRWLOCK g_lock = SRWLOCK_INIT;
ID3D12Device* g_dev = nullptr;   // the hooked device (process lifetime)
bool g_uma = false;
bool g_gpuUploadHeap = false;    // D3D12_OPTIONS16.GPUUploadHeapSupported (ReBAR exposed to D3D12)

using CbvFn = void(STDMETHODCALLTYPE*)(ID3D12Device*, const D3D12_CONSTANT_BUFFER_VIEW_DESC*, D3D12_CPU_DESCRIPTOR_HANDLE);
using CommittedFn = HRESULT(STDMETHODCALLTYPE*)(ID3D12Device*, const D3D12_HEAP_PROPERTIES*, D3D12_HEAP_FLAGS, const D3D12_RESOURCE_DESC*,
                                                D3D12_RESOURCE_STATES, const D3D12_CLEAR_VALUE*, REFIID, void**);
using HeapFn = HRESULT(STDMETHODCALLTYPE*)(ID3D12Device*, const D3D12_HEAP_DESC*, REFIID, void**);
using PlacedFn = HRESULT(STDMETHODCALLTYPE*)(ID3D12Device*, ID3D12Heap*, UINT64, const D3D12_RESOURCE_DESC*, D3D12_RESOURCE_STATES,
                                             const D3D12_CLEAR_VALUE*, REFIID, void**);
CbvFn o_cbv = nullptr;
scenemirror::SrvFn o_srv = nullptr;
CommittedFn o_com = nullptr;
HeapFn o_heap = nullptr;
PlacedFn o_pl = nullptr;

// ---- GPU address ranges of system-memory buffers (scenemirror's test) ----
// One range per system-memory heap (heap base = placed buffer's address - its offset) and the latest committed buffers. Read
// lock-free from the SRV hook.
struct Range { volatile uint64_t lo, hi; };
constexpr int kHeaps = 64, kCommitted = 64;
Range g_heaps[kHeaps], g_com[kCommitted];
volatile LONG g_nHeaps = 0, g_comNext = 0;

void AddHeap(uint64_t lo, uint64_t hi) {
    AcquireSRWLockExclusive(&g_lock);
    LONG i = 0;
    while (i < g_nHeaps && g_heaps[i].lo != lo) ++i;
    if (i < g_nHeaps) {
        if (hi > g_heaps[i].hi) g_heaps[i].hi = hi;
    } else if (i < kHeaps) {
        g_heaps[i].lo = lo;
        g_heaps[i].hi = hi;
        MemoryBarrier();
        InterlockedIncrement(&g_nHeaps);
    }
    ReleaseSRWLockExclusive(&g_lock);
}
void AddCommitted(uint64_t lo, uint64_t hi) {
    Range& r = g_com[(InterlockedIncrement(&g_comNext) - 1) % kCommitted];
    r.hi = 0;
    r.lo = lo;
    r.hi = hi;
}
bool InSys(uint64_t va) {
    if (!va) return false;
    const LONG n = g_nHeaps;
    for (LONG i = 0; i < n; ++i)
        if (va >= g_heaps[i].lo && va < g_heaps[i].hi) return true;
    for (const Range& r : g_com)
        if (va >= r.lo && va < r.hi) return true;
    return false;
}

// system memory on a discrete GPU: UPLOAD / READBACK, or CUSTOM with MemoryPoolPreference L0
bool SysPool(const D3D12_HEAP_PROPERTIES& h) {
    return h.Type == D3D12_HEAP_TYPE_UPLOAD || h.Type == D3D12_HEAP_TYPE_READBACK ||
           (h.Type == D3D12_HEAP_TYPE_CUSTOM && h.MemoryPoolPreference == D3D12_MEMORY_POOL_L0);
}
bool IsBuffer(const D3D12_RESOURCE_DESC* d) { return d && d->Dimension == D3D12_RESOURCE_DIMENSION_BUFFER; }
uint64_t VaOf(void** out) { return static_cast<ID3D12Resource*>(*out)->GetGPUVirtualAddress(); }

// ---- hooks ----
thread_local uint64_t t_source = 0;  // != 0: a view creation of this thread is being redirected; the game's own address
void STDMETHODCALLTYPE HkCbv(ID3D12Device* d, const D3D12_CONSTANT_BUFFER_VIEW_DESC* desc, D3D12_CPU_DESCRIPTOR_HANDLE h) {
    D3D12_CONSTANT_BUFFER_VIEW_DESC alt;  // per-draw constants -> the VRAM mirror ring (upmirror.cpp, by the game's call site)
    if (!upmirror::RedirectCbv(d, desc, &alt, _ReturnAddress())) {
        o_cbv(d, desc, h);
        return;
    }
    t_source = desc->BufferLocation;
    o_cbv(d, &alt, h);
    t_source = 0;
}
void STDMETHODCALLTYPE HkSrv(ID3D12Device* d, ID3D12Resource* r, const D3D12_SHADER_RESOURCE_VIEW_DESC* desc,
                             D3D12_CPU_DESCRIPTOR_HANDLE h) {
    ID3D12Resource* use = r;  // buffer views inside a mirrored meshlet scene buffer go to its VRAM twin
    scenemirror::OnSrv(d, r, desc, h, &use);
    if (use == r) {
        o_srv(d, r, desc, h);
        return;
    }
    t_source = r->GetGPUVirtualAddress();
    o_srv(d, use, desc, h);
    t_source = 0;
}
HRESULT STDMETHODCALLTYPE HkHeap(ID3D12Device* d, const D3D12_HEAP_DESC* desc, REFIID r, void** out) {
    const HRESULT hr = o_heap(d, desc, r, out);
    if (SUCCEEDED(hr) && desc && out) upmirror::OnHeap(d, static_cast<ID3D12Heap*>(*out), *desc);
    return hr;
}
HRESULT STDMETHODCALLTYPE HkCommitted(ID3D12Device* d, const D3D12_HEAP_PROPERTIES* hp, D3D12_HEAP_FLAGS f, const D3D12_RESOURCE_DESC* rd,
                                      D3D12_RESOURCE_STATES st, const D3D12_CLEAR_VALUE* cv, REFIID r, void** out) {
    if (hp) upmirror::OnHeapType((int)hp->Type);
    const HRESULT hr = o_com(d, hp, f, rd, st, cv, r, out);
    if (SUCCEEDED(hr) && hp && out && IsBuffer(rd) && SysPool(*hp)) {
        const uint64_t va = VaOf(out);
        AddCommitted(va, va + rd->Width);
    }
    return hr;
}
HRESULT STDMETHODCALLTYPE HkPlaced(ID3D12Device* d, ID3D12Heap* heap, UINT64 off, const D3D12_RESOURCE_DESC* rd, D3D12_RESOURCE_STATES st,
                                   const D3D12_CLEAR_VALUE* cv, REFIID r, void** out) {
    const HRESULT hr = o_pl(d, heap, off, rd, st, cv, r, out);
    if (SUCCEEDED(hr) && heap && out && IsBuffer(rd)) {
        const D3D12_HEAP_DESC hd = heap->GetDesc();
        const uint64_t va = SysPool(hd.Properties) ? VaOf(out) : 0;
        if (va >= off && va) AddHeap(va - off, va - off + hd.SizeInBytes);
    }
    return hr;
}

template <class Fn>
bool Patch(void** vt, int slot, Fn hook, Fn* orig) {
    codepatch::PageUnlock page(&vt[slot], sizeof(void*), PAGE_READWRITE);
    if (!page) return false;
    *orig = reinterpret_cast<Fn>(vt[slot]);
    MemoryBarrier();
    InterlockedExchangePointer(&vt[slot], reinterpret_cast<void*>(hook));
    page.Close();
    return true;
}

void ReadCaps(ID3D12Device* d) {
    struct { BOOL dynDepthBias, gpuUploadHeap; } o16{};  // D3D12_FEATURE_D3D12_OPTIONS16 (45): raw, so an older SDK builds
    D3D12_FEATURE_DATA_ARCHITECTURE arch{};
    g_gpuUploadHeap = SUCCEEDED(d->CheckFeatureSupport((D3D12_FEATURE)45, &o16, sizeof o16)) && o16.gpuUploadHeap;
    g_uma = SUCCEEDED(d->CheckFeatureSupport(D3D12_FEATURE_ARCHITECTURE, &arch, sizeof arch)) && arch.UMA;
}

// Pso tool: a device the engine created. The first one is the game's.
void OnDevice(void*, void* device) {
    static volatile LONG once = 0;
    if (!device || InterlockedExchange(&once, 1)) return;
    auto* d = static_cast<ID3D12Device*>(device);
    void** vt = *reinterpret_cast<void***>(d);
    const bool ok = Patch(vt, 27, &HkCommitted, &o_com) && Patch(vt, 28, &HkHeap, &o_heap) && Patch(vt, 29, &HkPlaced, &o_pl) &&
                    Patch(vt, 17, &HkCbv, &o_cbv) && Patch(vt, 18, &HkSrv, &o_srv);
    if (ok) {
        scenemirror::SetSrvOriginal(o_srv);  // its own rewrites must not come back into OnSrv
        scenemirror::SetSysVaTest(&InSys);
    }
    ReadCaps(d);
    g_dev = d;
    g_log("MIRROR: device hooks for CbvMirror / SceneBufMirror %s; ReBAR upload heaps %s, UMA %s", ok ? "installed" : "FAILED",
          g_gpuUploadHeap ? "yes" : "no", g_uma ? "yes" : "no");
}

// DXGI non-local usage (MB) of the game's adapter; the adapter is found once and kept.
bool NonLocalUsedMB(double* mb) {
    static IDXGIAdapter3* adapter = nullptr;
    static bool tried = false;
    if (!tried) {
        tried = true;
        wchar_t path[MAX_PATH];
        const UINT n = GetSystemDirectoryW(path, MAX_PATH);  // the system dxgi.dll, never a proxy in the game folder
        if (!n || n + 10 >= MAX_PATH || wcscat_s(path, L"\\dxgi.dll")) return false;
        HMODULE m = LoadLibraryW(path);
        auto create = m ? reinterpret_cast<HRESULT(WINAPI*)(REFIID, void**)>(GetProcAddress(m, "CreateDXGIFactory1")) : nullptr;
        IDXGIFactory4* f = nullptr;
        if (create && SUCCEEDED(create(IID_PPV_ARGS(&f))) && f) {
            if (FAILED(f->EnumAdapterByLuid(g_dev->GetAdapterLuid(), IID_PPV_ARGS(&adapter)))) adapter = nullptr;
            f->Release();
        }
        if (!adapter) g_log("MIRROR: the game's graphics adapter was not found - CbvMirror's auto mode stays off");
    }
    DXGI_QUERY_VIDEO_MEMORY_INFO i{};
    if (!adapter || FAILED(adapter->QueryVideoMemoryInfo(0, DXGI_MEMORY_SEGMENT_GROUP_NON_LOCAL, &i))) return false;
    *mb = (double)i.CurrentUsage / 1048576.0;
    return true;
}

}  // namespace

void Boot(uintptr_t base, const wchar_t* iniPath, lever::LogFn log) {
    g_log = log;
    upmirror::StartInfo ui;
    ui.log = log;
    ui.iniPath = iniPath;
    ui.base = base;
    upmirror::Start(ui);
    scenemirror::Configure(iniPath, log);
    if (!upmirror::Wanted() && !scenemirror::Wanted()) return;
    const Nioh3CoreApi* core = Core();
    const auto* t = static_cast<const N3PsoApi*>(N3SvcGet(core, N3_PSO_SVC, N3_PSO_VERSION));
    if (t && core->svc_acquire) core->svc_acquire(N3_PSO_SVC, "EngineFix");
    if (!t || t->on_device(&OnDevice, nullptr, "EngineFix") <= 0)
        log("MIRROR: the Pso tool is not loaded (Mods\\Tools\\Pso) - CbvMirror / SceneBufMirror do nothing this session");
}

bool ViewSource(uint64_t* va) {
    if (!t_source) return false;
    *va = t_source;
    return true;
}

void Tick1s() {
    if (!g_dev || !upmirror::Wanted()) return;
    double used = 0;
    if (NonLocalUsedMB(&used)) upmirror::SetAuto(used, g_uma, g_gpuUploadHeap);
    static int t30 = 0;
    if (++t30 % 30 == 0) upmirror::LogLine();
}

}  // namespace mirrorhooks
