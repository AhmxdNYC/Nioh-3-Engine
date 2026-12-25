// gpuclass.h - is the graphics card integrated (an APU, a handheld) or discrete? The one place in EngineFix that answers it:
// the World shading defaults (ef_config.cpp), CbvMirror's auto mode, the upload-heap move and the Resizable BAR check ask here.
//
// Windows: D3D12's own UMA flag. The driver sets it for every integrated GPU, whatever memory the BIOS carved out for it.
// Proton: that flag cannot be used alone. vkd3d-proton says UMA only when EVERY Vulkan memory type is host-visible
// (d3d12_device_is_uma), and Mesa offers a device-local-only type on integrated GPUs too, so an Ally or a Steam Deck reads
// "not UMA". The memory sizes do not help: Mesa reports most of the shared RAM as dedicated. Vulkan itself says what the
// device is (VkPhysicalDeviceType), for every maker, so under Wine that is asked. No names, no id lists, no size limits.
#pragma once
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>

struct ID3D12Device;

namespace gpuclass {

constexpr int kUnknown = -1, kDiscrete = 0, kIntegrated = 1;
constexpr int kVkIntegrated = 1, kVkDiscrete = 2, kVkCpu = 4;  // VkPhysicalDeviceType

struct Facts {
    bool wine = false;
    int uma = -1, coherent = -1;       // D3D12_FEATURE_ARCHITECTURE: 1 / 0, -1 = not answered
    int vkType = -1;                   // VkPhysicalDeviceType of the same GPU, -1 = not asked or not found
    uint32_t vendor = 0, device = 0;   // from DXGI, only logged and used to find the GPU in Vulkan's list
    uint64_t dedicated = 0, shared = 0;  // bytes from DXGI, only logged
};

inline int Decide(const Facts& f) {
    if (f.vkType == kVkIntegrated) return kIntegrated;
    if (f.vkType == kVkDiscrete) return kDiscrete;
    if (f.uma == 1) return kIntegrated;
    if (f.uma == 0 && !f.wine) return kDiscrete;
    return kUnknown;  // under Wine "not UMA" alone proves nothing
}

inline const char* Name(int cls) { return cls == kIntegrated ? "integrated" : cls == kDiscrete ? "discrete" : "unknown"; }

inline void Line(const Facts& f, char* out, size_t n) {
    const auto yn = [](int v) { return v < 0 ? "n/a" : v ? "yes" : "no"; };
    char vk[24];
    if (f.vkType < 0) snprintf(vk, sizeof vk, "%s", f.wine ? "n/a" : "not asked");
    else if (f.vkType == kVkIntegrated || f.vkType == kVkDiscrete) snprintf(vk, sizeof vk, "%s", f.vkType == kVkIntegrated ? "integrated" : "discrete");
    else snprintf(vk, sizeof vk, "other (%d)", f.vkType);
    snprintf(out, n, "GPU class: %s (%s; UMA %s, CacheCoherentUMA %s, Vulkan type %s, dedicated %llu MB, shared %llu MB, id %04X:%04X)",
             Name(Decide(f)), f.wine ? "Wine / Proton" : "Windows", yn(f.uma), yn(f.coherent), vk,
             (unsigned long long)(f.dedicated >> 20), (unsigned long long)(f.shared >> 20), f.vendor, f.device);
}

// One entry of Vulkan's device list, and the type of the one that is the D3D12 device's GPU: by LUID, else by vendor and device id,
// else (ids hidden by a DXVK option) only if every GPU in the list has the same type. -1 = cannot tell.
struct VkGpu {
    int type = -1;
    bool luidValid = false;
    uint8_t luid[8] = {};
    uint32_t vendor = 0, device = 0;
};
inline int PickType(const VkGpu* g, size_t n, const uint8_t luid[8], uint32_t vendor, uint32_t device) {
    for (size_t i = 0; i < n; ++i) if (g[i].luidValid && !memcmp(g[i].luid, luid, 8)) return g[i].type;
    for (size_t i = 0; i < n; ++i) if (vendor && g[i].vendor == vendor && g[i].device == device) return g[i].type;
    int type = -1;
    for (size_t i = 0; i < n; ++i) {
        if (g[i].type == kVkCpu) continue;  // a software renderer in the list
        if (type >= 0 && g[i].type != type) return -1;
        type = g[i].type;
    }
    return type;
}

using LogFn = void (*)(const char* fmt, ...);

Facts Read(ID3D12Device* dev, bool alwaysAskVulkan = false);  // true: on Windows too (gpuclass_test --show)
// kIntegrated / kDiscrete / kUnknown. Read once per GPU and kept; the first read writes Line() to the log. Not from DllMain.
int Of(ID3D12Device* dev, LogFn log);
// The GPU D3D12CreateDevice(nullptr) uses, as the game does: a throw-away device straight from d3d12.dll.
int OfDefault(LogFn log);

}  // namespace gpuclass
