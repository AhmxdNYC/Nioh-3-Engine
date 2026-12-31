// vrs_capture.cpp - VRS per-PSO metadata (rewrite M5 F6). pso_client.cpp calls OnPsoCreated from its
// observer on the Pso tool (after the create and its PSO tracking).
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <d3d12.h>
#include <d3dcompiler.h>
#include <cstring>
#include <string>
#include <unordered_map>

#include "vrs_capture.h"
#include "vrs_selective.h"
#include "vrs_dxc.h"

namespace vrscap {
namespace {

// container-key hash (the mix of psokey::KeyHash), for the per-digest pixel-shader verdict cache
struct KeyHash {
    size_t operator()(const ShaderKey& k) const { return (size_t)(k.a ^ (k.b * 0x9E3779B97F4A7C15ull) ^ k.fnv); }
};

// Only creation-time work, cached by digest. Unsupported streams remain fine.
bool VrsPixelSafe(const D3D12_SHADER_BYTECODE& ps, const PsoReader& r) {
    using Disasm = HRESULT(WINAPI*)(LPCVOID, SIZE_T, UINT, LPCSTR, ID3DBlob**);
    static const Disasm disasm = []() -> Disasm {
        HMODULE m=LoadLibraryExW(L"d3dcompiler_47.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
        return m ? reinterpret_cast<Disasm>(GetProcAddress(m,"D3DDisassemble")) : nullptr;
    }();
    if (!ps.pShaderBytecode || !ps.BytecodeLength || ps.BytecodeLength > (16u<<20)) return false;
    // Cache by the validated shader container digest, using the existing key parser.
    ShaderKey bi{}; if (!r.key(ps.pShaderBytecode, ps.BytecodeLength, &bi)) return false;
    static SRWLOCK lock=SRWLOCK_INIT;
    static std::unordered_map<ShaderKey,bool,KeyHash> cache;
    AcquireSRWLockShared(&lock); auto it=cache.find(bi);
    if (it!=cache.end()) { bool ok=it->second; ReleaseSRWLockShared(&lock); return ok; }
    ReleaseSRWLockShared(&lock);
    ID3DBlob* text=nullptr; bool ok=false;
    if (bi.dxil) {
        std::string dxil;
        ok=vrsdxc::Text(ps.pShaderBytecode,ps.BytecodeLength,dxil) && vrsselect::PixelDxilTextSafe(dxil.c_str());
    } else if (disasm && SUCCEEDED(disasm(ps.pShaderBytecode, ps.BytecodeLength, 0, nullptr, &text)) && text) {
        ok=vrsselect::PixelTextSafe(static_cast<const char*>(text->GetBufferPointer())); text->Release();
    }
    AcquireSRWLockExclusive(&lock); cache.emplace(bi,ok); ReleaseSRWLockExclusive(&lock);
    return ok;
}
}  // namespace

void OnPsoCreated(HRESULT hr, void** pp, const D3D12_GRAPHICS_PIPELINE_STATE_DESC* d, bool replaced, const PsoReader& r) {
    if (FAILED(hr) || !pp || !*pp) return;
    vrsselect::Meta m;
    D3D12_GRAPHICS_PIPELINE_STATE_DESC copy{};
    if (d && r.copy(&copy,d,sizeof copy)) {
        m=vrsselect::Describe(copy,false);
        vrsselect::DescribeInput(m,copy.InputLayout,r.copy);
        ShaderKey vs{};
        if(copy.VS.pShaderBytecode && copy.VS.BytecodeLength && copy.VS.BytecodeLength<=(16u<<20) &&
           r.key(copy.VS.pShaderBytecode,copy.VS.BytecodeLength,&vs)) {
            memcpy(m.vsHash,&vs.a,8); memcpy(m.vsHash+2,&vs.b,8);
            m.worldVs=!vs.fnv ? vrsselect::ClassifyWorldVsExpanded(m.vsHash) : 0u;
        }
        // Don't disassemble excluded post/UI/blend pipelines merely for VRS.
        if ((m.reject & vrsselect::Shader) && !(m.reject & ~vrsselect::Shader) && VrsPixelSafe(copy.PS,r)) {
            m.reject &= ~vrsselect::Shader; m.shaderPolicy=1;
        }
    }
    // If shader replacement is active the original description is not authoritative.
    if (replaced) m.reject |= vrsselect::Unknown;
    else if (d && (m.shadowBlur=vrsselect::ShadowBlurKind(copy,r.copy))!=0) InterlockedIncrement(&vrsselect::g_shadowBlurPsos);
    static_cast<ID3D12PipelineState*>(*pp)->SetPrivateData(vrsselect::kMeta,sizeof m,&m);
    InterlockedIncrement(&vrsselect::g_psoCreates);  // before the game gets the pipeline
}
}  // namespace vrscap
