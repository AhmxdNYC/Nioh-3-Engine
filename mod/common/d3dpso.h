// d3dpso.h - D3D12 PSO-stream and device-hook knowledge shared by the Pso tool, fpsshader, psojournal and gimerge (rewrite M5 F8).
// One copy of: the interface IIDs they query, and the inner size / alignment of each pipeline-state stream subobject
// (CD3DX12_PIPELINE_STATE_STREAM_SUBOBJECT: pointer-aligned { type; inner } records).
#pragma once
#include <windows.h>
#include <d3d12.h>

#include <cstddef>
#include <cstdint>
#include <type_traits>

namespace d3dpso {

// Interface IIDs (values from d3d12.h, spelled out: no dxguid.lib / __uuidof needed).
inline constexpr GUID kIID_Device = {0x189819f1, 0x1db6, 0x4b57, {0xbe, 0x54, 0x18, 0x21, 0x33, 0x9b, 0x85, 0xf7}};
inline constexpr GUID kIID_Device1 = {0x77acce80, 0x638e, 0x4e65, {0x88, 0x95, 0xc1, 0xf2, 0x33, 0x86, 0x86, 0x3e}};
inline constexpr GUID kIID_Device2 = {0x30baa41e, 0xb15b, 0x475c, {0xa0, 0xbb, 0x1a, 0xf5, 0xc5, 0xb6, 0x43, 0x28}};
inline constexpr GUID kIID_Library1 = {0x80eabf42, 0x2568, 0x4e5e, {0xbd, 0x82, 0xc3, 0x7f, 0x86, 0x96, 0x1d, 0xc3}};
inline constexpr GUID kIID_Pso = {0x765a30f3, 0xf624, 0x4c6f, {0xa8, 0x28, 0xac, 0xe9, 0x48, 0x62, 0x24, 0x45}};     // ID3D12PipelineState
inline constexpr GUID kIID_RootSig = {0xc54a6b66, 0x72df, 0x4ee8, {0x8b, 0xe5, 0xa9, 0x46, 0xa1, 0x42, 0x92, 0x14}};  // ID3D12RootSignature

// Inner size / alignment of stream subobject `type`; false = unknown (the caller leaves that PSO alone).
// newerTypes: also accept the Agility SDK types 26-29 (sizes from the 1.613 d3d12.h). ShaderSwap rewrites streams that carry
// them; the journal (psojournal) does not serialize them, so it passes false and skips such a PSO.
// Types the engine uses: 0, 2, 8-11, 14-18, 24, 25 (CreateGfxPso 9290D8 mesh path).
inline bool InnerLayout(uint32_t type, size_t& size, size_t& align, bool newerTypes) {
    switch (type) {
        case 0: size = sizeof(void*); align = alignof(void*); return true;                      // ROOT_SIGNATURE
        case 1: case 2: case 3: case 4: case 5: case 6: case 24: case 25:                       // VS PS DS HS GS CS AS MS
            size = sizeof(D3D12_SHADER_BYTECODE); align = alignof(D3D12_SHADER_BYTECODE); return true;
        case 7: size = sizeof(D3D12_STREAM_OUTPUT_DESC); align = alignof(D3D12_STREAM_OUTPUT_DESC); return true;
        case 8: size = sizeof(D3D12_BLEND_DESC); align = alignof(D3D12_BLEND_DESC); return true;
        case 9: case 13: case 14: case 16: case 18: case 20: size = 4; align = 4; return true;  // UINT / enums / format
        case 10: size = sizeof(D3D12_RASTERIZER_DESC); align = alignof(D3D12_RASTERIZER_DESC); return true;
        case 11: size = sizeof(D3D12_DEPTH_STENCIL_DESC); align = alignof(D3D12_DEPTH_STENCIL_DESC); return true;
        case 12: size = sizeof(D3D12_INPUT_LAYOUT_DESC); align = alignof(D3D12_INPUT_LAYOUT_DESC); return true;
        case 15: size = sizeof(D3D12_RT_FORMAT_ARRAY); align = alignof(D3D12_RT_FORMAT_ARRAY); return true;
        case 17: size = sizeof(DXGI_SAMPLE_DESC); align = alignof(DXGI_SAMPLE_DESC); return true;
        case 19: size = sizeof(D3D12_CACHED_PIPELINE_STATE); align = alignof(D3D12_CACHED_PIPELINE_STATE); return true;
        case 21: size = sizeof(D3D12_DEPTH_STENCIL_DESC1); align = alignof(D3D12_DEPTH_STENCIL_DESC1); return true;
        case 22: size = sizeof(D3D12_VIEW_INSTANCING_DESC); align = alignof(D3D12_VIEW_INSTANCING_DESC); return true;
        case 26: if (!newerTypes) return false; size = 56; align = 4; return true;                // DEPTH_STENCIL2
        case 27: if (!newerTypes) return false; size = 44; align = 4; return true;                // RASTERIZER1
        case 28: if (!newerTypes) return false; size = 40; align = 4; return true;                // RASTERIZER2
        case 29: if (!newerTypes) return false; size = 2 * sizeof(void*); align = alignof(void*); return true;  // SERIALIZED_ROOT_SIGNATURE
        default: return false;
    }
}

// ---- device / library vtable hooking (the Pso tool, psojournal) ----------------------------------------------------------

// True when `o` answers `iid` through the same vtable `vt` (then the methods of that interface sit in `vt`).
inline bool SameVt(IUnknown* o, const GUID& iid, void** vt) {
    void* q = nullptr;
    if (FAILED(o->QueryInterface(iid, &q)) || !q) return false;
    const bool same = *static_cast<void***>(q) == vt;
    static_cast<IUnknown*>(q)->Release();
    return same;
}

// The device's vtables: hookVt(ID3D12Device), then hookVt(ID3D12Device2) when Device2 comes through a different vtable
// (not seen in practice). Nothing when obj is not a device.
template <class F>
void ForEachDeviceVt(IUnknown* obj, F&& hookVt) {
    void* dev = nullptr;
    if (FAILED(obj->QueryInterface(kIID_Device, &dev)) || !dev) return;
    IUnknown* d = static_cast<IUnknown*>(dev);
    hookVt(d);
    void* d2 = nullptr;
    if (SUCCEEDED(d->QueryInterface(kIID_Device2, &d2)) && d2) {
        if (*static_cast<void***>(d2) != *reinterpret_cast<void***>(d)) hookVt(static_cast<IUnknown*>(d2));
        static_cast<IUnknown*>(d2)->Release();
    }
    d->Release();
}

// Hook sets are templates over a compile-time set index (each set has its own trampolines). WithSet<N>(i, f) calls
// f(std::integral_constant<int, i>) for i < N - 1 and the last set for every i >= N - 1 (the callers check i < N first).
template <int N, int I = 0, class F>
void WithSet(long i, F&& f) {
    if constexpr (I == N - 1) {
        f(std::integral_constant<int, I>{});
    } else {
        if (i == I) return f(std::integral_constant<int, I>{});
        WithSet<N, I + 1>(i, f);
    }
}

}  // namespace d3dpso
