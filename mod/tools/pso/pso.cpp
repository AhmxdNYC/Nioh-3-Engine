// Nioh3Pso.dll - the Pso tool (hidden, Mods\Tools\Pso; service "pso", shared/abi/pso_abi.h; audit crossmod #1 / #3).
// One owner for the D3D12 pipeline-state hooks that Nioh3FpsShaders, Nioh3ColorFilters and EngineFix all build on:
//   * the D3D12CreateDevice import slot of Nioh3.exe (sl.interposer.dll or d3d12.dll; by name, or by the bound address for an
//     ordinal import): every device the engine creates is hooked the moment it exists;
//   * the device's CreateGraphicsPipelineState / CreateComputePipelineState / CreatePipelineState / CreatePipelineLibrary and the
//     library's LoadGraphicsPipeline / LoadComputePipeline / LoadPipeline: one rewriter (ShaderSwap), the PSO -> shader-set map,
//     then every observer;
//   * the command lists' SetPipelineState / Reset / ClearState (DIRECT and COMPUTE vtables): the bind map (twins).
// Safety: game memory is read under __try only; every failure path calls the original with the caller's own arguments; a planned
// create the runtime refuses is created again from the game's desc; nested calls (a Streamline proxy forwarding to the hooked
// device, a twin create) pass straight through. Nothing in Nioh3.exe's code is touched (no game patterns, any build).
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <d3d12.h>
#include <intrin.h>
#include <tlhelp32.h>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <string>
#include <unordered_map>

#include "../../n3engine/src/core_api.h"
#include "../../shared/start_line.h"
#include "../../shared/abi/pso_abi.h"
#include "../../common/d3dpso.h"
#include "../../common/listowner.h"
#include "../../common/pso_key_calc.h"
#include "../../shared/codepatch.h"
#include "pso_calc.h"
#include "pso_switch.h"
#include "../../shared/n3abort.h"

