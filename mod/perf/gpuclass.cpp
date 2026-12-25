// gpuclass.cpp - see gpuclass.h.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <d3d12.h>
#include <dxgi1_4.h>

#include "gpuclass.h"

namespace gpuclass {
namespace {

// The few Vulkan declarations needed (vulkan_core.h; x64 has one calling convention).
struct VkAppInfo { int32_t sType; const void* next; const char* app; uint32_t appVer; const char* engine; uint32_t engineVer, apiVer; };
struct VkInstInfo { int32_t sType; const void* next; uint32_t flags; const VkAppInfo* app; uint32_t layers; const char* const* layerNames; uint32_t exts; const char* const* extNames; };
struct VkIdProps { int32_t sType; void* next; uint8_t deviceUuid[16], driverUuid[16], luid[8]; uint32_t nodeMask, luidValid; };
struct VkProps2 { int32_t sType; void* next; uint32_t apiVersion, driverVersion, vendor, device; int32_t type; uint8_t rest[2048]; };  // room to spare
constexpr int32_t kStAppInfo = 0, kStInstInfo = 1, kStProps2 = 1000059001, kStIdProps = 1000071004;
using VoidFn = void (*)();
using GetProcFn = VoidFn (*)(void* inst, const char* name);
using CreateFn = int32_t (*)(const VkInstInfo*, const void*, void**);
using DestroyFn = void (*)(void*, const void*);
using EnumFn = int32_t (*)(void*, uint32_t*, void**);
using Props2Fn = void (*)(void*, VkProps2*);

// The GPU type Vulkan gives for the GPU with this LUID. An instance of its own: vkd3d-proton's handles belong to whichever Vulkan
// DLL it loaded and must not reach another one.
int VulkanType(const LUID& luid, uint32_t vendor, uint32_t device) {
    HMODULE m = LoadLibraryW(L"winevulkan.dll");  // vkd3d-proton's order: past overlays that hook vulkan-1
    if (!m) m = LoadLibraryW(L"vulkan-1.dll");
    const auto get = m ? reinterpret_cast<GetProcFn>(GetProcAddress(m, "vkGetInstanceProcAddr")) : nullptr;
    const auto create = get ? reinterpret_cast<CreateFn>(get(nullptr, "vkCreateInstance")) : nullptr;
    if (!create) return -1;
    VkAppInfo app{};
    app.sType = kStAppInfo;
    app.apiVer = 1u << 22 | 1u << 12;  // 1.1: vkGetPhysicalDeviceProperties2
    VkInstInfo info{};
    info.sType = kStInstInfo;
    info.app = &app;
    void* inst = nullptr;
    if (create(&info, nullptr, &inst) != 0 || !inst) return -1;
    const auto destroy = reinterpret_cast<DestroyFn>(get(inst, "vkDestroyInstance"));
    const auto list = reinterpret_cast<EnumFn>(get(inst, "vkEnumeratePhysicalDevices"));
    const auto props = reinterpret_cast<Props2Fn>(get(inst, "vkGetPhysicalDeviceProperties2"));
    int type = -1;
    void* pd[16] = {};
    uint32_t n = 16;
    if (list && props && list(inst, &n, pd) >= 0) {  // VK_INCOMPLETE (5) is fine
        VkGpu g[16];
        for (uint32_t i = 0; i < n; ++i) {
            VkIdProps id{};
            id.sType = kStIdProps;
            VkProps2 p{};
            p.sType = kStProps2;
            p.next = &id;
            props(pd[i], &p);
            g[i].type = p.type;
            g[i].vendor = p.vendor;
            g[i].device = p.device;
            g[i].luidValid = id.luidValid != 0;
            memcpy(g[i].luid, id.luid, sizeof g[i].luid);
        }
        type = PickType(g, n, reinterpret_cast<const uint8_t*>(&luid), vendor, device);
    }
    if (destroy) destroy(inst, nullptr);
    return type;
}

// Memory sizes and ids for the log and for PickType. Only once dxgi.dll is in the process: loading the system one first would
// keep a wrapper in the game folder from being loaded.
void ReadDxgi(const LUID& luid, Facts& f) {
    if (!GetModuleHandleW(L"dxgi.dll")) return;
    wchar_t path[MAX_PATH];
    const UINT n = GetSystemDirectoryW(path, MAX_PATH);
    if (!n || n + 10 >= MAX_PATH || wcscat_s(path, L"\\dxgi.dll")) return;
    HMODULE m = LoadLibraryW(path);
    const auto create = m ? reinterpret_cast<HRESULT(WINAPI*)(REFIID, void**)>(GetProcAddress(m, "CreateDXGIFactory1")) : nullptr;
    IDXGIFactory4* fac = nullptr;
    if (!create || FAILED(create(IID_PPV_ARGS(&fac))) || !fac) return;
    IDXGIAdapter1* a = nullptr;
    DXGI_ADAPTER_DESC1 d{};
    if (SUCCEEDED(fac->EnumAdapterByLuid(luid, IID_PPV_ARGS(&a))) && a) {
        if (SUCCEEDED(a->GetDesc1(&d))) {
            f.vendor = d.VendorId;
            f.device = d.DeviceId;
            f.dedicated = d.DedicatedVideoMemory;
            f.shared = d.SharedSystemMemory;
        }
        a->Release();
    }
    fac->Release();
}

SRWLOCK g_lock = SRWLOCK_INIT;
bool g_read = false;
LUID g_luid{};
int g_class = kUnknown;

}  // namespace

Facts Read(ID3D12Device* dev, bool alwaysAskVulkan) {
    Facts f;
    HMODULE nt = GetModuleHandleW(L"ntdll.dll");
    f.wine = nt && GetProcAddress(nt, "wine_get_version") != nullptr;
    D3D12_FEATURE_DATA_ARCHITECTURE arch{};
    if (SUCCEEDED(dev->CheckFeatureSupport(D3D12_FEATURE_ARCHITECTURE, &arch, sizeof arch))) {
        f.uma = arch.UMA ? 1 : 0;
        f.coherent = arch.CacheCoherentUMA ? 1 : 0;
    }
    const LUID luid = dev->GetAdapterLuid();
    ReadDxgi(luid, f);
    if (f.wine || alwaysAskVulkan) f.vkType = VulkanType(luid, f.vendor, f.device);
    return f;
}

int Of(ID3D12Device* dev, LogFn log) {
    if (!dev) return kUnknown;
    const LUID luid = dev->GetAdapterLuid();
    AcquireSRWLockExclusive(&g_lock);
    if (!g_read || memcmp(&luid, &g_luid, sizeof luid)) {
        const Facts f = Read(dev);
        g_class = Decide(f);
        g_luid = luid;
        g_read = true;
        char line[256];
        Line(f, line, sizeof line);
        if (log) log("%s", line);
    }
    const int cls = g_class;
    ReleaseSRWLockExclusive(&g_lock);
    return cls;
}

int OfDefault(LogFn log) {
    static volatile LONG known = kUnknown;  // the default GPU stays the same while the game runs
    if (known != kUnknown) return known;
    HMODULE m = LoadLibraryW(L"d3d12.dll");
    const auto create = m ? reinterpret_cast<PFN_D3D12_CREATE_DEVICE>(GetProcAddress(m, "D3D12CreateDevice")) : nullptr;
    ID3D12Device* dev = nullptr;
    if (!create || FAILED(create(nullptr, D3D_FEATURE_LEVEL_11_0, IID_PPV_ARGS(&dev))) || !dev) return kUnknown;
    const int cls = Of(dev, log);
    dev->Release();
    InterlockedExchange(&known, cls);
    return cls;
}

}  // namespace gpuclass
