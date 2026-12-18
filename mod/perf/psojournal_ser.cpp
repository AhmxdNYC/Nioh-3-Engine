// psojournal_ser.cpp - PJ desc serialization (rewrite M5 F10 split of psojournal.cpp): an engine PSO desc -> the
// journal record (format: psojournal.cpp header). Engine thread, inside the hook before the create.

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

namespace pj {
namespace detail {

// ---- serialization (engine thread, inside the hook after the create succeeded) ---------------------------------------------
bool ShaderKey(const void* p, size_t len, Key& k) {
    uint8_t h[20];
    if (len >= 20 && SafeCopy(h, p, 20) && !memcmp(h, "DXBC", 4)) {
        memcpy(&k.a, h + 4, 8);
        memcpy(&k.b, h + 12, 8);
        if (!k.zero()) return true;
    }
    std::vector<uint8_t> tmp(len);
    if (!SafeCopy(tmp.data(), p, len)) return false;
    k = Hash128(tmp.data(), len);
    k.b ^= 0x5A5A5A5A5A5A5A5Aull;  // never equal to a container digest by construction of the inputs
    return true;
}
bool SerShader(Ser& s, size_t off, const D3D12_SHADER_BYTECODE& bc) {
    if (!bc.pShaderBytecode && !bc.BytecodeLength) return true;  // stage absent
    if (!bc.pShaderBytecode || bc.BytecodeLength < 4 || bc.BytecodeLength > kMaxBlob || s.nSh >= 8) return s.why = 2, false;
    ShRef& r = s.sh[s.nSh];
    if (!ShaderKey(bc.pShaderBytecode, bc.BytecodeLength, r.key)) return s.why = 0, false;
    r.off = (uint32_t)off;
    r.len = (uint32_t)bc.BytecodeLength;
    r.ptr = bc.pShaderBytecode;
    ++s.nSh;
    return true;
}
bool SerRs(Ser& s, size_t off, const void* rs) {
    if (!rs) return true;  // root signature from the shader
    AcquireSRWLockShared(&g_lock);
    auto it = g_rsPtr.find(rs);
    const bool found = it != g_rsPtr.end();
    if (found) s.rs = it->second;
    ReleaseSRWLockShared(&g_lock);
    if (!found) return s.why = 1, false;
    s.rsOff = (uint32_t)off;
    return true;
}
bool SerIl(Ser& s, size_t off, const D3D12_INPUT_LAYOUT_DESC& il) {
    memcpy(s.fixed.data() + off + offsetof(D3D12_INPUT_LAYOUT_DESC, NumElements), &il.NumElements, 4);
    if (!il.NumElements) return true;
    if (!il.pInputElementDescs || il.NumElements > 64) return s.why = 2, false;
    std::vector<D3D12_INPUT_ELEMENT_DESC> e(il.NumElements);
    if (!SafeCopy(e.data(), il.pInputElementDescs, sizeof(D3D12_INPUT_ELEMENT_DESC) * il.NumElements)) return s.why = 0, false;
    s.il.resize(il.NumElements);
    for (UINT i = 0; i < il.NumElements; ++i) {
        s.il[i].e = e[i];
        if (!e[i].SemanticName || SafeStr(s.il[i].name, e[i].SemanticName, 64) < 0) return s.why = 0, false;
    }
    s.ilOff = (uint32_t)off;
    return true;
}
// field-wise copies into a zeroed destination: padding stays zero, so equal descs serialize to equal bytes
void CanonBlend(D3D12_BLEND_DESC* c, const D3D12_BLEND_DESC& s) {
    c->AlphaToCoverageEnable = s.AlphaToCoverageEnable;
    c->IndependentBlendEnable = s.IndependentBlendEnable;
    for (int i = 0; i < 8; ++i) {
        D3D12_RENDER_TARGET_BLEND_DESC& d = c->RenderTarget[i];
        const D3D12_RENDER_TARGET_BLEND_DESC& r = s.RenderTarget[i];
        d.BlendEnable = r.BlendEnable;
        d.LogicOpEnable = r.LogicOpEnable;
        d.SrcBlend = r.SrcBlend;
        d.DestBlend = r.DestBlend;
        d.BlendOp = r.BlendOp;
        d.SrcBlendAlpha = r.SrcBlendAlpha;
        d.DestBlendAlpha = r.DestBlendAlpha;
        d.BlendOpAlpha = r.BlendOpAlpha;
        d.LogicOp = r.LogicOp;
        d.RenderTargetWriteMask = r.RenderTargetWriteMask;
    }
}
template <class DS>
void CanonDsCommon(DS* c, const DS& s) {
    c->DepthEnable = s.DepthEnable;
    c->DepthWriteMask = s.DepthWriteMask;
    c->DepthFunc = s.DepthFunc;
    c->StencilEnable = s.StencilEnable;
    c->StencilReadMask = s.StencilReadMask;
    c->StencilWriteMask = s.StencilWriteMask;
    c->FrontFace = s.FrontFace;  // 4 x enum, no padding
    c->BackFace = s.BackFace;
}
void CanonDs(D3D12_DEPTH_STENCIL_DESC* c, const D3D12_DEPTH_STENCIL_DESC& s) { CanonDsCommon(c, s); }
void CanonDs1(D3D12_DEPTH_STENCIL_DESC1* c, const D3D12_DEPTH_STENCIL_DESC1& s) {
    CanonDsCommon(c, s);
    c->DepthBoundsTestEnable = s.DepthBoundsTestEnable;
}
static_assert(sizeof(D3D12_RASTERIZER_DESC) == 44 && sizeof(D3D12_RT_FORMAT_ARRAY) == 36 && sizeof(DXGI_SAMPLE_DESC) == 8,
              "no padding in the structs copied whole");

bool SerGfx(const D3D12_GRAPHICS_PIPELINE_STATE_DESC* p, Ser& s) {
    using D = D3D12_GRAPHICS_PIPELINE_STATE_DESC;
    D d;
    if (!SafeCopy(&d, p, sizeof d)) return s.why = 0, false;
    s.kind = 1;
    s.fixed.assign(Round8(sizeof(D)), 0);
    D* c = reinterpret_cast<D*>(s.fixed.data());
    if (d.StreamOutput.pSODeclaration || d.StreamOutput.NumEntries || d.StreamOutput.pBufferStrides || d.StreamOutput.NumStrides)
        return s.why = 2, false;
    if (!SerRs(s, offsetof(D, pRootSignature), d.pRootSignature)) return false;
    if (!SerShader(s, offsetof(D, VS), d.VS) || !SerShader(s, offsetof(D, PS), d.PS) || !SerShader(s, offsetof(D, DS), d.DS) ||
        !SerShader(s, offsetof(D, HS), d.HS) || !SerShader(s, offsetof(D, GS), d.GS))
        return false;
    c->StreamOutput.RasterizedStream = d.StreamOutput.RasterizedStream;
    CanonBlend(&c->BlendState, d.BlendState);
    c->SampleMask = d.SampleMask;
    c->RasterizerState = d.RasterizerState;
    CanonDs(&c->DepthStencilState, d.DepthStencilState);
    if (!SerIl(s, offsetof(D, InputLayout), d.InputLayout)) return false;
    c->IBStripCutValue = d.IBStripCutValue;
    c->PrimitiveTopologyType = d.PrimitiveTopologyType;
    c->NumRenderTargets = d.NumRenderTargets;
    for (int i = 0; i < 8; ++i) c->RTVFormats[i] = d.RTVFormats[i];
    c->DSVFormat = d.DSVFormat;
    c->SampleDesc = d.SampleDesc;
    c->NodeMask = d.NodeMask;
    c->Flags = d.Flags;  // CachedPSO stays empty: the prewarm compiles (or hits the driver cache) like a first create
    return true;
}
bool SerCs(const D3D12_COMPUTE_PIPELINE_STATE_DESC* p, Ser& s) {
    using D = D3D12_COMPUTE_PIPELINE_STATE_DESC;
    D d;
    if (!SafeCopy(&d, p, sizeof d)) return s.why = 0, false;
    s.kind = 2;
    s.fixed.assign(Round8(sizeof(D)), 0);
    D* c = reinterpret_cast<D*>(s.fixed.data());
    if (!SerRs(s, offsetof(D, pRootSignature), d.pRootSignature) || !SerShader(s, offsetof(D, CS), d.CS)) return false;
    if (!d.CS.pShaderBytecode) return s.why = 2, false;
    c->NodeMask = d.NodeMask;
    c->Flags = d.Flags;
    return true;
}
// one stream subobject whose inner struct only gets copied / canonicalized (cannot fail); other types are left zero
void SerSubCopy(uint32_t type, const void* in, void* o) {
    switch (type) {
        case 8: {
            D3D12_BLEND_DESC b;
            memcpy(&b, in, sizeof b);
            CanonBlend(static_cast<D3D12_BLEND_DESC*>(o), b);
            break;
        }
        case 9: case 13: case 14: case 16: case 18: case 20: memcpy(o, in, 4); break;
        case 10: memcpy(o, in, sizeof(D3D12_RASTERIZER_DESC)); break;
        case 11: {
            D3D12_DEPTH_STENCIL_DESC d;
            memcpy(&d, in, sizeof d);
            CanonDs(static_cast<D3D12_DEPTH_STENCIL_DESC*>(o), d);
            break;
        }
        case 15: memcpy(o, in, sizeof(D3D12_RT_FORMAT_ARRAY)); break;
        case 17: memcpy(o, in, sizeof(DXGI_SAMPLE_DESC)); break;
        case 19: break;  // cached PSO: dropped
        case 21: {
            D3D12_DEPTH_STENCIL_DESC1 d;
            memcpy(&d, in, sizeof d);
            CanonDs1(static_cast<D3D12_DEPTH_STENCIL_DESC1*>(o), d);
            break;
        }
    }
}
// one stream subobject at stream offset `inner` (src `in`, record `o`); false (s.why set) = not journaled
bool SerSub(Ser& s, uint32_t type, size_t inner, const void* in, void* o) {
    switch (type) {
        case 0: {
            void* rs;
            memcpy(&rs, in, sizeof rs);
            return SerRs(s, inner, rs);
        }
        case 1: case 2: case 3: case 4: case 5: case 6: case 24: case 25: {
            D3D12_SHADER_BYTECODE bc;
            memcpy(&bc, in, sizeof bc);
            return SerShader(s, inner, bc);
        }
        case 7: {
            D3D12_STREAM_OUTPUT_DESC so;
            memcpy(&so, in, sizeof so);
            if (so.pSODeclaration || so.NumEntries || so.pBufferStrides || so.NumStrides) return s.why = 2, false;
            static_cast<D3D12_STREAM_OUTPUT_DESC*>(o)->RasterizedStream = so.RasterizedStream;
            return true;
        }
        case 12: {
            D3D12_INPUT_LAYOUT_DESC il;
            memcpy(&il, in, sizeof il);
            if (s.ilOff != ~0u) return s.why = 2, false;
            return SerIl(s, inner, il);
        }
        case 22: {
            D3D12_VIEW_INSTANCING_DESC v;
            memcpy(&v, in, sizeof v);
            if (v.ViewInstanceCount || v.pViewInstanceLocations) return s.why = 2, false;
            static_cast<D3D12_VIEW_INSTANCING_DESC*>(o)->Flags = v.Flags;
            return true;
        }
    }
    SerSubCopy(type, in, o);
    return true;
}
bool SerStream(const D3D12_PIPELINE_STATE_STREAM_DESC* p, Ser& s) {
    D3D12_PIPELINE_STATE_STREAM_DESC sd;
    if (!SafeCopy(&sd, p, sizeof sd)) return s.why = 0, false;
    if (!sd.pPipelineStateSubobjectStream || sd.SizeInBytes < 8 || sd.SizeInBytes > kMaxStream) return s.why = 2, false;
    std::vector<uint64_t> srcBuf(Round8(sd.SizeInBytes) / 8);
    const uint8_t* src = reinterpret_cast<const uint8_t*>(srcBuf.data());
    if (!SafeCopy(srcBuf.data(), sd.pPipelineStateSubobjectStream, sd.SizeInBytes)) return s.why = 0, false;
    s.kind = 3;
    s.fixed.assign(Round8(sd.SizeInBytes), 0);
    uint8_t* out = s.fixed.data();
    const size_t n = sd.SizeInBytes;
    size_t pos = 0;
    while (pos + 4 <= n) {
        uint32_t type;
        memcpy(&type, src + pos, 4);
        size_t isz, ial;
        if (!d3dpso::InnerLayout(type, isz, ial, false)) return s.why = 2, false;  // newer Agility types: not journaled
        const size_t inner = (pos + 4 + ial - 1) & ~(ial - 1);
        const size_t next = (inner + isz + sizeof(void*) - 1) & ~(sizeof(void*) - 1);
        if (inner + isz > n) return s.why = 2, false;
        memcpy(out + pos, &type, 4);
        if (!SerSub(s, type, inner, src + inner, out + inner)) return false;
        pos = next;
    }
    return true;
}

std::vector<uint8_t> Encode(const Ser& s) {
    std::vector<uint8_t> v;
    v.reserve(48 + s.fixed.size() + s.nSh * 24 + s.il.size() * 40);
    Put(v, s.kind);
    Put(v, (uint8_t)1);
    Put(v, (uint8_t)s.nSh);
    Put(v, (uint8_t)(s.ilOff != ~0u));
    Put(v, (uint32_t)s.fixed.size());
    Put(v, s.rsOff);
    Put(v, (uint32_t)0);
    Put(v, s.rs);
    v.insert(v.end(), s.fixed.begin(), s.fixed.end());
    for (int i = 0; i < s.nSh; ++i) {
        Put(v, s.sh[i].off);
        Put(v, s.sh[i].len);
        Put(v, s.sh[i].key);
    }
    if (s.ilOff != ~0u) {
        Put(v, s.ilOff);
        Put(v, (uint32_t)s.il.size());
        for (const IlElem& e : s.il) {
            const uint32_t f[6] = {e.e.SemanticIndex, (uint32_t)e.e.Format, e.e.InputSlot, e.e.AlignedByteOffset,
                                   (uint32_t)e.e.InputSlotClass, e.e.InstanceDataStepRate};
            v.insert(v.end(), reinterpret_cast<const uint8_t*>(f), reinterpret_cast<const uint8_t*>(f) + sizeof f);
            const uint8_t ln = (uint8_t)strlen(e.name);
            Put(v, ln);
            v.insert(v.end(), e.name, e.name + ln);
        }
    }
    return v;
}

}  // namespace detail
}  // namespace pj
