// psojournal_pl.cpp - PL: the boot pipeline library (rewrite M5 F10 split of psojournal.cpp; design: psojournal.cpp
// header, notes\boot-shader-compile.md) + the boot PSO list log line.

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include "../Nioh3EngineFix/src/patch_defaults.h"
#include "../shared/gamerva.h"
#include <d3d12.h>
#include <dxgi1_4.h>
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <atomic>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "psojournal_internal.h"
#include "psojournal_plskip_calc.h"
#include "psojournal_pldev_calc.h"

namespace pj {
namespace detail {

// ---- PL: boot pipeline library ---------------------------------------------------------------------------------------------
constexpr uint32_t kPlMagic = 0x4C50334E;  // "N3PL"
constexpr uint32_t kPlVersion = 1;
constexpr size_t kPlIdent = offsetof(PlHeader, blobSize);  // the part that must equal this session's

PlState g_pl;
SRWLOCK g_plLock = SRWLOCK_INIT;  // shared: one load / store; exclusive: close
SRWLOCK g_plStripe[64] = {};      // per name: loads of the same PSO must not run concurrently (D3D12 docs)
std::atomic<uint64_t> g_plLoaded{0}, g_plLoadTicks{0}, g_plMiss{0}, g_plLoadErr{0}, g_plStored{0}, g_plStoreErr{0};
std::atomic<bool> g_plInit{false}, g_plBroken{false};
std::atomic<int> g_plDone{0};  // 1 = closed (and saved when needed)
char g_plCache[160] = "";      // driver shader-cache support line
// GH #291: why boot creates were passed over (psojournal_plskip_calc.h), + the first owner mismatch's device identities
std::atomic<uint64_t> g_plSkipPrep{0}, g_plSkipHr{0}, g_plSkipPhase{0}, g_plSkipLib1{0}, g_plSkipQi{0}, g_plSkipOwner{0},
    g_plSkipNewLib{0}, g_plSkipDev{0}, g_plSkipNoLoad{0};
std::atomic<int> g_plIdOnce{0};  // 0 none, 1 writing, 2 written
char g_plIdOwner[160] = "", g_plIdSelf[160] = "", g_plIdLib[160] = "", g_plIdGame[160] = "";
std::atomic<int> g_plLoadsStopped{0};  // #296: a boot PSO of another device than the library's while loads were on

// "<file>+0x<off>" of a code / data address (the module a vtable lives in names the object's implementer), "?" when none
void ModOf(const void* a, char* out, size_t n) {
    HMODULE m = nullptr;
    wchar_t path[MAX_PATH];
    if (!a || !GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                                  static_cast<LPCWSTR>(a), &m) || !m ||
        !GetModuleFileNameW(m, path, MAX_PATH)) {
        snprintf(out, n, "?");
        return;
    }
    const wchar_t* f = path;
    for (const wchar_t* p = path; *p; ++p)
        if (*p == L'\\' || *p == L'/') f = p + 1;
    snprintf(out, n, "%ls+0x%llX", f, (unsigned long long)((uintptr_t)a - (uintptr_t)m));
}
// "<ptr> vt <vtable> (<module>+off), QI in <module>"
void DevIdent(const void* obj, char* out, size_t n) {
    if (!obj) {
        snprintf(out, n, "none");
        return;
    }
    void* vt = nullptr;
    void* qi = nullptr;
    __try {
        vt = *static_cast<void* const*>(obj);
        qi = vt ? *static_cast<void* const*>(vt) : nullptr;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    char mv[72], mq[72];
    ModOf(vt, mv, sizeof mv);
    ModOf(qi, mq, sizeof mq);
    snprintf(out, n, "%p vt %p (%s), QueryInterface in %s", obj, vt, mv, mq);
}
std::atomic<int> g_plPhase{0};  // 0 not ready, 1 open (boot creates are loaded / stored), 2 closed, -1 off
std::atomic<uint64_t> g_plEarly{0};  // boot creates before the library was ready (not looked up, not stored)

void PlName(const Key& k, wchar_t* n, size_t cap) { swprintf(n, cap, L"%016llx%016llx", (unsigned long long)k.a, (unsigned long long)k.b); }

HRESULT PlLoadRaw(ID3D12PipelineLibrary* lib, ID3D12PipelineLibrary1* lib1, int kind, const void* d, const wchar_t* name,
                  REFIID riid, void** out) {
    __try {
        if (kind == 1) return lib->LoadGraphicsPipeline(name, static_cast<const D3D12_GRAPHICS_PIPELINE_STATE_DESC*>(d), riid, out);
        if (kind == 2) return lib->LoadComputePipeline(name, static_cast<const D3D12_COMPUTE_PIPELINE_STATE_DESC*>(d), riid, out);
        if (kind == 3 && lib1) return lib1->LoadPipeline(name, static_cast<const D3D12_PIPELINE_STATE_STREAM_DESC*>(d), riid, out);
        return E_NOTIMPL;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return E_UNEXPECTED;
    }
}
HRESULT PlStoreRaw(ID3D12PipelineLibrary* lib, const wchar_t* name, ID3D12PipelineState* p) {
    __try {
        return lib->StorePipeline(name, p);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return E_UNEXPECTED;
    }
}

bool PlTryLoad(int kind, ID3D12Device* self, const void* d, const Key& id, REFIID riid, void** pp) {
    if (g_plBroken.load(std::memory_order_relaxed)) return false;
    if (!g_pl.fromFile) {  // GH #291: counted so the boot line says why nothing was loaded
        g_plSkipNewLib.fetch_add(1, std::memory_order_relaxed);
        return false;
    }
    if (self != g_pl.dev && self != g_pl.dev2) {
        g_plSkipDev.fetch_add(1, std::memory_order_relaxed);
        return false;
    }
    if (!g_pl.loadsOk.load(std::memory_order_acquire)) {  // #296: library not on the device owning the game's PSOs
        g_plSkipNoLoad.fetch_add(1, std::memory_order_relaxed);
        return false;
    }
    wchar_t name[40];
    PlName(id, name, 40);
    bool got = false;
    AcquireSRWLockShared(&g_plLock);
    if (g_plPhase.load(std::memory_order_acquire) == 1) {
        SRWLOCK* st = &g_plStripe[id.a & 63];
        void* out = nullptr;
        AcquireSRWLockExclusive(st);
        const int64_t t0 = Qpc();
        const HRESULT h = PlLoadRaw(g_pl.lib, g_pl.lib1, kind, d, name, riid, &out);
        const int64_t t1 = Qpc();
        ReleaseSRWLockExclusive(st);
        if (SUCCEEDED(h) && out) {
            *pp = out;
            got = true;
            g_plLoaded.fetch_add(1, std::memory_order_relaxed);
            g_plLoadTicks.fetch_add((uint64_t)(t1 - t0), std::memory_order_relaxed);
        } else {
            if (out) static_cast<IUnknown*>(out)->Release();
            if (h == E_INVALIDARG) {
                g_plMiss.fetch_add(1, std::memory_order_relaxed);  // not in the library (or stored with another desc)
            } else {
                if (g_plLoadErr.fetch_add(1) < 4) LOG("PL: a library load failed (hr %08lX) - the game's own create runs", (unsigned long)h);
                if (h == E_UNEXPECTED) g_plBroken = true;  // an exception inside the runtime: no more library calls
            }
        }
    }
    ReleaseSRWLockShared(&g_plLock);
    return got;
}

void PlStore(int kind, ID3D12Device* self, const Key& id, IUnknown* obj) {
    if (g_plBroken.load(std::memory_order_relaxed)) return;
    if (g_plPhase.load(std::memory_order_acquire) != 1) {
        g_plSkipPhase.fetch_add(1, std::memory_order_relaxed);
        return;
    }
    if (kind == 3 && !g_pl.lib1) {
        g_plSkipLib1.fetch_add(1, std::memory_order_relaxed);
        return;
    }
    ID3D12PipelineState* ps = nullptr;
    if (FAILED(obj->QueryInterface(kIID_Pso, reinterpret_cast<void**>(&ps))) || !ps) {
        g_plSkipQi.fetch_add(1, std::memory_order_relaxed);
        return;
    }
    ID3D12Device* owner = nullptr;  // only PSOs of the library's own device (#296: its GetDevice, not the wrapper we created it on)
    if (FAILED(ps->GetDevice(kIID_Device, reinterpret_cast<void**>(&owner)))) owner = nullptr;
    pldev::Dev po, lo;
    po.ptr = owner;
    lo.ptr = g_pl.libOwner;
    const bool mine = pldev::StoreOk(po, lo);
    if (!mine) {  // GH #291: count it, and name the devices once (library owner / creating / PSO owner)
        g_plSkipOwner.fetch_add(1, std::memory_order_relaxed);
        if (g_pl.loadsOk.exchange(false) && !g_plLoadsStopped.exchange(1))  // #296: never mix devices: no more loads
            LOG("PL: a boot PSO belongs to another device than the library's - library loads stopped for this session");
        int z = 0;
        if (g_plIdOnce.compare_exchange_strong(z, 1)) {
            DevIdent(owner, g_plIdOwner, sizeof g_plIdOwner);
            DevIdent(self, g_plIdSelf, sizeof g_plIdSelf);
            g_plIdOnce = 2;
        }
    }
    if (owner) owner->Release();
    if (mine) {
        wchar_t name[40];
        PlName(id, name, 40);
        AcquireSRWLockShared(&g_plLock);
        if (g_plPhase.load(std::memory_order_acquire) == 1) {
            SRWLOCK* st = &g_plStripe[id.a & 63];
            AcquireSRWLockExclusive(st);
            const HRESULT h = PlStoreRaw(g_pl.lib, name, ps);
            ReleaseSRWLockExclusive(st);
            if (SUCCEEDED(h)) g_plStored.fetch_add(1, std::memory_order_relaxed);
            else if (g_plStoreErr.fetch_add(1) < 4) LOG("PL: storing a boot PSO failed (hr %08lX)", (unsigned long)h);
            if (h == E_UNEXPECTED) g_plBroken = true;
        }
        ReleaseSRWLockShared(&g_plLock);
    }
    ps->Release();
}

// adapter ids + UMD driver version through the SYSTEM dxgi.dll (not a proxy in the game folder); zeros when unavailable
// (the D3D12 runtime still refuses a library blob from another driver: D3D12_ERROR_DRIVER_VERSION_MISMATCH)
void PlAdapter(LUID luid, PlHeader& h) {
    __try {
        wchar_t sys[MAX_PATH];
        const UINT n = GetSystemDirectoryW(sys, MAX_PATH);
        if (!n || n > MAX_PATH - 16) return;
        wcscat_s(sys, L"\\dxgi.dll");
        HMODULE m = LoadLibraryW(sys);
        auto cf = m ? reinterpret_cast<HRESULT(WINAPI*)(REFIID, void**)>(GetProcAddress(m, "CreateDXGIFactory1")) : nullptr;
        IDXGIFactory4* f = nullptr;
        if (!cf || FAILED(cf(__uuidof(IDXGIFactory4), reinterpret_cast<void**>(&f))) || !f) return;
        IDXGIAdapter1* a = nullptr;
        if (SUCCEEDED(f->EnumAdapterByLuid(luid, __uuidof(IDXGIAdapter1), reinterpret_cast<void**>(&a))) && a) {
            DXGI_ADAPTER_DESC1 ds{};
            if (SUCCEEDED(a->GetDesc1(&ds))) {
                h.vendor = ds.VendorId;
                h.device = ds.DeviceId;
                h.subsys = ds.SubSysId;
                h.revision = ds.Revision;
            }
            LARGE_INTEGER umd{};
            if (SUCCEEDED(a->CheckInterfaceSupport(__uuidof(IDXGIDevice), &umd))) h.umd = (uint64_t)umd.QuadPart;
            a->Release();
        }
        f->Release();
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
}

// verifies the mapped blob; false on a mismatch or an in-page error
bool PlVerify(const uint8_t* blob, uint64_t n, const PlHeader& h) {
    __try {
        const Key k = Hash128(blob, (size_t)n);
        return k.a == h.sumA && k.b == h.sumB;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
HRESULT PlCreate(ID3D12Device1* d1, const void* blob, SIZE_T n, ID3D12PipelineLibrary** out) {
    __try {
        return d1->CreatePipelineLibrary(blob, n, __uuidof(ID3D12PipelineLibrary), reinterpret_cast<void**>(out));
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return E_UNEXPECTED;
    }
}
void PlUnmap() {
    if (g_pl.view) UnmapViewOfFile(g_pl.view);
    if (g_pl.map) CloseHandle(g_pl.map);
    if (g_pl.file != INVALID_HANDLE_VALUE) CloseHandle(g_pl.file);
    g_pl.view = nullptr;
    g_pl.map = nullptr;
    g_pl.file = INVALID_HANDLE_VALUE;
}
const char* HrName(HRESULT h) {
    switch ((unsigned long)h) {
        case 0x887E0001: return "D3D12_ERROR_ADAPTER_NOT_FOUND";
        case 0x887E0002: return "D3D12_ERROR_DRIVER_VERSION_MISMATCH";
        case 0x80070057: return "E_INVALIDARG";
        case 0x887A0004: return "DXGI_ERROR_UNSUPPORTED";
        case 0x8000FFFF: return "E_UNEXPECTED";
        default: return "error";
    }
}


// ---- #296: which device owns the PSOs the game creates (psojournal_pldev_calc.h) -------------------------------------------
// One trivial compute PSO created through the game's device, the engine's own path (our hooks pass it through: Depth). Its
// GetDevice names the device every engine PSO will report: the game's device itself, or the device under a wrapper
// (Streamline, ReShade, overlay / upscaler / frame-gen proxies of any vendor). Documented D3D12 + d3dcompiler_47 only.
static HRESULT PlProbeRaw(ID3D12Device* dev, const void* cs, SIZE_T csN, const void* rs, SIZE_T rsN, void** owner) {
    __try {
        ID3D12RootSignature* r = nullptr;
        HRESULT h = dev->CreateRootSignature(0, rs, rsN, kIID_RootSig, reinterpret_cast<void**>(&r));
        if (FAILED(h) || !r) return FAILED(h) ? h : E_FAIL;
        D3D12_COMPUTE_PIPELINE_STATE_DESC d{};
        d.pRootSignature = r;
        d.CS.pShaderBytecode = cs;
        d.CS.BytecodeLength = csN;
        ID3D12PipelineState* p = nullptr;
        h = dev->CreateComputePipelineState(&d, kIID_Pso, reinterpret_cast<void**>(&p));
        if (SUCCEEDED(h) && p) {
            h = p->GetDevice(kIID_Device, owner);
            p->Release();
        } else if (SUCCEEDED(h)) {
            h = E_FAIL;
        }
        r->Release();
        return h;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return E_UNEXPECTED;
    }
}
// the PSO owner (one reference) or nullptr; why = what failed
static void* PlProbeOwner(ID3D12Device* dev, const char*& why) {
    using Compile = HRESULT(WINAPI*)(LPCVOID, SIZE_T, LPCSTR, const D3D_SHADER_MACRO*, ID3DInclude*, LPCSTR, LPCSTR, UINT, UINT,
                                     ID3DBlob**, ID3DBlob**);
    wchar_t sys[MAX_PATH];
    const UINT n = GetSystemDirectoryW(sys, MAX_PATH);
    if (!n || n > MAX_PATH - 24) {
        why = "no system folder";
        return nullptr;
    }
    wcscat_s(sys, L"\\d3dcompiler_47.dll");
    HMODULE mc = LoadLibraryW(sys);
    const auto compile = mc ? reinterpret_cast<Compile>(GetProcAddress(mc, "D3DCompile")) : nullptr;
    HMODULE m12 = GetModuleHandleW(L"d3d12.dll");
    const auto ser = m12 ? reinterpret_cast<PFN_D3D12_SERIALIZE_ROOT_SIGNATURE>(GetProcAddress(m12, "D3D12SerializeRootSignature")) : nullptr;
    if (!compile || !ser) {
        why = !compile ? "no d3dcompiler_47.dll" : "no D3D12SerializeRootSignature";
        return nullptr;
    }
    static const char kCs[] = "[numthreads(1,1,1)] void main() {}";
    ID3DBlob* cs = nullptr;
    ID3DBlob* rs = nullptr;
    ID3DBlob* err = nullptr;
    void* owner = nullptr;
    HRESULT h = compile(kCs, sizeof kCs - 1, "n3pl_probe", nullptr, nullptr, "main", "cs_5_0", 0, 0, &cs, &err);
    if (err) err->Release();
    err = nullptr;
    D3D12_ROOT_SIGNATURE_DESC rd{};
    if (SUCCEEDED(h) && cs) h = ser(&rd, D3D_ROOT_SIGNATURE_VERSION_1, &rs, &err);
    if (err) err->Release();
    if (SUCCEEDED(h) && cs && rs) {
        Depth g;  // our create hooks pass the probe straight through (no boot count, no journal, no library)
        h = PlProbeRaw(dev, cs->GetBufferPointer(), cs->GetBufferSize(), rs->GetBufferPointer(), rs->GetBufferSize(), &owner);
        if (FAILED(h) || !owner) {
            owner = nullptr;
            static char b[64];
            snprintf(b, sizeof b, "probe PSO create failed (hr %08lX)", (unsigned long)h);
            why = b;
        }
    } else {
        why = "probe shader / root signature not built";
    }
    if (cs) cs->Release();
    if (rs) rs->Release();
    FreeLibrary(mc);
    return owner;
}
static uint64_t PlLuid(void* dev) {
    if (!dev) return 0;
    __try {
        const LUID l = static_cast<ID3D12Device*>(dev)->GetAdapterLuid();
        return ((uint64_t)(uint32_t)l.HighPart << 32) | l.LowPart;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}
// the library's own device (no reference kept: the library holds one) or nullptr
static void* PlLibOwner(ID3D12PipelineLibrary* lib) {
    void* o = nullptr;
    __try {
        if (FAILED(lib->GetDevice(kIID_Device, &o))) o = nullptr;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        o = nullptr;
    }
    if (o) static_cast<IUnknown*>(o)->Release();
    return o;
}

// PlOpen pieces (rewrite #161661)
static void PlCacheLine(UINT f, const PlHeader& w) {
    snprintf(g_plCache, sizeof g_plCache, "driver shader cache flags %X (%s%s%s%s%s), adapter %04X:%04X rev %X, UMD %u.%u.%u.%u", f,
             f & D3D12_SHADER_CACHE_SUPPORT_LIBRARY ? "library " : "", f & D3D12_SHADER_CACHE_SUPPORT_AUTOMATIC_INPROC_CACHE ? "in-proc " : "",
             f & D3D12_SHADER_CACHE_SUPPORT_AUTOMATIC_DISK_CACHE ? "disk " : "", f & D3D12_SHADER_CACHE_SUPPORT_DRIVER_MANAGED_CACHE ? "driver-managed " : "",
             f ? "" : "none", w.vendor, w.device, w.revision, (unsigned)(w.umd >> 48), (unsigned)(w.umd >> 32) & 0xFFFF,
             (unsigned)(w.umd >> 16) & 0xFFFF, (unsigned)w.umd & 0xFFFF);
    LOG("PL: %s", g_plCache);
}

// identity of this game build + device class, and the library path
static void PlIdentity(ID3D12Device* dev, PlHeader& w) {
    char cls[32];
    DevClass(dev, cls, sizeof cls);
    const Header jh = MakeHeader(cls);
    w.magic = kPlMagic;
    w.version = kPlVersion;
    w.exeStamp = jh.exeStamp;
    w.exeSize = jh.exeSize;
    memcpy(w.devClass, jh.devClass, sizeof w.devClass);
    CreateDirectoryW(g_cfg.folder.c_str(), nullptr);
    wchar_t wcls[32];
    MultiByteToWideChar(CP_UTF8, 0, cls + 3, -1, wcls, 32);  // "pj_win_dgpu_sm68" -> pl_win_dgpu_sm68.bin
    g_pl.path = g_cfg.folder + L"\\pl_" + wcls + L".bin";
}

static void PlPromoteFresh(const std::wstring& fresh) {
    if (GetFileAttributesW(fresh.c_str()) != INVALID_FILE_ATTRIBUTES) {
        HANDLE h = CreateFileW(fresh.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        PlHeader nh{};
        LARGE_INTEGER sz{};
        const bool good = h != INVALID_HANDLE_VALUE && GetFileSizeEx(h, &sz) && ReadAt(h, 0, &nh, sizeof nh) && nh.magic == kPlMagic &&
                          (uint64_t)sz.QuadPart == sizeof nh + nh.blobSize;
        if (h != INVALID_HANDLE_VALUE) CloseHandle(h);
        if (!good || !MoveFileExW(fresh.c_str(), g_pl.path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
            DeleteFileW(fresh.c_str());
    }
}

// validates, maps and loads the existing library file fh; on failure why says why
static void PlLoadFile(HANDLE fh, ID3D12Device1* d1, const PlHeader& w, ID3D12PipelineLibrary*& lib, const char*& why,
                       uint64_t& blobBytes) {
    g_pl.file = fh;
    PlHeader have{};
    LARGE_INTEGER sz{};
    if (!GetFileSizeEx(fh, &sz) || (uint64_t)sz.QuadPart < sizeof have || !ReadAt(fh, 0, &have, sizeof have)) {
        why = "file too short";
    } else if (have.magic != kPlMagic || have.version != kPlVersion) {
        why = "not a PL file / other PL version";
    } else if (have.exeStamp != w.exeStamp || have.exeSize != w.exeSize) {
        why = "other game build";
    } else if (memcmp(&have, &w, kPlIdent) != 0) {  // adapter ids + driver version + device class: rebuilt, never loaded
        pldev::Adapter ha{have.vendor, have.device, have.subsys, have.revision, have.umd},
            wa{w.vendor, w.device, w.subsys, w.revision, w.umd};
        const char* v = pldev::FileVerdict(ha, wa);
        static char b[160];
        snprintf(b, sizeof b, "%s (file %s %04X:%04X UMD %llX, now %s %04X:%04X UMD %llX)", v ? v : "other device class",
                 pldev::VendorName(have.vendor), have.vendor, have.device, (unsigned long long)have.umd, pldev::VendorName(w.vendor),
                 w.vendor, w.device, (unsigned long long)w.umd);
        why = b;
    } else if ((uint64_t)sz.QuadPart != sizeof have + have.blobSize || !have.blobSize || have.blobSize > g_cfg.plMaxBytes) {
        why = "size mismatch (cut or over PL_MaxMB)";
    } else {
        g_pl.map = CreateFileMappingW(fh, nullptr, PAGE_READONLY, 0, 0, nullptr);
        g_pl.view = g_pl.map ? static_cast<const uint8_t*>(MapViewOfFile(g_pl.map, FILE_MAP_READ, 0, 0, 0)) : nullptr;
        if (!g_pl.view) {
            why = "cannot map the file";
        } else if (!PlVerify(g_pl.view + sizeof have, have.blobSize, have)) {
            why = "checksum mismatch (corrupt file)";
        } else {
            const HRESULT h = PlCreate(d1, g_pl.view + sizeof have, (SIZE_T)have.blobSize, &lib);
            if (SUCCEEDED(h) && lib) {
                g_pl.fromFile = true;
                g_pl.fileEntries = have.entries;
                blobBytes = have.blobSize;
            } else {
                lib = nullptr;
                static char b[96];
                snprintf(b, sizeof b, "D3D12 refused the blob: %s (hr %08lX), rebuilt", pldev::RefusalName((uint32_t)h), (unsigned long)h);
                why = b;
            }
        }
    }
    if (!g_pl.fromFile) {
        g_pl.rebuilt = true;
        PlUnmap();
    }
}

static void PlPublish(ID3D12Device* dev, ID3D12PipelineLibrary* lib, ID3D12PipelineLibrary1*& lib1) {
    if (FAILED(lib->QueryInterface(__uuidof(ID3D12PipelineLibrary1), reinterpret_cast<void**>(&lib1)))) lib1 = nullptr;
    void* d2 = nullptr;
    if (SUCCEEDED(dev->QueryInterface(kIID_Device2, &d2)) && d2) static_cast<IUnknown*>(d2)->Release();  // pointer only
    g_pl.lib = lib;
    g_pl.lib1 = lib1;
    g_pl.dev = dev;
    g_pl.dev2 = d2;
}

static void PlLogOpened(int64_t t0, const char* why, uint64_t blobBytes) {
    const double ms = (double)(Qpc() - t0) * g_qpcMs;
    DevIdent(g_pl.dev, g_plIdGame, sizeof g_plIdGame);  // GH #291: compare with the hooked vtable line and the PSO owners
    DevIdent(g_pl.libOwner, g_plIdLib, sizeof g_plIdLib);  // #296: the device the library really belongs to
    LOG("PL: library device %s | game's device %s", g_plIdLib, g_plIdGame);
    if (g_pl.fromFile)
        LOG("PL: library %ls: %u boot pipelines, %.1f MB, mapped + verified in %.0f ms (+%.1f s after process start)", g_pl.path.c_str(),
            g_pl.fileEntries, (double)blobBytes / 1048576.0, ms, (double)(Qpc() - g_qpcStart) * g_qpcMs / 1000.0);
    else
        LOG("PL: new library (%s); boot pipelines are stored and written at the title (+%.1f s after process start)", why,
            (double)(Qpc() - g_qpcStart) * g_qpcMs / 1000.0);
}

// PlOpen: [PSOJournal] PL = 1 and a driver with pipeline-library support; false = PL off this session
static __forceinline bool PlOpenGate(const UINT f) {
    if (g_cfg.pl != 1) {
        g_plPhase = -1;
        return false;
    }
    if (!(f & D3D12_SHADER_CACHE_SUPPORT_LIBRARY)) {
        LOG("PL: the driver has no pipeline-library support - PL off for this session");
        g_plPhase = -1;
        return false;
    }
    return true;
}

// PlOpen: no library loaded from the file - create an empty one; false = creation failed, PL off this session
static __forceinline bool PlOpenCreate(ID3D12Device1* const& d1, ID3D12PipelineLibrary*& lib) {
    if (!lib) {
        const HRESULT h = PlCreate(d1, nullptr, 0, &lib);
        if (FAILED(h) || !lib) {
            LOG("PL: CreatePipelineLibrary failed (%s, hr %08lX) - PL off for this session", HrName(h), (unsigned long)h);
            d1->Release();
            PlUnmap();
            g_plPhase = -1;
            return false;
        }
    }
    return true;
}

// PlOpen: claims phase 1 (library ready); false = the boot gate passed while opening, the library is dropped
static __forceinline bool PlOpenClaim(ID3D12PipelineLibrary* const& lib, ID3D12PipelineLibrary1* const& lib1) {
    int expect = 0;
    if (!g_plPhase.compare_exchange_strong(expect, 1)) {  // the boot gate passed while opening: nothing to do any more
        g_pl.lib = nullptr;
        g_pl.lib1 = nullptr;
        if (lib1) lib1->Release();
        lib->Release();
        LOG("PL: the boot list ended before the library was ready - unused this session");
        return false;
    }
    return true;
}

// #296: decide which device the library must live on (psojournal_pldev_calc.h), re-create it on the device owning the game's
// PSOs when the game's device (a wrapper) put it elsewhere, and set loadsOk. lib = nullptr: PL off (logged).
static void PlRehome(ID3D12Device* dev, ID3D12PipelineLibrary*& lib, const char*& why) {
    const char* pwhy = "";
    void* owner = PlProbeOwner(dev, pwhy);  // one reference
    pldev::Dev game, po, lo;
    game.ptr = dev;
    game.luid = PlLuid(dev);
    po.ptr = owner;
    po.luid = PlLuid(owner);
    const pldev::Home home = pldev::Choose(game, po);
    lo.ptr = PlLibOwner(lib);
    lo.luid = PlLuid(const_cast<void*>(lo.ptr));
    bool loads = pldev::LoadsOk(home, game, po, lo);
    if (!loads && home.onOwner) {  // the wrapper keeps the library elsewhere: create it on the PSO owner itself
        ID3D12Device1* o1 = nullptr;
        ID3D12PipelineLibrary* lib2 = nullptr;
        HRESULT h = E_NOINTERFACE;
        if (SUCCEEDED(static_cast<IUnknown*>(owner)->QueryInterface(__uuidof(ID3D12Device1), reinterpret_cast<void**>(&o1))) && o1) {
            const PlHeader* hd = g_pl.fromFile ? reinterpret_cast<const PlHeader*>(g_pl.view) : nullptr;
            h = hd ? PlCreate(o1, g_pl.view + sizeof(PlHeader), (SIZE_T)hd->blobSize, &lib2) : PlCreate(o1, nullptr, 0, &lib2);
            if ((FAILED(h) || !lib2) && hd) {  // the owner refused the blob: a new library there (written at the title)
                lib2 = nullptr;
                g_pl.fromFile = false;
                g_pl.rebuilt = true;
                why = "the PSO owner device refused the cached blob";
                h = PlCreate(o1, nullptr, 0, &lib2);
            }
            o1->Release();
        }
        if (SUCCEEDED(h) && lib2) {
            lib->Release();
            lib = lib2;
            lo.ptr = PlLibOwner(lib);
            lo.luid = PlLuid(const_cast<void*>(lo.ptr));
            loads = pldev::LoadsOk(home, game, po, lo);
        } else {
            if (lib2) lib2->Release();
            LOG("PL: creating the library on the PSO owner device failed (hr %08lX) - it stays on the game's device", (unsigned long)h);
        }
    }
    g_pl.libOwner = const_cast<void*>(lo.ptr);
    g_pl.loadsOk = loads;
    char t[400];
    if (pldev::Line(t, sizeof t, home, game, po, lo, loads) > 0) LOG("%s%s%s", t, home.method == pldev::Method::Unverified ? " - " : "",
                                                                     home.method == pldev::Method::Unverified ? pwhy : "");
    if (owner) static_cast<IUnknown*>(owner)->Release();  // the library (and the wrapper) keep it alive
}

// Opens (validates, maps) or creates the library. PL init thread, once, for the first device.
void PlOpen(ID3D12Device* dev) {
    const int64_t t0 = Qpc();
    D3D12_FEATURE_DATA_SHADER_CACHE sc{};
    const bool scOk = SUCCEEDED(dev->CheckFeatureSupport(D3D12_FEATURE_SHADER_CACHE, &sc, sizeof sc));
    const UINT f = scOk ? (UINT)sc.SupportFlags : 0;
    PlHeader& w = g_pl.want;
    PlAdapter(dev->GetAdapterLuid(), w);
    PlCacheLine(f, w);
    if (!PlOpenGate(f)) return;
    ID3D12Device1* d1 = nullptr;
    if (FAILED(dev->QueryInterface(__uuidof(ID3D12Device1), reinterpret_cast<void**>(&d1))) || !d1) {
        LOG("PL: no ID3D12Device1 - PL off for this session");
        g_plPhase = -1;
        return;
    }
    PlIdentity(dev, w);
    const std::wstring fresh = g_pl.path + L".new";
    // a library written while the old one was mapped (previous session): promote it when its header is whole
    PlPromoteFresh(fresh);
    ID3D12PipelineLibrary* lib = nullptr;
    const char* why = "no library file yet";
    uint64_t blobBytes = 0;
    HANDLE fh = CreateFileW(g_pl.path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (fh != INVALID_HANDLE_VALUE) {
        PlLoadFile(fh, d1, w, lib, why, blobBytes);
    }
    if (!PlOpenCreate(d1, lib)) return;
    d1->Release();
    PlRehome(dev, lib, why);
    if (!lib) return;
    ID3D12PipelineLibrary1* lib1 = nullptr;
    PlPublish(dev, lib, lib1);
    if (!PlOpenClaim(lib, lib1)) return;
    PlLogOpened(t0, why, blobBytes);
}

DWORD WINAPI PlInitMain(LPVOID p) {
    ID3D12Device* dev = static_cast<ID3D12Device*>(p);
    try {
        PlOpen(dev);
    } catch (...) {
        LOG("PL: out of memory while opening the library - PL off for this session");
        int e = 0;
        g_plPhase.compare_exchange_strong(e, -1);
    }
    dev->Release();
    return 0;
}

HRESULT PlSerializeRaw(ID3D12PipelineLibrary* lib, void* buf, SIZE_T n) {
    __try {
        return lib->Serialize(buf, n);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return E_UNEXPECTED;
    }
}
SIZE_T PlSizeRaw(ID3D12PipelineLibrary* lib) {
    __try {
        return lib->GetSerializedSize();
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}

// PlSave: false (logged) when the library is empty or over PL_MaxMB
static __forceinline bool PlSaveSize(const SIZE_T& sz) {
    if (!sz || sz > g_cfg.plMaxBytes) {
        LOG("PL: library not written: %.1f MB (PL_MaxMB = %llu)", (double)sz / 1048576.0, (unsigned long long)(g_cfg.plMaxBytes >> 20));
        return false;
    }
    return true;
}

// PlSave: false (logged) when the save folder's disk lacks the library size + 256 MB
static __forceinline bool PlSaveDisk(const SIZE_T& sz, ULARGE_INTEGER& freeB) {
    if (GetDiskFreeSpaceExW(g_cfg.folder.c_str(), &freeB, nullptr, nullptr) && freeB.QuadPart < (uint64_t)sz + (256ull << 20)) {
        LOG("PL: library not written: %.1f MB needed, the disk has %.1f MB free", (double)sz / 1048576.0, (double)freeB.QuadPart / 1048576.0);
        return false;
    }
    return true;
}

// PlSave: fills the file header: blob size, its 128-bit sum and the entry count
static __forceinline void PlSaveHeader(PlHeader& hd, uint8_t* const& buf, const SIZE_T& sz, const uint64_t& stored) {
    hd.blobSize = sz;
    const Key k = Hash128(buf, sz);
    hd.sumA = k.a;
    hd.sumB = k.b;
    hd.entries = (uint32_t)std::min<uint64_t>(0xFFFFFFFFull, (g_pl.fromFile ? g_pl.fileEntries : 0) + stored);
}

// PlSave: writes header + blob to <path>.tmp in 16 MB pieces, flushes it, renames it over the target
static __forceinline void PlSaveWrite(const std::wstring& tmp, const std::wstring& target, PlHeader& hd, uint8_t* const& buf, const SIZE_T& sz, bool& ok) {
    HANDLE fh = CreateFileW(tmp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (fh != INVALID_HANDLE_VALUE) LowIo(fh);
    ok = fh != INVALID_HANDLE_VALUE && WriteAll(fh, 0, &hd, sizeof hd);
    for (uint64_t off = 0; ok && off < sz; off += 16u << 20) {
        const size_t n = (size_t)std::min<uint64_t>(16u << 20, sz - off);
        ok = WriteAll(fh, sizeof hd + off, buf + off, n);
    }
    if (ok) ok = FlushFileBuffers(fh) != 0;
    if (fh != INVALID_HANDLE_VALUE) CloseHandle(fh);
    if (ok) ok = MoveFileExW(tmp.c_str(), target.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0;
}

// writes the library (header + blob) to <path>.tmp, then renames it to <path> (or <path>.new while <path> is mapped)
void PlSave() {
    const uint64_t stored = g_plStored.load();
    if (!stored) return;
    const int64_t t0 = Qpc();
    const SIZE_T sz = PlSizeRaw(g_pl.lib);
    if (!PlSaveSize(sz)) return;
    ULARGE_INTEGER freeB{};
    if (!PlSaveDisk(sz, freeB)) return;
    uint8_t* buf = static_cast<uint8_t*>(VirtualAlloc(nullptr, sz, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
    if (!buf) {
        LOG("PL: library not written: no memory for %.1f MB", (double)sz / 1048576.0);
        return;
    }
    const HRESULT h = PlSerializeRaw(g_pl.lib, buf, sz);
    bool ok = SUCCEEDED(h);
    if (!ok) LOG("PL: Serialize failed (%s, hr %08lX) - library not written", HrName(h), (unsigned long)h);
    const std::wstring tmp = g_pl.path + L".tmp", target = g_pl.view ? g_pl.path + L".new" : g_pl.path;
    if (ok) {
        PlHeader hd = g_pl.want;
        PlSaveHeader(hd, buf, sz, stored);
        PlSaveWrite(tmp, target, hd, buf, sz, ok);
        if (!ok) {
            LOG("PL: writing %ls failed (error %lu) - library not written", target.c_str(), GetLastError());
            DeleteFileW(tmp.c_str());
        } else {
            LOG("PL: library written: %u boot pipelines, %.1f MB in %.0f ms -> %ls%s", hd.entries, (double)sz / 1048576.0,
                (double)(Qpc() - t0) * g_qpcMs, target.c_str(), g_pl.view ? " (replaces the current file at the next launch)" : "");
        }
    }
    VirtualFree(buf, 0, MEM_RELEASE);
}

void LogBoot() {
    const double s = g_qpcMs / 1000.0;
    const uint64_t n = g_bN.load(), loaded = g_plLoaded.load();
    const int64_t first = g_bFirst.load(), last = g_bLast.load(), dev = g_devQpc.load();
    LOG("boot PSO list: %llu engine creates on %u thread(s), first +%.2f s, last +%.2f s after process start (device +%.2f s, gate "
        "+%.2f s) = %.2f s wall; create calls %.2f thread-s (avg %.2f ms, max %.1f ms)",
        (unsigned long long)n, g_bThreads.load(), first ? (double)(first - g_qpcStart) * s : 0.0,
        last ? (double)(last - g_qpcStart) * s : 0.0, dev ? (double)(dev - g_qpcStart) * s : 0.0, (double)(Qpc() - g_qpcStart) * s,
        first && last ? (double)(last - first) * s : 0.0, (double)g_bTicks.load() * s, n ? (double)g_bTicks.load() * g_qpcMs / (double)n : 0.0,
        (double)g_bMax.load() * g_qpcMs);
    if (g_cfg.pl)
        LOG("PL = %d: %llu loaded from the library (avg %.3f ms), %llu not in it, %llu stored, %llu before the library was ready, "
            "%llu load / %llu store errors%s",
            g_cfg.pl, (unsigned long long)loaded, loaded ? (double)g_plLoadTicks.load() * g_qpcMs / (double)loaded : 0.0,
            (unsigned long long)g_plMiss.load(), (unsigned long long)g_plStored.load(), (unsigned long long)g_plEarly.load(),
            (unsigned long long)g_plLoadErr.load(), (unsigned long long)g_plStoreErr.load(),
            g_cfg.pl == 2 ? " (installed + off: timing only)" : g_plBroken ? " - stopped after an exception" : "");
    if (g_cfg.pl == 1) {  // GH #291: why boot creates were passed over, and the devices when a PSO had another owner
        plskip::Counts c;
        c.prep = g_plSkipPrep.load(), c.hr = g_plSkipHr.load(), c.phase = g_plSkipPhase.load(), c.lib1 = g_plSkipLib1.load();
        c.qi = g_plSkipQi.load(), c.owner = g_plSkipOwner.load(), c.newlib = g_plSkipNewLib.load(), c.dev = g_plSkipDev.load();
        c.noload = g_plSkipNoLoad.load();
        char t[400];
        if (plskip::Text(t, sizeof t, c) > 0) LOG("%s", t);
        // creates answered from the library need no store: a launch that loaded everything is no "nothing stored" case
        if (const char* v = plskip::Verdict(n > loaded ? n - loaded : 0, g_plStored.load(), c)) LOG("PL: nothing stored: %s", v);
        if (g_plIdOnce.load() == 2)
            LOG("PL: devices - library owner %s | game's device %s | creating %s | PSO owner %s", g_plIdLib[0] ? g_plIdLib : "?",
                g_plIdGame[0] ? g_plIdGame : "?", g_plIdSelf, g_plIdOwner);
    }
}

// the boot gate passed: close the library (no more loads / stores), log the boot list, write the library when it grew
DWORD WINAPI PlCloseMain(LPVOID) {
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_LOWEST);  // low CPU, low (not very low) I/O: see WriterMain (#160246)
    AcquireSRWLockExclusive(&g_plLock);
    const int was = g_plPhase.exchange(2);
    ReleaseSRWLockExclusive(&g_plLock);
    LogBoot();
    if (was == 1) {
        try {
            if (!g_plBroken) PlSave();
        } catch (...) {
            LOG("PL: out of memory while writing the library");
        }
        if (g_pl.lib1) g_pl.lib1->Release();
        if (g_pl.lib) g_pl.lib->Release();  // the mapped blob stays (PSOs loaded from it may still refer to it)
        g_pl.lib1 = nullptr;
        g_pl.lib = nullptr;
    }
    g_plDone = 1;
    return 0;
}
void OnBootDone() {
    if (!g_cfg.pl) return;
    HANDLE t = CreateThread(nullptr, 0, PlCloseMain, nullptr, 0, nullptr);
    if (t) CloseHandle(t);
}

}  // namespace detail
}  // namespace pj