namespace {

using psokey::Key;
using psokey::BlobInfo;
using d3dpso::kIID_Device;
using d3dpso::kIID_Device1;
using d3dpso::kIID_Device2;
using d3dpso::kIID_Library1;
using d3dpso::kIID_Pso;

const Nioh3CoreApi* g_core = nullptr;

void Log(int level, const char* fmt, ...) {
    if (!g_core || !g_core->log) return;
    char b[700];
    va_list a;
    va_start(a, fmt);
    vsnprintf(b, sizeof b, fmt, a);
    va_end(a);
    g_core->log("Pso", level, "%s", b);
}
#define LOG(...) Log(N3_LOG_INFO, __VA_ARGS__)
#define WRN(...) Log(N3_LOG_WARN, __VA_ARGS__)

// ---- vtable slots (single-inheritance COM order; d3d12.h 10.0.22621) ------------------------------------------------------
// ID3D12Object 0..6 (IUnknown 0..2), ID3D12Device 7..43, ID3D12Device1 44..46, ID3D12Device2 47.
constexpr int kSlotCreateGraphics = 10;         // ID3D12Device::CreateGraphicsPipelineState
constexpr int kSlotCreateCompute = 11;          // ID3D12Device::CreateComputePipelineState
constexpr int kSlotCreatePipelineLibrary = 44;  // ID3D12Device1::CreatePipelineLibrary
constexpr int kSlotCreatePipelineState = 47;    // ID3D12Device2::CreatePipelineState
// ID3D12PipelineLibrary: LoadGraphicsPipeline 9, LoadComputePipeline 10; ID3D12PipelineLibrary1::LoadPipeline 13.
constexpr int kSlotLoadGraphics = 9;
constexpr int kSlotLoadCompute = 10;
constexpr int kSlotLoadPipeline = 13;
// ID3D12GraphicsCommandList: Reset 10, ClearState 11, SetPipelineState 25.
constexpr int kSlotListReset = 10;
constexpr int kSlotListClearState = 11;
constexpr int kSlotListSetPso = 25;
constexpr int kMaxSets = 4;

using CreateGfxFn = HRESULT(STDMETHODCALLTYPE*)(ID3D12Device*, const D3D12_GRAPHICS_PIPELINE_STATE_DESC*, REFIID, void**);
using CreateCsFn = HRESULT(STDMETHODCALLTYPE*)(ID3D12Device*, const D3D12_COMPUTE_PIPELINE_STATE_DESC*, REFIID, void**);
using CreateStreamFn = HRESULT(STDMETHODCALLTYPE*)(ID3D12Device*, const D3D12_PIPELINE_STATE_STREAM_DESC*, REFIID, void**);
using CreateLibFn = HRESULT(STDMETHODCALLTYPE*)(ID3D12Device*, const void*, SIZE_T, REFIID, void**);
using LoadGfxFn = HRESULT(STDMETHODCALLTYPE*)(ID3D12PipelineLibrary*, LPCWSTR, const D3D12_GRAPHICS_PIPELINE_STATE_DESC*, REFIID, void**);
using LoadCsFn = HRESULT(STDMETHODCALLTYPE*)(ID3D12PipelineLibrary*, LPCWSTR, const D3D12_COMPUTE_PIPELINE_STATE_DESC*, REFIID, void**);
using LoadStreamFn = HRESULT(STDMETHODCALLTYPE*)(ID3D12PipelineLibrary*, LPCWSTR, const D3D12_PIPELINE_STATE_STREAM_DESC*, REFIID, void**);
using CreateDeviceFn = HRESULT(WINAPI*)(IUnknown*, D3D_FEATURE_LEVEL, REFIID, void**);
using ListResetFn = HRESULT(STDMETHODCALLTYPE*)(void*, void*, void*);
using ListClearFn = void(STDMETHODCALLTYPE*)(void*, void*);
using ListSetPsoFn = void(STDMETHODCALLTYPE*)(void*, void*);

thread_local int t_depth = 0;
struct Depth {  // raised around every call into the runtime: nested hooks pass through
    Depth() { ++t_depth; }
    ~Depth() { --t_depth; }
};

bool SafeCopy(void* dst, const void* src, size_t n) {
    __try {
        memcpy(dst, src, n);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
bool SafeReadBlob(const void* p, SIZE_T len, BlobInfo* out) {
    __try {
        return psokey::ParseBlob(static_cast<const uint8_t*>(p), (size_t)len, *out);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

std::string ModuleOf(const void* p) {
    HMODULE m = nullptr;
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, static_cast<LPCWSTR>(p), &m) || !m)
        return "heap";
    char path[MAX_PATH] = {};
    GetModuleFileNameA(m, path, MAX_PATH);
    const char* s = strrchr(path, '\\');
    return s ? s + 1 : path;
}

// Core's hook ledger: claim each slot before writing it (README-tools.md). No v4 Core: nobody else can claim, patch as before.
bool Claim(const void* slot, const char* what) {
    if (!NIOH3_CORE_HAS_V4(g_core) || !g_core->hook_claim) return true;
    if (g_core->hook_claim((uintptr_t)slot, (uint32_t)sizeof(void*), "Pso")) return true;
    const char* o = g_core->hook_owner ? g_core->hook_owner((uintptr_t)slot) : nullptr;
    WRN("%s slot %p is held by %s; not hooked", what, slot, o ? o : "another owner");
    return false;
}

bool Patch(void** slot, void* hook, void** orig, const char* what) {
    if (!Claim(slot, what)) return false;
    codepatch::PageUnlock page(slot, sizeof(void*), PAGE_READWRITE);
    if (!page) return false;
    *orig = *slot;  // published before the slot so the hook never sees a null original
    MemoryBarrier();
    InterlockedExchangePointer(slot, hook);
    page.Close();
    return true;
}

// ---- registrations ----------------------------------------------------------------------------------------------------------
SRWLOCK g_regLock = SRWLOCK_INIT;
constexpr int kObsMax = 16, kDevFnMax = 8;
struct Obs {
    int order;
    N3PsoObserverFn fn;
    void* ctx;
    char owner[16];
};
Obs g_obs[kObsMax];
volatile LONG g_obsN = 0;  // entries are written before the count; readers copy the list
N3PsoRewriter g_rw{};
volatile LONG g_rwSet = 0;
char g_rwOwner[16] = "";
struct DevFn {
    N3PsoDeviceFn fn;
    void* ctx;
};
DevFn g_devFn[kDevFnMax];
volatile LONG g_devFnN = 0;
void* volatile g_lastDevice = nullptr;  // the engine's device; no reference, DeviceGone clears it when the device dies

volatile LONG g_state = N3PSO_STATE_OFF;
volatile LONG g_armed = 0;      // import hook armed (or tried)
volatile LONG g_wantDev = 0;    // device vtables wanted (observers / rewriter / tracking)
volatile LONG g_late = 0;
SRWLOCK g_installLock = SRWLOCK_INIT;

struct Counters {
    volatile LONG64 graphics, compute, stream, libLoads, rewritten, refused;
};
Counters g_c = {};

// ---- PSO -> shader set (lock-free reads) --------------------------------------------------------------------------------------
constexpr int kTrkStages = 6;
constexpr uint32_t kMaxTrkSets = 32768, kPsoTab = 1u << 17;
struct SetRec {
    uint8_t n = 0;
    uint8_t st[kTrkStages] = {};
    Key k[kTrkStages];
};
SetRec* g_sets = nullptr;   // [kMaxTrkSets]; records are immutable once published
volatile LONG g_setN = 1;   // 0 = unknown PSO
std::unordered_map<uint64_t, uint32_t> g_setIdx;
SRWLOCK g_trkLock = SRWLOCK_INIT;
struct PsoEnt {
    volatile uintptr_t p;
    volatile uint32_t id;
};
PsoEnt* g_psoTab = nullptr;  // [kPsoTab]; id is written before p
volatile LONG g_track = 0;

struct Trk {
    int n = 0;
    uint8_t st[kTrkStages];
    Key k[kTrkStages];
};
void TrkAddBc(Trk& t, const D3D12_SHADER_BYTECODE& bc) {
    if (!bc.pShaderBytecode || bc.BytecodeLength < 32 || t.n >= kTrkStages) return;
    BlobInfo bi;
    if (!SafeReadBlob(bc.pShaderBytecode, bc.BytecodeLength, &bi)) return;
    t.st[t.n] = (uint8_t)bi.stage;
    t.k[t.n] = bi.key;
    ++t.n;
}
// The shaders of the game's desc, in desc order (gfx VS PS DS HS GS; stream: subobject order).
void TrkDesc(uint32_t kind, const void* desc, Trk& t) {
    t.n = 0;
    if (kind == N3PSO_GFX) {
        D3D12_GRAPHICS_PIPELINE_STATE_DESC d;
        if (!SafeCopy(&d, desc, sizeof d)) return;
        for (const D3D12_SHADER_BYTECODE* s : {&d.VS, &d.PS, &d.DS, &d.HS, &d.GS}) TrkAddBc(t, *s);
    } else if (kind == N3PSO_CS) {
        D3D12_COMPUTE_PIPELINE_STATE_DESC d;
        if (!SafeCopy(&d, desc, sizeof d)) return;
        TrkAddBc(t, d.CS);
    } else if (kind == N3PSO_STREAM) {
        D3D12_PIPELINE_STATE_STREAM_DESC sd{};
        if (!SafeCopy(&sd, desc, sizeof sd) || !sd.pPipelineStateSubobjectStream || sd.SizeInBytes < 8 || sd.SizeInBytes > (1u << 20)) return;
        uint8_t* b = static_cast<uint8_t*>(VirtualAlloc(nullptr, sd.SizeInBytes, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
        if (!b) return;
        if (SafeCopy(b, sd.pPipelineStateSubobjectStream, sd.SizeInBytes)) {
            size_t pos = 0;
            while (pos + 4 <= sd.SizeInBytes) {
                uint32_t type;
                memcpy(&type, b + pos, 4);
                size_t isz, ial;
                if (!d3dpso::InnerLayout(type, isz, ial, true)) break;
                const size_t inner = (pos + 4 + ial - 1) & ~(ial - 1);
                const size_t next = (inner + isz + sizeof(void*) - 1) & ~(sizeof(void*) - 1);
                if (inner + isz > sd.SizeInBytes) break;
                if (psokey::StreamShaderType(type)) {
                    D3D12_SHADER_BYTECODE bc;
                    memcpy(&bc, b + inner, sizeof bc);
                    TrkAddBc(t, bc);
                }
                pos = next;
            }
        }
        VirtualFree(b, 0, MEM_RELEASE);
    }
}
void TrkCommit(const Trk& t, void* pso) {
    if (!t.n || !pso || !g_sets || !g_psoTab) return;
    uint64_t keys[kTrkStages][3];
    for (int i = 0; i < t.n; ++i) keys[i][0] = t.k[i].a, keys[i][1] = t.k[i].b, keys[i][2] = t.k[i].fnv;
    const uint64_t h = psocalc::SetHash(t.n, t.st, keys);
    uint32_t id = 0;
    AcquireSRWLockExclusive(&g_trkLock);
    auto it = g_setIdx.find(h);
    if (it != g_setIdx.end()) {
        id = it->second;
    } else if ((uint32_t)g_setN < kMaxTrkSets) {
        id = (uint32_t)g_setN;
        SetRec& r = g_sets[id];
        r.n = (uint8_t)t.n;
        for (int i = 0; i < t.n; ++i) r.st[i] = t.st[i], r.k[i] = t.k[i];
        g_setIdx.emplace(h, id);
        InterlockedIncrement(&g_setN);
    }
    if (id) {
        bool found = false;
        const int pos = psocalc::PtrFind<kPsoTab>((uintptr_t)pso, [](uint32_t i) { return (uintptr_t)g_psoTab[i].p; }, found);
        if (pos >= 0) {
            g_psoTab[pos].id = id;
            g_psoTab[pos].p = (uintptr_t)pso;  // x64: stores are not reordered, a reader that sees p sees this id
        }
    }
    ReleaseSRWLockExclusive(&g_trkLock);
}

// ---- bind map (base PSO -> twin) ---------------------------------------------------------------------------------------------
constexpr uint32_t kBindTab = 1u << 14;
struct BindEnt {
    volatile uintptr_t base;      // written last
    volatile uintptr_t alt;
    volatile long* gate;
    volatile LONG pol;
    volatile int64_t* counter;
};
BindEnt* g_bind = nullptr;  // [kBindTab]
volatile LONG g_bindUsed = 0;
SRWLOCK g_bindLock = SRWLOCK_INIT;  // writers only
psocalc::Routes g_routes;           // under g_bindLock
volatile LONG g_routeOn = 0;        // routes on now (the hook's fast path)
volatile LONG64 g_binds = 0;        // twins bound (all users)

inline uintptr_t MapPso(uintptr_t p) {
    const BindEnt* t = g_bind;
    if (!p || !t || !g_routeOn) return p;
    uint32_t pos = psocalc::PtrPos<kBindTab>(p);
    for (int probe = 0; probe < psocalc::kProbes; ++probe, pos = psocalc::PtrNext<kBindTab>(pos)) {
        const uintptr_t q = t[pos].base;
        if (q == p) {
            const BindEnt& e = t[pos];
            const uintptr_t r = psocalc::Pick(p, e.alt, e.gate ? *e.gate : 0, (int)e.pol);
            if (r != p) {
                InterlockedIncrement64(&g_binds);
                if (e.counter) InterlockedIncrement64(reinterpret_cast<volatile LONG64*>(e.counter));
            }
            return r;
        }
        if (!q) return p;
    }
    return p;
}

// ---- command-list hooks -------------------------------------------------------------------------------------------------------
struct ListSet {
    void** vt = nullptr;
    ListResetFn reset = nullptr;
    ListClearFn clear = nullptr;
    ListSetPsoFn setPso = nullptr;
};
ListSet g_list[2];
volatile LONG g_listState = 0;  // 0 not yet, 1 installing, 2 hooked, 3 failed, 4 wrapped by another program: left alone
void SetListState(LONG v) {  // the end of an install, or 4 while it waits for the player's word; N3CTX_PSO_LIST_BINDS tells the users
    InterlockedExchange(&g_listState, v);
    if (NIOH3_CORE_HAS_V4(g_core) && g_core->ctx_set)
        g_core->ctx_set(N3CTX_PSO_LIST_BINDS, v == 2 ? N3PSO_BINDS_ON : v == 4 ? N3PSO_BINDS_WRAPPED : v == 3 ? N3PSO_BINDS_FAILED : N3PSO_BINDS_NONE);
}

template <int S>
HRESULT STDMETHODCALLTYPE HkListReset(void* self, void* alloc, void* pso) {
    return g_list[S].reset(self, alloc, (void*)MapPso((uintptr_t)pso));
}
template <int S>
void STDMETHODCALLTYPE HkListClear(void* self, void* pso) {
    g_list[S].clear(self, (void*)MapPso((uintptr_t)pso));
}
template <int S>
void STDMETHODCALLTYPE HkListSetPso(void* self, void* pso) {
    g_list[S].setPso(self, (void*)MapPso((uintptr_t)pso));
}

// GH #152: a list table outside the D3D12 runtime belongs to a wrapper and stays untouched unless the player allows it. The mod that
// owns that setting may start after the first route, so the answer is awaited (this is the install's own thread).
bool MayPatchLists(void** const (&vts)[2]) {
    if (listowner::InD3D12Runtime(vts[0]) && (!vts[1] || listowner::InD3D12Runtime(vts[1]))) return true;
    if (!listowner::Override(g_core)) {
        SetListState(4);
        WRN("command lists are wrapped by %s (not the D3D12 runtime) - left alone for safety, twins are never bound (GH #152; Engine "
            "Fix's [GpuOpt] AllowProxyLists = 1 overrides)", ModuleOf(vts[listowner::InD3D12Runtime(vts[0]) ? 1 : 0]).c_str());
        for (int s = 0; s < 300 && !listowner::Override(g_core); ++s) Sleep(1000);
        if (!listowner::Override(g_core)) return false;
        SetListState(1);  // goes on: a failure from here is a failure, not "left alone"
    }
    LOG("wrapped command lists are hooked: AllowProxyLists = 1");
    return true;
}

template <int S>
bool PatchList(void** vt) {
    ListSet& s = g_list[S];
    s.vt = vt;
    bool ok = Patch(&vt[kSlotListReset], (void*)&HkListReset<S>, (void**)&s.reset, "command-list Reset");
    ok = Patch(&vt[kSlotListClearState], (void*)&HkListClear<S>, (void**)&s.clear, "command-list ClearState") && ok;
    ok = Patch(&vt[kSlotListSetPso], (void*)&HkListSetPso<S>, (void**)&s.setPso, "command-list SetPipelineState") && ok;
    return ok;
}

bool InstallListHooks() {
    wchar_t sys[MAX_PATH] = {};
    const UINT n = GetSystemDirectoryW(sys, MAX_PATH);
    if (!n || n > MAX_PATH - 16) return false;
    HMODULE d3d12 = LoadLibraryW((std::wstring(sys) + L"\\d3d12.dll").c_str());
    auto create = d3d12 ? reinterpret_cast<CreateDeviceFn>(GetProcAddress(d3d12, "D3D12CreateDevice")) : nullptr;
    ID3D12Device* dev = nullptr;
    if (!create || FAILED(create(nullptr, D3D_FEATURE_LEVEL_11_0, kIID_Device, reinterpret_cast<void**>(&dev))) || !dev) {
        WRN("command-list hooks: no D3D12 device (twins are never bound)");
        return false;
    }
    void** vts[2] = {};
    const D3D12_COMMAND_LIST_TYPE types[2] = {D3D12_COMMAND_LIST_TYPE_DIRECT, D3D12_COMMAND_LIST_TYPE_COMPUTE};
    for (int t = 0; t < 2; ++t) {
        ID3D12CommandAllocator* a = nullptr;
        ID3D12GraphicsCommandList* l = nullptr;
        if (SUCCEEDED(dev->CreateCommandAllocator(types[t], __uuidof(ID3D12CommandAllocator), (void**)&a)) &&
            SUCCEEDED(dev->CreateCommandList(0, types[t], a, nullptr, __uuidof(ID3D12GraphicsCommandList), (void**)&l))) {
            l->Close();
            vts[t] = *reinterpret_cast<void***>(l);
        }
        if (l) l->Release();
        if (a) a->Release();
    }
    dev->Release();  // dummies released before patching: none of their calls go through the hooks
    if (!vts[0]) {
        WRN("command-list hooks: no DIRECT command list (twins are never bound)");
        return false;
    }
    if (!MayPatchLists(vts)) return false;
    // Engine Fix's gpuopt patches the same slots: one installer at a time, or one would overwrite the other's hook
    const codepatch::FreezeGuard guard;
    if (!guard) {
        WRN("command-list hooks: another installer did not finish - NOT hooked");
        return false;
    }
    bool ok = PatchList<0>(vts[0]);
    LOG("command-list vtable %p (%s): SetPipelineState, Reset, ClearState %s", (void*)vts[0], ModuleOf(vts[0]).c_str(), ok ? "hooked" : "NOT hooked");
    if (vts[1] && vts[1] != vts[0]) {
        const bool ok1 = PatchList<1>(vts[1]);
        LOG("COMPUTE command-list vtable %p: %s", (void*)vts[1], ok1 ? "hooked" : "NOT hooked");
    }
    return ok;
}
DWORD WINAPI ListInstallThread(LPVOID) {
    const bool ok = InstallListHooks();
    if (ok || g_listState != 4) SetListState(ok ? 2 : 3);
    return 0;
}
void EnsureListHooks() {
    if (InterlockedCompareExchange(&g_listState, 1, 0) != 0) return;
    if (HANDLE h = CreateThread(nullptr, 0, ListInstallThread, nullptr, 0, nullptr)) CloseHandle(h);
    else SetListState(3);
}

// ---- device / library hooks ---------------------------------------------------------------------------------------------------
struct DevSet {
    void** vt = nullptr;
    CreateGfxFn gfx = nullptr;
    CreateCsFn cs = nullptr;
    CreateLibFn lib = nullptr;
    CreateStreamFn stream = nullptr;
};
DevSet g_dev[kMaxSets];
volatile LONG g_devN = 0;
struct LibSet {
    void** vt = nullptr;
    LoadGfxFn gfx = nullptr;
    LoadCsFn cs = nullptr;
    LoadStreamFn stream = nullptr;
};
LibSet g_lib[kMaxSets];
volatile LONG g_libN = 0;

// the runtime's original create method for this device object (the hooked vtable's saved slot), nullptr if unknown
template <class Fn>
Fn DevOrig(void* dev, Fn DevSet::*m) {
    if (!dev) return nullptr;
    void** vt = *static_cast<void***>(dev);
    for (LONG i = 0; i < g_devN; ++i)
        if (g_dev[i].vt == vt) return g_dev[i].*m;
    return nullptr;
}

HRESULT RawCreateSeh(uint32_t kind, IUnknown* dev, const void* desc, REFIID riid, void** out, void** q) {
    HRESULT hr = E_NOINTERFACE;
    __try {
        if (kind == N3PSO_STREAM) {
            if (SUCCEEDED(dev->QueryInterface(kIID_Device2, q)) && *q) {
                CreateStreamFn f = DevOrig(*q, &DevSet::stream);
                auto* sd = static_cast<const D3D12_PIPELINE_STATE_STREAM_DESC*>(desc);
                hr = f ? f(static_cast<ID3D12Device*>(*q), sd, riid, out) : static_cast<ID3D12Device2*>(*q)->CreatePipelineState(sd, riid, out);
            }
        } else if (SUCCEEDED(dev->QueryInterface(kIID_Device, q)) && *q) {
            ID3D12Device* d = static_cast<ID3D12Device*>(*q);
            if (kind == N3PSO_GFX) {
                CreateGfxFn f = DevOrig(*q, &DevSet::gfx);
                auto* gd = static_cast<const D3D12_GRAPHICS_PIPELINE_STATE_DESC*>(desc);
                hr = f ? f(d, gd, riid, out) : d->CreateGraphicsPipelineState(gd, riid, out);
            } else if (kind == N3PSO_CS) {
                CreateCsFn f = DevOrig(*q, &DevSet::cs);
                auto* cd = static_cast<const D3D12_COMPUTE_PIPELINE_STATE_DESC*>(desc);
                hr = f ? f(d, cd, riid, out) : d->CreateComputePipelineState(cd, riid, out);
            } else {
                hr = E_INVALIDARG;
            }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        hr = E_UNEXPECTED;
    }
    return hr;
}
// A PSO on the runtime's original method of device (no hook of ours or anyone's sees it; nested hooks pass through).
HRESULT RawCreate(uint32_t kind, void* device, const void* desc, REFIID riid, void** out) {
    if (!device || !desc || !out) return E_INVALIDARG;
    void* q = nullptr;
    HRESULT hr;
    {
        Depth g;
        hr = RawCreateSeh(kind, static_cast<IUnknown*>(device), desc, riid, out, &q);
    }
    if (q) static_cast<IUnknown*>(q)->Release();
    return hr;
}

// After a successful top-level create: tracking, then the observers (each one SEH-guarded).
void CallObserver(const Obs& o, const N3PsoCall* c) {
    __try {
        o.fn(o.ctx, c);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        WRN("observer of %s faulted (0x%08lX) on a %u PSO", o.owner, GetExceptionCode(), c->kind);
    }
}
void After(N3PsoCall& c, void** pp) {
    void* pso = nullptr;
    if (!pp || !SafeCopy(&pso, pp, sizeof pso) || !pso) return;
    c.pso = pso;
    if (g_track) {
        Trk t;
        TrkDesc(c.kind, c.desc, t);
        TrkCommit(t, pso);
    }
    const LONG n = g_obsN;
    for (LONG i = 0; i < n; ++i) CallObserver(g_obs[i], &c);
}

int PlanSafe(N3PsoCall* c, const void** out) {
    __try {
        return g_rw.plan(g_rw.ctx, c, out);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}
void DoneSafe(const N3PsoCall* c, HRESULT hr) {
    __try {
        if (g_rw.done) g_rw.done(g_rw.ctx, c, (int32_t)hr);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
}

// One top-level create from a device: rewriter, original, observers. create(desc) calls the runtime with the caller's riid / pp.
template <class Create>
HRESULT DoDevice(uint32_t kind, void* self, const void* d, void** pp, Create create) {
    N3PsoCall c{kind, N3PSO_FROM_DEVICE, self, d, nullptr, 0, 0};
    const void* nd = nullptr;
    HRESULT hr = E_FAIL;
    if (g_rwSet && g_rw.plan && PlanSafe(&c, &nd) && nd) {
        {
            Depth g;
            hr = create(nd);
        }
        DoneSafe(&c, hr);
        if (SUCCEEDED(hr)) {
            c.rewritten = 1;
            InterlockedIncrement64(&g_c.rewritten);
        } else {
            InterlockedIncrement64(&g_c.refused);
        }
    }
    if (!c.rewritten) {
        Depth g;
        hr = create(d);
    }
    if (SUCCEEDED(hr)) After(c, pp);
    return hr;
}

// After a late install the engine's device is known from its own calls: the first one that comes from the game (or from Streamline,
// which forwards the game's). An overlay's device shares the hooked methods and is not reported.
void OnDevice(void* dev, const char* via);
void SeenLate(void* self, const void* caller) {
    static volatile LONG busy = 0;
    if (g_lastDevice) return;
    HMODULE m = nullptr;
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                            static_cast<LPCWSTR>(caller), &m) || !m ||
        (m != GetModuleHandleW(nullptr) && m != GetModuleHandleW(L"sl.interposer.dll")))
        return;
    if (InterlockedCompareExchange(&busy, 1, 0) != 0) return;
    if (!g_lastDevice) OnDevice(self, "its first PSO create after the late install");
    InterlockedExchange(&busy, 0);
}
#define SEEN_LATE(self) \
    if (g_late && !t_depth) SeenLate(self, _ReturnAddress())

template <int S>
HRESULT STDMETHODCALLTYPE HkGfx(ID3D12Device* self, const D3D12_GRAPHICS_PIPELINE_STATE_DESC* d, REFIID riid, void** pp) {
    SEEN_LATE(self);
    CreateGfxFn orig = g_dev[S].gfx;
    if (t_depth || !d) return orig(self, d, riid, pp);
    InterlockedIncrement64(&g_c.graphics);
    return DoDevice(N3PSO_GFX, self, d, pp, [&](const void* x) {
        return orig(self, static_cast<const D3D12_GRAPHICS_PIPELINE_STATE_DESC*>(x), riid, pp);
    });
}
template <int S>
HRESULT STDMETHODCALLTYPE HkCs(ID3D12Device* self, const D3D12_COMPUTE_PIPELINE_STATE_DESC* d, REFIID riid, void** pp) {
    SEEN_LATE(self);
    CreateCsFn orig = g_dev[S].cs;
    if (t_depth || !d) return orig(self, d, riid, pp);
    InterlockedIncrement64(&g_c.compute);
    return DoDevice(N3PSO_CS, self, d, pp, [&](const void* x) {
        return orig(self, static_cast<const D3D12_COMPUTE_PIPELINE_STATE_DESC*>(x), riid, pp);
    });
}
template <int S>
HRESULT STDMETHODCALLTYPE HkStream(ID3D12Device* self, const D3D12_PIPELINE_STATE_STREAM_DESC* d, REFIID riid, void** pp) {
    SEEN_LATE(self);
    CreateStreamFn orig = g_dev[S].stream;
    if (t_depth || !d) return orig(self, d, riid, pp);
    InterlockedIncrement64(&g_c.stream);
    return DoDevice(N3PSO_STREAM, self, d, pp, [&](const void* x) {
        return orig(self, static_cast<const D3D12_PIPELINE_STATE_STREAM_DESC*>(x), riid, pp);
    });
}

void HookLibraryObject(IUnknown* lib);
template <int S>
HRESULT STDMETHODCALLTYPE HkLib(ID3D12Device* self, const void* blob, SIZE_T len, REFIID riid, void** pp) {
    SEEN_LATE(self);
    HRESULT hr;
    {
        Depth g;
        hr = g_dev[S].lib(self, blob, len, riid, pp);
    }
    if (SUCCEEDED(hr) && pp && *pp && !t_depth) HookLibraryObject(static_cast<IUnknown*>(*pp));
    return hr;
}

// A library load: a rewritten desc is created directly on the library's device (the library holds the game's bytecode).
template <class Load>
HRESULT DoLibrary(uint32_t kind, ID3D12PipelineLibrary* self, const void* d, REFIID riid, void** pp, Load load) {
    InterlockedIncrement64(&g_c.libLoads);
    void* dev = nullptr;
    if (FAILED(self->GetDevice(kIID_Device, &dev))) dev = nullptr;
    N3PsoCall c{kind, N3PSO_FROM_LIBRARY, dev, d, nullptr, 0, 0};
    const void* nd = nullptr;
    HRESULT hr = E_FAIL;
    if (dev && g_rwSet && g_rw.plan && PlanSafe(&c, &nd) && nd) {
        hr = RawCreate(kind, dev, nd, riid, pp);
        DoneSafe(&c, hr);
        if (SUCCEEDED(hr)) {
            c.rewritten = 1;
            InterlockedIncrement64(&g_c.rewritten);
        } else {
            InterlockedIncrement64(&g_c.refused);
        }
    }
    if (!c.rewritten) {
        Depth g;
        hr = load();
    }
    if (SUCCEEDED(hr) && dev) After(c, pp);
    if (dev) static_cast<IUnknown*>(dev)->Release();
    return hr;
}
template <int S>
HRESULT STDMETHODCALLTYPE HkLoadGfx(ID3D12PipelineLibrary* self, LPCWSTR name, const D3D12_GRAPHICS_PIPELINE_STATE_DESC* d, REFIID riid, void** pp) {
    if (t_depth || !d) return g_lib[S].gfx(self, name, d, riid, pp);
    return DoLibrary(N3PSO_GFX, self, d, riid, pp, [&] { return g_lib[S].gfx(self, name, d, riid, pp); });
}
template <int S>
HRESULT STDMETHODCALLTYPE HkLoadCs(ID3D12PipelineLibrary* self, LPCWSTR name, const D3D12_COMPUTE_PIPELINE_STATE_DESC* d, REFIID riid, void** pp) {
    if (t_depth || !d) return g_lib[S].cs(self, name, d, riid, pp);
    return DoLibrary(N3PSO_CS, self, d, riid, pp, [&] { return g_lib[S].cs(self, name, d, riid, pp); });
}
template <int S>
HRESULT STDMETHODCALLTYPE HkLoadStream(ID3D12PipelineLibrary* self, LPCWSTR name, const D3D12_PIPELINE_STATE_STREAM_DESC* d, REFIID riid, void** pp) {
    if (t_depth || !d) return g_lib[S].stream(self, name, d, riid, pp);
    return DoLibrary(N3PSO_STREAM, self, d, riid, pp, [&] { return g_lib[S].stream(self, name, d, riid, pp); });
}

template <int S>
void PatchDevSet(void** vt, bool has1, bool has2) {
    DevSet& s = g_dev[S];
    s.vt = vt;
    Patch(&vt[kSlotCreateGraphics], (void*)&HkGfx<S>, (void**)&s.gfx, "CreateGraphicsPipelineState");
    Patch(&vt[kSlotCreateCompute], (void*)&HkCs<S>, (void**)&s.cs, "CreateComputePipelineState");
    if (has1) Patch(&vt[kSlotCreatePipelineLibrary], (void*)&HkLib<S>, (void**)&s.lib, "CreatePipelineLibrary");
    if (has2) Patch(&vt[kSlotCreatePipelineState], (void*)&HkStream<S>, (void**)&s.stream, "CreatePipelineState");
}
template <int S>
void PatchLibSet(void** vt, bool has1) {
    LibSet& s = g_lib[S];
    s.vt = vt;
    Patch(&vt[kSlotLoadGraphics], (void*)&HkLoadGfx<S>, (void**)&s.gfx, "LoadGraphicsPipeline");
    Patch(&vt[kSlotLoadCompute], (void*)&HkLoadCs<S>, (void**)&s.cs, "LoadComputePipeline");
    if (has1) Patch(&vt[kSlotLoadPipeline], (void*)&HkLoadStream<S>, (void**)&s.stream, "LoadPipeline");
}

void HookDeviceVt(IUnknown* obj, const char* via) {
    void** vt = *reinterpret_cast<void***>(obj);
    AcquireSRWLockExclusive(&g_installLock);
    bool known = false;
    for (LONG i = 0; i < g_devN; ++i) known |= g_dev[i].vt == vt;
    if (!known && g_devN < kMaxSets) {
        const bool has1 = d3dpso::SameVt(obj, kIID_Device1, vt);
        const bool has2 = d3dpso::SameVt(obj, kIID_Device2, vt);
        d3dpso::WithSet<kMaxSets>(g_devN, [&](auto S) { PatchDevSet<S>(vt, has1, has2); });
        InterlockedIncrement(&g_devN);
        InterlockedExchange(&g_state, N3PSO_STATE_ACTIVE);
        LOG("hooked device vtable %p (%s) via %s: CreateGraphics/ComputePipelineState%s%s", (void*)vt, ModuleOf(vt).c_str(), via,
            has1 ? ", CreatePipelineLibrary" : "", has2 ? ", CreatePipelineState (stream)" : "");
    }
    ReleaseSRWLockExclusive(&g_installLock);
}
bool HookDeviceSafe(IUnknown* obj, const char* via) {
    __try {
        d3dpso::ForEachDeviceVt(obj, [&](IUnknown* d) { HookDeviceVt(d, via); });
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        WRN("exception 0x%08lX while hooking a device - this device is not hooked", GetExceptionCode());
        return false;
    }
}
void HookLibraryImpl(IUnknown* lib) {
    void** vt = *reinterpret_cast<void***>(lib);
    AcquireSRWLockExclusive(&g_installLock);
    bool known = false;
    for (LONG i = 0; i < g_libN; ++i) known |= g_lib[i].vt == vt;
    if (!known && g_libN < kMaxSets) {
        const bool has1 = d3dpso::SameVt(lib, kIID_Library1, vt);
        d3dpso::WithSet<kMaxSets>(g_libN, [&](auto S) { PatchLibSet<S>(vt, has1); });
        InterlockedIncrement(&g_libN);
        LOG("hooked pipeline-library vtable %p (%s): LoadGraphicsPipeline, LoadComputePipeline%s", (void*)vt, ModuleOf(vt).c_str(),
            has1 ? ", LoadPipeline" : "");
    }
    ReleaseSRWLockExclusive(&g_installLock);
}
void HookLibraryObject(IUnknown* lib) {
    __try {
        HookLibraryImpl(lib);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        WRN("exception 0x%08lX while hooking a pipeline library - library loads pass through", GetExceptionCode());
    }
}

void CallDevFn(const DevFn& f, void* dev) {
    __try {
        f.fn(f.ctx, dev);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        WRN("device observer faulted (0x%08lX)", GetExceptionCode());
    }
}
// Lives in the device's private data: D3D12 releases it when the device is destroyed, and g_lastDevice is cleared. A reference
// instead would keep a removed device alive, and the engine would get that one again when it makes a new device.
struct DeviceGone final : IUnknown {
    explicit DeviceGone(void* d) : dev(d) {}
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** pp) override {
        if (!pp) return E_POINTER;
        *pp = nullptr;
        if (riid != IID_IUnknown_) return E_NOINTERFACE;
        AddRef();
        *pp = this;
        return S_OK;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return (ULONG)InterlockedIncrement(&refs); }
    ULONG STDMETHODCALLTYPE Release() override {
        const LONG n = InterlockedDecrement(&refs);
        if (!n) {
            InterlockedCompareExchangePointer(&g_lastDevice, nullptr, dev);
            delete this;
        }
        return (ULONG)n;
    }
    static constexpr GUID IID_IUnknown_ = {0, 0, 0, {0xC0, 0, 0, 0, 0, 0, 0, 0x46}};
    static constexpr GUID kData = {0x6d1f0a52, 0x3c1e, 0x4f6b, {0x9a, 0x27, 0x51, 0xe0, 0x7c, 0x44, 0x1b, 0x93}};
    void* dev;
    volatile LONG refs = 1;
};
void WatchDevice(void* dev) {
    void* q = nullptr;
    if (FAILED(static_cast<IUnknown*>(dev)->QueryInterface(kIID_Device, &q)) || !q) return;
    auto* gone = new DeviceGone(dev);
    static_cast<ID3D12Device*>(q)->SetPrivateDataInterface(DeviceGone::kData, gone);
    gone->Release();
    static_cast<IUnknown*>(q)->Release();
}
void WatchDeviceSafe(void* dev) {
    __try {
        WatchDevice(dev);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        WRN("exception 0x%08lX while watching device %p", GetExceptionCode(), dev);
    }
}

// A device the engine created: hook it when PSO-level users exist, report it to the device observers.
void OnDevice(void* dev, const char* via) {
    WatchDeviceSafe(dev);  // first: the same device seen again drops its old watcher here
    InterlockedExchangePointer(&g_lastDevice, dev);
    if (g_wantDev) HookDeviceSafe(static_cast<IUnknown*>(dev), via);
    else if (g_state == N3PSO_STATE_WAITING) LOG("device %p created via %s (only device observers registered: no PSO hooks)", dev, via);
    const LONG n = g_devFnN;
    for (LONG i = 0; i < n; ++i) CallDevFn(g_devFn[i], dev);
}

// ---- D3D12CreateDevice import hook --------------------------------------------------------------------------------------------
CreateDeviceFn g_origCreate[2] = {};
void** g_iatSlot[2] = {};
const char* g_iatDll[2] = {};

template <int I>
HRESULT WINAPI HkCreateDevice(IUnknown* adapter, D3D_FEATURE_LEVEL fl, REFIID riid, void** pp) {
    const HRESULT hr = g_origCreate[I](adapter, fl, riid, pp);
    if (SUCCEEDED(hr) && pp && *pp) OnDevice(*pp, g_iatDll[I]);
    return hr;
}

int ArmImportHooks() {
    auto* base = reinterpret_cast<uint8_t*>(GetModuleHandleW(nullptr));
    auto* dos = reinterpret_cast<IMAGE_DOS_HEADER*>(base);
    auto* nt = reinterpret_cast<IMAGE_NT_HEADERS64*>(base + dos->e_lfanew);
    const IMAGE_DATA_DIRECTORY& dir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    if (!dir.VirtualAddress) return 0;
    int n = 0;
    for (auto* imp = reinterpret_cast<IMAGE_IMPORT_DESCRIPTOR*>(base + dir.VirtualAddress); imp->Name && n < 2; ++imp) {
        const char* dll = reinterpret_cast<const char*>(base + imp->Name);
        const bool sl = !_stricmp(dll, "sl.interposer.dll"), d12 = !_stricmp(dll, "d3d12.dll");
        if (!sl && !d12) continue;
        auto* names = reinterpret_cast<IMAGE_THUNK_DATA64*>(base + (imp->OriginalFirstThunk ? imp->OriginalFirstThunk : imp->FirstThunk));
        auto* slots = reinterpret_cast<void**>(base + imp->FirstThunk);
        // by name, or by ordinal (d3d12.lib links D3D12CreateDevice as ordinal 101): match the bound slot value then
        HMODULE dm = GetModuleHandleA(dll);
        void* bound = dm ? (void*)GetProcAddress(dm, "D3D12CreateDevice") : nullptr;
        for (int i = 0; names[i].u1.AddressOfData; ++i) {
            if (IMAGE_SNAP_BY_ORDINAL64(names[i].u1.Ordinal)) {
                if (!bound || slots[i] != bound) continue;
            } else {
                auto* ibn = reinterpret_cast<IMAGE_IMPORT_BY_NAME*>(base + names[i].u1.AddressOfData);
                if (strcmp(reinterpret_cast<const char*>(ibn->Name), "D3D12CreateDevice") != 0) continue;
            }
            if (!slots[i]) break;
            g_iatDll[n] = sl ? "sl.interposer.dll!D3D12CreateDevice" : "d3d12.dll!D3D12CreateDevice";
            g_iatSlot[n] = &slots[i];
            const bool ok = n == 0 ? Patch(&slots[i], (void*)&HkCreateDevice<0>, (void**)&g_origCreate[0], "D3D12CreateDevice import")
                                   : Patch(&slots[i], (void*)&HkCreateDevice<1>, (void**)&g_origCreate[1], "D3D12CreateDevice import");
            if (ok) {
                LOG("import hook on %s armed (slot RVA 0x%llx, target %s)", g_iatDll[n],
                    (unsigned long long)(reinterpret_cast<uint8_t*>(&slots[i]) - base), ModuleOf((void*)g_origCreate[n]).c_str());
                ++n;
            }
            break;
        }
    }
    return n;
}
int ArmImportHooksSafe() {
    __try {
        return ArmImportHooks();
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}

int InstallNowImpl();
DWORD WINAPI AutoInstallThread(LPVOID) {  // the import hook never fired (Start too late / slot rewritten): hook the device late
    const DWORD t0 = GetTickCount();
    while (GetTickCount() - t0 < 300000 && !(GetModuleHandleW(L"d3d12.dll") && GetModuleHandleW(L"dxgi.dll"))) Sleep(250);
    Sleep(20000);
    if (!g_lastDevice && g_state == N3PSO_STATE_WAITING) {
        LOG("no device seen %lu ms after start", GetTickCount() - t0);
        InstallNowImpl();
    }
    return 0;
}

// The first registration arms the import hook (and the late-install watchdog). pso = PSO-level users (device vtables wanted).
void Arm(bool pso) {
    if (pso && InterlockedExchange(&g_wantDev, 1) == 0) {
        if (void* d = g_lastDevice) HookDeviceSafe(static_cast<IUnknown*>(d), "a registration after the device existed");
    }
    if (InterlockedExchange(&g_armed, 1) != 0) return;
    InterlockedCompareExchange(&g_state, N3PSO_STATE_WAITING, N3PSO_STATE_OFF);
    if (!ArmImportHooksSafe())
        WRN("no D3D12CreateDevice import found in the main module - waiting for a late install (PSOs created before it are not seen)");
    if (HANDLE h = CreateThread(nullptr, 0, AutoInstallThread, nullptr, 0, nullptr)) CloseHandle(h);
}

int InstallNowImpl() {
    if (g_state == N3PSO_STATE_OFF) return 0;
    if (g_lastDevice || g_late) return 1;
    bool intact = false;  // the import hook is in place
    for (int i = 0; i < 2; ++i) {
        if (!g_origCreate[i]) continue;
        if (*g_iatSlot[i] == (i == 0 ? (void*)&HkCreateDevice<0> : (void*)&HkCreateDevice<1>)) intact = true;
        else WRN("the import slot of %s no longer points to the hook (rewritten after the arm)", g_iatDll[i]);
    }
    if (intact && !g_wantDev) return 0;  // only the device itself is wanted, and the import hook reports it when it comes
    wchar_t sys[MAX_PATH] = {};
    const UINT n = GetSystemDirectoryW(sys, MAX_PATH);
    if (!n || n > MAX_PATH - 16) return 0;
    HMODULE d3d12 = LoadLibraryW((std::wstring(sys) + L"\\d3d12.dll").c_str());
    auto create = d3d12 ? reinterpret_cast<CreateDeviceFn>(GetProcAddress(d3d12, "D3D12CreateDevice")) : nullptr;
    ID3D12Device* dev = nullptr;
    const HRESULT hr = create ? create(nullptr, D3D_FEATURE_LEVEL_11_0, kIID_Device, reinterpret_cast<void**>(&dev)) : E_FAIL;
    if (FAILED(hr) || !dev) {
        WRN("late install: D3D12CreateDevice failed (hr %08lX) - not hooked", (unsigned long)hr);
        if (!g_devN) InterlockedExchange(&g_state, N3PSO_STATE_FAILED);
        return 0;
    }
    // only its method tables are of use (every device of the runtime shares them); it is not the engine's device and goes away here
    const bool ok = HookDeviceSafe(dev, "late install (temporary device)");
    dev->Release();
    if (!ok) return 0;
    InterlockedExchange(&g_late, 1);
    LOG("late install: PSOs the engine created before this point are not seen; its device is known at its next PSO create");
    return 1;
}

// ---- service --------------------------------------------------------------------------------------------------------------
void CopyOwner(char (&dst)[16], const char* owner) {
    snprintf(dst, sizeof dst, "%s", owner && *owner ? owner : "?");
}

int SvcObserve(int order, N3PsoObserverFn fn, void* ctx, const char* owner) {
    if (!fn) return 0;
    AcquireSRWLockExclusive(&g_regLock);
    const int n = (int)g_obsN;
    int h = 0;
    if (n < kObsMax) {
        // a new observer joins in order; readers copy g_obsN first, so shift into the new last slot before publishing
        const int at = psocalc::InsertAt(n, order, [](int i) { return g_obs[i].order; });
        if (at == n) {
            g_obs[n] = Obs{order, fn, ctx, {}};
            CopyOwner(g_obs[n].owner, owner);
            MemoryBarrier();
            InterlockedIncrement(&g_obsN);
        } else {
            // registrations happen at Init, before the device exists; a later one waits for no reader by design: entries move
            // one slot right (a concurrent reader may see one observer twice for one PSO, never a torn entry)
            g_obs[n] = g_obs[n - 1];
            MemoryBarrier();
            InterlockedIncrement(&g_obsN);
            for (int i = n - 1; i > at; --i) g_obs[i] = g_obs[i - 1];
            Obs o{order, fn, ctx, {}};
            CopyOwner(o.owner, owner);
            g_obs[at] = o;
        }
        h = n + 1;
    }
    ReleaseSRWLockExclusive(&g_regLock);
    if (!h) {
        WRN("observer of %s refused: %d observers already", owner ? owner : "?", kObsMax);
        return 0;
    }
    LOG("observer %d of %s (order %d)", h, owner ? owner : "?", order);
    Arm(true);
    return h;
}

int SvcRewrite(const N3PsoRewriter* rw, const char* owner) {
    if (!rw || !rw->plan) return 0;
    AcquireSRWLockExclusive(&g_regLock);
    const bool taken = g_rwSet && !psocalc::SameName(g_rwOwner, owner ? owner : "?");
    if (!taken) {
        g_rw = *rw;
        snprintf(g_rwOwner, sizeof g_rwOwner, "%s", owner ? owner : "?");
        MemoryBarrier();
        InterlockedExchange(&g_rwSet, 1);
    }
    ReleaseSRWLockExclusive(&g_regLock);
    if (taken) {
        WRN("rewriter of %s refused: %s holds it", owner ? owner : "?", g_rwOwner);
        return 0;
    }
    if (NIOH3_CORE_HAS_V4(g_core) && g_core->ctx_set) g_core->ctx_set(N3CTX_PSO_REWRITTEN, 1);
    LOG("rewriter: %s", g_rwOwner);
    Arm(true);
    return 1;
}

void SvcTrack(const char* owner) {
    AcquireSRWLockExclusive(&g_trkLock);
    if (!g_sets) {
        g_sets = static_cast<SetRec*>(VirtualAlloc(nullptr, sizeof(SetRec) * kMaxTrkSets, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
        g_psoTab = static_cast<PsoEnt*>(VirtualAlloc(nullptr, sizeof(PsoEnt) * kPsoTab, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
    }
    const bool ok = g_sets && g_psoTab;
    ReleaseSRWLockExclusive(&g_trkLock);
    if (!ok) {
        WRN("PSO -> shader map for %s: out of memory", owner ? owner : "?");
        return;
    }
    if (InterlockedExchange(&g_track, 1) == 0) LOG("PSO -> shader map on (asked by %s)", owner ? owner : "?");
    Arm(true);
}
int SvcTracking() { return g_track && g_sets && g_psoTab ? 1 : 0; }
uint32_t SvcSetId(const void* pso) {
    if (!g_psoTab || !pso) return 0;
    const uintptr_t p = (uintptr_t)pso;
    uint32_t pos = psocalc::PtrPos<kPsoTab>(p);
    for (int probe = 0; probe < psocalc::kProbes; ++probe, pos = psocalc::PtrNext<kPsoTab>(pos)) {
        const PsoEnt& e = g_psoTab[pos];
        if (e.p == p) return e.id;
        if (e.p == 0) return 0;
    }
    return 0;
}
int SvcDescribeSet(uint32_t id, char* buf, size_t n) {
    if (!buf || !n) return 0;
    buf[0] = 0;
    if (!id || id >= (uint32_t)g_setN || !g_sets) return 0;
    const SetRec& r = g_sets[id];
    size_t o = 0;
    for (int i = 0; i < r.n && o + 48 < n; ++i) {
        char kn[40];
        psokey::KeyName(r.k[i], kn);
        o += (size_t)snprintf(buf + o, n - o, "%s%s=%s", i ? " " : "", psokey::StageName(r.st[i]), kn);
    }
    return (int)o;
}

int SvcOnDevice(N3PsoDeviceFn fn, void* ctx, const char* owner) {
    if (!fn) return 0;
    AcquireSRWLockExclusive(&g_regLock);
    const LONG n = g_devFnN;
    const bool ok = n < kDevFnMax;
    if (ok) {
        g_devFn[n] = DevFn{fn, ctx};
        MemoryBarrier();
        InterlockedIncrement(&g_devFnN);
    }
    ReleaseSRWLockExclusive(&g_regLock);
    if (!ok) return 0;
    LOG("device observer of %s", owner ? owner : "?");
    Arm(false);
    if (void* d = g_lastDevice) CallDevFn(g_devFn[n], d);  // the device exists already: report it now
    return (int)n + 1;
}

int32_t SvcCreateRaw(uint32_t kind, void* device, const void* desc, void** out) {
    return (int32_t)RawCreate(kind, device, desc, kIID_Pso, out);
}

int SvcBindAdd(void* base, void* alt, volatile long* gate, int32_t pol, volatile int64_t* counter) {
    if (!base) return 0;
    AcquireSRWLockExclusive(&g_bindLock);
    if (!g_bind) g_bind = static_cast<BindEnt*>(VirtualAlloc(nullptr, sizeof(BindEnt) * kBindTab, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
    int h = 0;
    if (g_bind && g_bindUsed < (LONG)(kBindTab / 2)) {
        bool found = false;
        const int pos = psocalc::PtrFind<kBindTab>((uintptr_t)base, [](uint32_t i) { return (uintptr_t)g_bind[i].base; }, found);
        if (pos >= 0) {
            BindEnt& e = g_bind[pos];
            if (!found) {
                e.alt = (uintptr_t)alt;
                e.gate = gate;
                e.pol = pol ? 1 : 0;
                e.counter = counter;
                MemoryBarrier();
                e.base = (uintptr_t)base;
                InterlockedIncrement(&g_bindUsed);
            }
            h = pos + 1;
        }
    }
    ReleaseSRWLockExclusive(&g_bindLock);
    if (!h) WRN("bind map full: PSO %p stays stock", base);
    return h;
}
int SvcBindAlt(int handle, void* alt) {
    if (handle <= 0 || (uint32_t)handle > kBindTab || !g_bind || !g_bind[handle - 1].base) return 0;
    InterlockedExchangePointer(reinterpret_cast<void* volatile*>(&g_bind[handle - 1].alt), alt);
    return 1;
}
void SvcBindRoute(const char* owner, int on) {
    AcquireSRWLockExclusive(&g_bindLock);
    const int c = psocalc::RouteSet(g_routes, owner, on != 0);
    if (c >= 0 && on) EnsureListHooks();  // hook first, then publish
    if (c >= 0) InterlockedExchange(&g_routeOn, c);
    ReleaseSRWLockExclusive(&g_bindLock);
    if (c < 0) WRN("bind route of %s refused (no name, or %d routes already)", owner ? owner : "?", psocalc::kRouteMax);
    else LOG("bind route %s %s (%d on)", owner, on ? "on" : "off", c);
}

int SvcInstallNow() { return InstallNowImpl(); }
int SvcState() { return (int)g_state; }
const char* SvcStatus(char* buf, size_t n) {
    if (!buf || !n) return "";
    static const char* kNames[] = {"off", "waiting for the device", "on", "failed (see log)"};
    const LONG st = g_state;
    snprintf(buf, n, "%s: %lld PSOs (gfx %lld, cs %lld, stream %lld, lib %lld), %lld rewritten, %lld refused, %ld observer(s), "
             "tracking %s (%ld sets), binds %ld twin(s) %lld bound, list hooks %s%s",
             st >= 0 && st <= 3 ? kNames[st] : "?", (long long)(g_c.graphics + g_c.compute + g_c.stream + g_c.libLoads),
             (long long)g_c.graphics, (long long)g_c.compute, (long long)g_c.stream, (long long)g_c.libLoads, (long long)g_c.rewritten,
             (long long)g_c.refused, (long)g_obsN, g_track ? "on" : "off", (long)g_setN - 1, (long)g_bindUsed, (long long)g_binds,
             g_listState == 2 ? "on" : g_listState == 3 ? "FAILED" : g_listState == 1 ? "installing" : g_listState == 4 ? "off (wrapped lists)" : "off", g_late ? ", late install" : "");
    return buf;
}
void* SvcForwardsTo(void* fn) {
    for (int s = 0; s < 2; ++s) {
        if (fn == (void*)(s ? &HkListReset<1> : &HkListReset<0>)) return (void*)g_list[s].reset;
        if (fn == (void*)(s ? &HkListClear<1> : &HkListClear<0>)) return (void*)g_list[s].clear;
        if (fn == (void*)(s ? &HkListSetPso<1> : &HkListSetPso<0>)) return (void*)g_list[s].setPso;
    }
    return nullptr;
}

const N3PsoApi kApi = {
    N3_SVC_HDR(N3PsoApi, N3_PSO_VERSION),
    0,
    0,
    SvcObserve,
    SvcRewrite,
    SvcTrack,
    SvcTracking,
    SvcSetId,
    SvcDescribeSet,
    SvcOnDevice,
    SvcCreateRaw,
    SvcBindAdd,
    SvcBindAlt,
    SvcBindRoute,
    SvcInstallNow,
    SvcState,
    SvcStatus,
    SvcForwardsTo,
};

DWORD WINAPI StatsThread(LPVOID) {  // one line every 60 s while anything is hooked
    for (;;) {
        Sleep(60000);
        if (g_state == N3PSO_STATE_OFF) continue;
        char b[400];
        LOG("stats: %s", SvcStatus(b, sizeof b));
    }
}

}  // namespace

extern "C" __declspec(dllexport) int Nioh3Mod_Init(const Nioh3CoreApi* api) {
    N3_START_CORE(api);
    N3Abort_Install(api, "Pso", NULL);
    g_core = api;
    if (!NIOH3_CORE_HAS_V4(api) || !api->svc_publish) return N3_CANNOT_WORK(api, "this Core.dll is too old for tools (version 4 needed)");
    const int ok = api->svc_publish(N3_PSO_SVC, N3_PSO_VERSION, &kApi, (uint32_t)sizeof kApi, "Pso");
    LOG("published %s v%d (%s); nothing is hooked until a user registers", N3_PSO_SVC, N3_PSO_VERSION, ok ? "ok" : "REFUSED");
    if (!api->svc_publish(N3_PSOSWITCH_SVC, N3_PSOSWITCH_VERSION, &psoswitch::kApi, (uint32_t)sizeof psoswitch::kApi, "Pso")) LOG("published %s: REFUSED", N3_PSOSWITCH_SVC);
    if (HANDLE h = CreateThread(nullptr, 0, StatsThread, nullptr, 0, nullptr)) CloseHandle(h);
    return 7;
}

BOOL WINAPI DllMain(HINSTANCE h, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) DisableThreadLibraryCalls(h);
    return TRUE;
}
