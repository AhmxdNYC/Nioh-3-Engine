// fwarp_shaders.cpp - FrameWarp: the HLSL source, its one-time compile, and typeless -> typed formats.
#include "fwarp_internal.h"

namespace fwarp {

// ---- DXGI format helpers (safe for TYPELESS swapchain / HUD-less / R8 UI mask resources) -----------------------------
DXGI_FORMAT ResolveSrvFormat(DXGI_FORMAT f) {
    switch (f) {
        case DXGI_FORMAT_R8G8B8A8_TYPELESS: return DXGI_FORMAT_R8G8B8A8_UNORM;
        case DXGI_FORMAT_B8G8R8A8_TYPELESS: return DXGI_FORMAT_B8G8R8A8_UNORM;
        case DXGI_FORMAT_R10G10B10A2_TYPELESS: return DXGI_FORMAT_R10G10B10A2_UNORM;
        case DXGI_FORMAT_R16G16B16A16_TYPELESS: return DXGI_FORMAT_R16G16B16A16_FLOAT;
        case DXGI_FORMAT_R8_TYPELESS: return DXGI_FORMAT_R8_UNORM;
        case DXGI_FORMAT_R16_TYPELESS: return DXGI_FORMAT_R16_UNORM;
        case DXGI_FORMAT_R32_TYPELESS: return DXGI_FORMAT_R32_FLOAT;
        default: return f;
    }
}

DXGI_FORMAT ResolveRtvFormat(DXGI_FORMAT f) {
    return ResolveSrvFormat(f);
}

namespace {
// ---- HLSL Shaders (Mode A single-source warp + Mode B HUD-less / R8 UI-mask composite warp) --------------------------
const char* kHlsl = R"(
cbuffer W : register(b0) {
    float4 eyeD; float4 fD; float4 rD; float4 uD;
    float4 eyeS; float4 fS; float4 rS; float4 uS;
    float4 pivot; float4 tans;
};
Texture2D src : register(t0);
Texture2D uiSrc : register(t1);
Texture2D uiMask : register(t2);
SamplerState lin : register(s0);
SamplerState pt  : register(s1);
struct V { float4 pos : SV_Position; float2 uv : TEXCOORD0; };
V vs_main(uint id : SV_VertexID) {
    V o; float2 t = float2((id << 1) & 2, id & 2);
    o.uv = t; o.pos = float4(t * float2(2, -2) + float2(-1, 1), 0, 1); return o;
}
float2 WarpUv(float2 uv) {
    float2 ndc = float2(uv.x * 2 - 1, 1 - uv.y * 2);
    float3 d = fD.xyz + ndc.x * tans.x * rD.xyz + ndc.y * tans.y * uD.xyz;
    float den = dot(d, fS.xyz);
    float2 suv = uv;
    if (den > 1e-4) {
        float t = dot(pivot.xyz - eyeD.xyz, fS.xyz) / den;
        if (t > 0) {
            float3 v = eyeD.xyz + t * d - eyeS.xyz;
            float z = dot(v, fS.xyz);
            if (z > 1e-3) {
                float2 s = float2(dot(v, rS.xyz) / (z * tans.x), dot(v, uS.xyz) / (z * tans.y));
                suv = float2(s.x * 0.5 + 0.5, 0.5 - s.y * 0.5);
            }
        }
    }
    return suv;
}
float4 ps_main(V i) : SV_Target {
    return src.SampleLevel(lin, WarpUv(i.uv), 0);
}
float4 ps_fg_main(V i) : SV_Target {
    float2 suv = WarpUv(i.uv);
    float4 warped = src.SampleLevel(lin, suv, 0);
    if (tans.z > 0.5) {
        float m = saturate(uiMask.SampleLevel(pt, i.uv, 0).r);
        if (m > 0.01) {
            float4 ui = uiSrc.SampleLevel(pt, i.uv, 0);
            return lerp(warped, ui, m);
        }
    }
    return warped;
}
)";
}  // namespace

ID3DBlob* g_vs = nullptr;
ID3DBlob* g_ps = nullptr;
ID3DBlob* g_psFg = nullptr;

namespace {
SRWLOCK g_shaderLock = SRWLOCK_INIT;
}  // namespace

bool CompileShaders() {
    AcquireSRWLockExclusive(&g_shaderLock);
    const bool ready = (g_vs && g_ps && g_psFg);
    if (ready) {
        ReleaseSRWLockExclusive(&g_shaderLock);
        return true;
    }
    HMODULE m = LoadLibraryW(L"d3dcompiler_47.dll");
    using Fn = HRESULT(WINAPI*)(LPCVOID, SIZE_T, LPCSTR, const D3D_SHADER_MACRO*, ID3DInclude*, LPCSTR, LPCSTR, UINT,
                                UINT, ID3DBlob**, ID3DBlob**);
    auto fn = m ? reinterpret_cast<Fn>(GetProcAddress(m, "D3DCompile")) : nullptr;
    if (!fn) {
        ReleaseSRWLockExclusive(&g_shaderLock);
        FLOG("d3dcompiler_47.dll / D3DCompile not found - off");
        return false;
    }
    auto comp = [&](const char* entry, const char* target, ID3DBlob** out) -> bool {
        if (*out) return true;
        ID3DBlob* err = nullptr;
        HRESULT hr = fn(kHlsl, std::strlen(kHlsl), "fwarp", nullptr, nullptr, entry, target,
                        D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, out, &err);
        if (FAILED(hr)) {
            FLOG("shader %s compile failed: %s", entry, err ? static_cast<const char*>(err->GetBufferPointer()) : "");
            Rel(err);
            return false;
        }
        Rel(err);
        return true;
    };
    const bool ok = comp("vs_main", "vs_5_0", &g_vs) && comp("ps_main", "ps_5_0", &g_ps) &&
                    comp("ps_fg_main", "ps_5_0", &g_psFg);
    ReleaseSRWLockExclusive(&g_shaderLock);
    return ok;
}

}  // namespace fwarp
