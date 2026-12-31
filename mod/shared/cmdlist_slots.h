// cmdlist_slots.h - ID3D12GraphicsCommandList .. List10 vtable slot catalogue (rewrite M5 F4). One numbering for gpuopt,
// gpuprof (+fcap.h), gimerge, skipfx, mpccheck and vrs_ceiling.inl: they all index gpuopt_orig0/1 and the gpuopt_* mask
// arrays by these slots. gpuopt_thunks.asm keeps its own GPUOPT_SLOTS = 96 and its 4 pend slots (asm cannot include this);
// cmdlist::kSlots / kPendSlots must stay equal to them.
#pragma once
#include <cstdint>

namespace cmdlist {

constexpr int kSlots = 96;      // gpuopt_thunks.asm GPUOPT_SLOTS
constexpr int kPendSlots = 4;   // gpuopt_thunks.asm pend owner table (dq 4 dup) and its 4 unrolled compares

// Slot names (unscoped enum in its own namespace: cmdlist::Dispatch is an int index).
namespace slot {
enum : int {
    QueryInterface = 0,
    AddRef = 1,
    Release = 2,
    GetPrivateData = 3,
    SetPrivateData = 4,
    SetPrivateDataInterface = 5,
    SetName = 6,
    GetDevice = 7,
    GetType = 8,
    Close = 9,
    Reset = 10,
    ClearState = 11,
    DrawInstanced = 12,
    DrawIndexedInstanced = 13,
    Dispatch = 14,
    CopyBufferRegion = 15,
    CopyTextureRegion = 16,
    CopyResource = 17,
    CopyTiles = 18,
    ResolveSubresource = 19,
    IASetPrimitiveTopology = 20,
    RSSetViewports = 21,
    RSSetScissorRects = 22,
    OMSetBlendFactor = 23,
    OMSetStencilRef = 24,
    SetPipelineState = 25,
    ResourceBarrier = 26,
    ExecuteBundle = 27,
    SetDescriptorHeaps = 28,
    SetComputeRootSignature = 29,
    SetGraphicsRootSignature = 30,
    SetComputeRootDescriptorTable = 31,
    SetGraphicsRootDescriptorTable = 32,
    SetComputeRoot32BitConstant = 33,
    SetGraphicsRoot32BitConstant = 34,
    SetComputeRoot32BitConstants = 35,
    SetGraphicsRoot32BitConstants = 36,
    SetComputeRootConstantBufferView = 37,
    SetGraphicsRootConstantBufferView = 38,
    SetComputeRootShaderResourceView = 39,
    SetGraphicsRootShaderResourceView = 40,
    SetComputeRootUnorderedAccessView = 41,
    SetGraphicsRootUnorderedAccessView = 42,
    IASetIndexBuffer = 43,
    IASetVertexBuffers = 44,
    SOSetTargets = 45,
    OMSetRenderTargets = 46,
    ClearDepthStencilView = 47,
    ClearRenderTargetView = 48,
    ClearUnorderedAccessViewUint = 49,
    ClearUnorderedAccessViewFloat = 50,
    DiscardResource = 51,
    BeginQuery = 52,
    EndQuery = 53,
    ResolveQueryData = 54,
    SetPredication = 55,
    SetMarker = 56,
    BeginEvent = 57,
    EndEvent = 58,
    ExecuteIndirect = 59,
    AtomicCopyBufferUINT = 60,
    AtomicCopyBufferUINT64 = 61,
    OMSetDepthBounds = 62,
    SetSamplePositions = 63,
    ResolveSubresourceRegion = 64,
    SetViewInstanceMask = 65,
    WriteBufferImmediate = 66,
    SetProtectedResourceSession = 67,
    BeginRenderPass = 68,
    EndRenderPass = 69,
    InitializeMetaCommand = 70,
    ExecuteMetaCommand = 71,
    BuildRaytracingAccelerationStructure = 72,
    EmitRaytracingAccelerationStructurePostbuildInfo = 73,
    CopyRaytracingAccelerationStructure = 74,
    SetPipelineState1 = 75,
    DispatchRays = 76,
    RSSetShadingRate = 77,
    RSSetShadingRateImage = 78,
    DispatchMesh = 79,
    Barrier = 80,
    OMSetFrontAndBackStencilRef = 81,
    RSSetDepthBias = 82,
    IASetIndexBufferStripCutValue = 83,
    SetProgram = 84,
    DispatchGraph = 85,
};
}  // namespace slot
constexpr int kNamedSlots = slot::DispatchGraph + 1;   // 86..95 are not in any known interface

// How gpuopt treats each method while it batches barriers.
enum Kind : uint8_t {
    kSkip,     // not hooked: IUnknown::AddRef, private data, names, GetDevice/GetType (no recording)
    kFlush,    // records / observes GPU work, or hands the list to someone else: emit the batch first
    kBind,     // pure state setter: crossing it is result-neutral (flushes only with MergeAcrossBinds = 0)
    kBarrier,  // ResourceBarrier (own hook)
};
struct SlotInfo { const char* name; Kind kind; };
inline constexpr SlotInfo kSlotInfo[kSlots] = {
    {"QueryInterface", kFlush}, {"AddRef", kSkip}, {"Release", kFlush}, {"GetPrivateData", kSkip},
    {"SetPrivateData", kSkip}, {"SetPrivateDataInterface", kSkip}, {"SetName", kSkip}, {"GetDevice", kSkip},
    {"GetType", kSkip}, {"Close", kFlush}, {"Reset", kFlush}, {"ClearState", kFlush},
    {"DrawInstanced", kFlush}, {"DrawIndexedInstanced", kFlush}, {"Dispatch", kFlush}, {"CopyBufferRegion", kFlush},
    {"CopyTextureRegion", kFlush}, {"CopyResource", kFlush}, {"CopyTiles", kFlush}, {"ResolveSubresource", kFlush},
    {"IASetPrimitiveTopology", kBind}, {"RSSetViewports", kBind}, {"RSSetScissorRects", kBind},
    {"OMSetBlendFactor", kBind}, {"OMSetStencilRef", kBind}, {"SetPipelineState", kBind},
    {"ResourceBarrier", kBarrier}, {"ExecuteBundle", kFlush}, {"SetDescriptorHeaps", kBind},
    {"SetComputeRootSignature", kBind}, {"SetGraphicsRootSignature", kBind},
    {"SetComputeRootDescriptorTable", kBind}, {"SetGraphicsRootDescriptorTable", kBind},
    {"SetComputeRoot32BitConstant", kBind}, {"SetGraphicsRoot32BitConstant", kBind},
    {"SetComputeRoot32BitConstants", kBind}, {"SetGraphicsRoot32BitConstants", kBind},
    {"SetComputeRootConstantBufferView", kBind}, {"SetGraphicsRootConstantBufferView", kBind},
    {"SetComputeRootShaderResourceView", kBind}, {"SetGraphicsRootShaderResourceView", kBind},
    {"SetComputeRootUnorderedAccessView", kBind}, {"SetGraphicsRootUnorderedAccessView", kBind},
    {"IASetIndexBuffer", kBind}, {"IASetVertexBuffers", kBind},
    {"SOSetTargets", kFlush},          // stream-out targets: kept conservative
    {"OMSetRenderTargets", kFlush},    // conservative: some drivers derive DSV layouts at bind time; costs no merging
    {"ClearDepthStencilView", kFlush}, {"ClearRenderTargetView", kFlush},
    {"ClearUnorderedAccessViewUint", kFlush}, {"ClearUnorderedAccessViewFloat", kFlush}, {"DiscardResource", kFlush},
    {"BeginQuery", kFlush}, {"EndQuery", kFlush}, {"ResolveQueryData", kFlush}, {"SetPredication", kFlush},
    {"SetMarker", kFlush}, {"BeginEvent", kFlush}, {"EndEvent", kFlush}, {"ExecuteIndirect", kFlush},
    // List1
    {"AtomicCopyBufferUINT", kFlush}, {"AtomicCopyBufferUINT64", kFlush}, {"OMSetDepthBounds", kBind},
    {"SetSamplePositions", kFlush},    // MSAA depth decompression in barriers uses the current sample positions
    {"ResolveSubresourceRegion", kFlush}, {"SetViewInstanceMask", kBind},
    // List2, List3
    {"WriteBufferImmediate", kFlush}, {"SetProtectedResourceSession", kFlush},
    // List4
    {"BeginRenderPass", kFlush}, {"EndRenderPass", kFlush}, {"InitializeMetaCommand", kFlush},
    {"ExecuteMetaCommand", kFlush}, {"BuildRaytracingAccelerationStructure", kFlush},
    {"EmitRaytracingAccelerationStructurePostbuildInfo", kFlush}, {"CopyRaytracingAccelerationStructure", kFlush},
    {"SetPipelineState1", kBind}, {"DispatchRays", kFlush},
    // List5, List6, List7, List8, List9, List10
    {"RSSetShadingRate", kBind}, {"RSSetShadingRateImage", kBind}, {"DispatchMesh", kFlush}, {"Barrier", kFlush},
    {"OMSetFrontAndBackStencilRef", kBind}, {"RSSetDepthBias", kBind}, {"IASetIndexBufferStripCutValue", kBind},
    {"SetProgram", kBind}, {"DispatchGraph", kFlush},
    // 86..95: not in any known interface; never patched (the vtable is only patched up to its known size)
    {"slot86", kFlush}, {"slot87", kFlush}, {"slot88", kFlush}, {"slot89", kFlush}, {"slot90", kFlush},
    {"slot91", kFlush}, {"slot92", kFlush}, {"slot93", kFlush}, {"slot94", kFlush}, {"slot95", kFlush},
};

// The enum and the name table are the same list.
constexpr bool NameIs(const char* a, const char* b) { return *a == *b && (*a == 0 || NameIs(a + 1, b + 1)); }
static_assert(NameIs(kSlotInfo[slot::QueryInterface].name, "QueryInterface"), "QueryInterface");
static_assert(NameIs(kSlotInfo[slot::AddRef].name, "AddRef"), "AddRef");
static_assert(NameIs(kSlotInfo[slot::Release].name, "Release"), "Release");
static_assert(NameIs(kSlotInfo[slot::GetPrivateData].name, "GetPrivateData"), "GetPrivateData");
static_assert(NameIs(kSlotInfo[slot::SetPrivateData].name, "SetPrivateData"), "SetPrivateData");
static_assert(NameIs(kSlotInfo[slot::SetPrivateDataInterface].name, "SetPrivateDataInterface"), "SetPrivateDataInterface");
static_assert(NameIs(kSlotInfo[slot::SetName].name, "SetName"), "SetName");
static_assert(NameIs(kSlotInfo[slot::GetDevice].name, "GetDevice"), "GetDevice");
static_assert(NameIs(kSlotInfo[slot::GetType].name, "GetType"), "GetType");
static_assert(NameIs(kSlotInfo[slot::Close].name, "Close"), "Close");
static_assert(NameIs(kSlotInfo[slot::Reset].name, "Reset"), "Reset");
static_assert(NameIs(kSlotInfo[slot::ClearState].name, "ClearState"), "ClearState");
static_assert(NameIs(kSlotInfo[slot::DrawInstanced].name, "DrawInstanced"), "DrawInstanced");
static_assert(NameIs(kSlotInfo[slot::DrawIndexedInstanced].name, "DrawIndexedInstanced"), "DrawIndexedInstanced");
static_assert(NameIs(kSlotInfo[slot::Dispatch].name, "Dispatch"), "Dispatch");
static_assert(NameIs(kSlotInfo[slot::CopyBufferRegion].name, "CopyBufferRegion"), "CopyBufferRegion");
static_assert(NameIs(kSlotInfo[slot::CopyTextureRegion].name, "CopyTextureRegion"), "CopyTextureRegion");
static_assert(NameIs(kSlotInfo[slot::CopyResource].name, "CopyResource"), "CopyResource");
static_assert(NameIs(kSlotInfo[slot::CopyTiles].name, "CopyTiles"), "CopyTiles");
static_assert(NameIs(kSlotInfo[slot::ResolveSubresource].name, "ResolveSubresource"), "ResolveSubresource");
static_assert(NameIs(kSlotInfo[slot::IASetPrimitiveTopology].name, "IASetPrimitiveTopology"), "IASetPrimitiveTopology");
static_assert(NameIs(kSlotInfo[slot::RSSetViewports].name, "RSSetViewports"), "RSSetViewports");
static_assert(NameIs(kSlotInfo[slot::RSSetScissorRects].name, "RSSetScissorRects"), "RSSetScissorRects");
static_assert(NameIs(kSlotInfo[slot::OMSetBlendFactor].name, "OMSetBlendFactor"), "OMSetBlendFactor");
static_assert(NameIs(kSlotInfo[slot::OMSetStencilRef].name, "OMSetStencilRef"), "OMSetStencilRef");
static_assert(NameIs(kSlotInfo[slot::SetPipelineState].name, "SetPipelineState"), "SetPipelineState");
static_assert(NameIs(kSlotInfo[slot::ResourceBarrier].name, "ResourceBarrier"), "ResourceBarrier");
static_assert(NameIs(kSlotInfo[slot::ExecuteBundle].name, "ExecuteBundle"), "ExecuteBundle");
static_assert(NameIs(kSlotInfo[slot::SetDescriptorHeaps].name, "SetDescriptorHeaps"), "SetDescriptorHeaps");
static_assert(NameIs(kSlotInfo[slot::SetComputeRootSignature].name, "SetComputeRootSignature"), "SetComputeRootSignature");
static_assert(NameIs(kSlotInfo[slot::SetGraphicsRootSignature].name, "SetGraphicsRootSignature"), "SetGraphicsRootSignature");
static_assert(NameIs(kSlotInfo[slot::SetComputeRootDescriptorTable].name, "SetComputeRootDescriptorTable"), "SetComputeRootDescriptorTable");
static_assert(NameIs(kSlotInfo[slot::SetGraphicsRootDescriptorTable].name, "SetGraphicsRootDescriptorTable"), "SetGraphicsRootDescriptorTable");
static_assert(NameIs(kSlotInfo[slot::SetComputeRoot32BitConstant].name, "SetComputeRoot32BitConstant"), "SetComputeRoot32BitConstant");
static_assert(NameIs(kSlotInfo[slot::SetGraphicsRoot32BitConstant].name, "SetGraphicsRoot32BitConstant"), "SetGraphicsRoot32BitConstant");
static_assert(NameIs(kSlotInfo[slot::SetComputeRoot32BitConstants].name, "SetComputeRoot32BitConstants"), "SetComputeRoot32BitConstants");
static_assert(NameIs(kSlotInfo[slot::SetGraphicsRoot32BitConstants].name, "SetGraphicsRoot32BitConstants"), "SetGraphicsRoot32BitConstants");
static_assert(NameIs(kSlotInfo[slot::SetComputeRootConstantBufferView].name, "SetComputeRootConstantBufferView"), "SetComputeRootConstantBufferView");
static_assert(NameIs(kSlotInfo[slot::SetGraphicsRootConstantBufferView].name, "SetGraphicsRootConstantBufferView"), "SetGraphicsRootConstantBufferView");
static_assert(NameIs(kSlotInfo[slot::SetComputeRootShaderResourceView].name, "SetComputeRootShaderResourceView"), "SetComputeRootShaderResourceView");
static_assert(NameIs(kSlotInfo[slot::SetGraphicsRootShaderResourceView].name, "SetGraphicsRootShaderResourceView"), "SetGraphicsRootShaderResourceView");
static_assert(NameIs(kSlotInfo[slot::SetComputeRootUnorderedAccessView].name, "SetComputeRootUnorderedAccessView"), "SetComputeRootUnorderedAccessView");
static_assert(NameIs(kSlotInfo[slot::SetGraphicsRootUnorderedAccessView].name, "SetGraphicsRootUnorderedAccessView"), "SetGraphicsRootUnorderedAccessView");
static_assert(NameIs(kSlotInfo[slot::IASetIndexBuffer].name, "IASetIndexBuffer"), "IASetIndexBuffer");
static_assert(NameIs(kSlotInfo[slot::IASetVertexBuffers].name, "IASetVertexBuffers"), "IASetVertexBuffers");
static_assert(NameIs(kSlotInfo[slot::SOSetTargets].name, "SOSetTargets"), "SOSetTargets");
static_assert(NameIs(kSlotInfo[slot::OMSetRenderTargets].name, "OMSetRenderTargets"), "OMSetRenderTargets");
static_assert(NameIs(kSlotInfo[slot::ClearDepthStencilView].name, "ClearDepthStencilView"), "ClearDepthStencilView");
static_assert(NameIs(kSlotInfo[slot::ClearRenderTargetView].name, "ClearRenderTargetView"), "ClearRenderTargetView");
static_assert(NameIs(kSlotInfo[slot::ClearUnorderedAccessViewUint].name, "ClearUnorderedAccessViewUint"), "ClearUnorderedAccessViewUint");
static_assert(NameIs(kSlotInfo[slot::ClearUnorderedAccessViewFloat].name, "ClearUnorderedAccessViewFloat"), "ClearUnorderedAccessViewFloat");
static_assert(NameIs(kSlotInfo[slot::DiscardResource].name, "DiscardResource"), "DiscardResource");
static_assert(NameIs(kSlotInfo[slot::BeginQuery].name, "BeginQuery"), "BeginQuery");
static_assert(NameIs(kSlotInfo[slot::EndQuery].name, "EndQuery"), "EndQuery");
static_assert(NameIs(kSlotInfo[slot::ResolveQueryData].name, "ResolveQueryData"), "ResolveQueryData");
static_assert(NameIs(kSlotInfo[slot::SetPredication].name, "SetPredication"), "SetPredication");
static_assert(NameIs(kSlotInfo[slot::SetMarker].name, "SetMarker"), "SetMarker");
static_assert(NameIs(kSlotInfo[slot::BeginEvent].name, "BeginEvent"), "BeginEvent");
static_assert(NameIs(kSlotInfo[slot::EndEvent].name, "EndEvent"), "EndEvent");
static_assert(NameIs(kSlotInfo[slot::ExecuteIndirect].name, "ExecuteIndirect"), "ExecuteIndirect");
static_assert(NameIs(kSlotInfo[slot::AtomicCopyBufferUINT].name, "AtomicCopyBufferUINT"), "AtomicCopyBufferUINT");
static_assert(NameIs(kSlotInfo[slot::AtomicCopyBufferUINT64].name, "AtomicCopyBufferUINT64"), "AtomicCopyBufferUINT64");
static_assert(NameIs(kSlotInfo[slot::OMSetDepthBounds].name, "OMSetDepthBounds"), "OMSetDepthBounds");
static_assert(NameIs(kSlotInfo[slot::SetSamplePositions].name, "SetSamplePositions"), "SetSamplePositions");
static_assert(NameIs(kSlotInfo[slot::ResolveSubresourceRegion].name, "ResolveSubresourceRegion"), "ResolveSubresourceRegion");
static_assert(NameIs(kSlotInfo[slot::SetViewInstanceMask].name, "SetViewInstanceMask"), "SetViewInstanceMask");
static_assert(NameIs(kSlotInfo[slot::WriteBufferImmediate].name, "WriteBufferImmediate"), "WriteBufferImmediate");
static_assert(NameIs(kSlotInfo[slot::SetProtectedResourceSession].name, "SetProtectedResourceSession"), "SetProtectedResourceSession");
static_assert(NameIs(kSlotInfo[slot::BeginRenderPass].name, "BeginRenderPass"), "BeginRenderPass");
static_assert(NameIs(kSlotInfo[slot::EndRenderPass].name, "EndRenderPass"), "EndRenderPass");
static_assert(NameIs(kSlotInfo[slot::InitializeMetaCommand].name, "InitializeMetaCommand"), "InitializeMetaCommand");
static_assert(NameIs(kSlotInfo[slot::ExecuteMetaCommand].name, "ExecuteMetaCommand"), "ExecuteMetaCommand");
static_assert(NameIs(kSlotInfo[slot::BuildRaytracingAccelerationStructure].name, "BuildRaytracingAccelerationStructure"), "BuildRaytracingAccelerationStructure");
static_assert(NameIs(kSlotInfo[slot::EmitRaytracingAccelerationStructurePostbuildInfo].name, "EmitRaytracingAccelerationStructurePostbuildInfo"), "EmitRaytracingAccelerationStructurePostbuildInfo");
static_assert(NameIs(kSlotInfo[slot::CopyRaytracingAccelerationStructure].name, "CopyRaytracingAccelerationStructure"), "CopyRaytracingAccelerationStructure");
static_assert(NameIs(kSlotInfo[slot::SetPipelineState1].name, "SetPipelineState1"), "SetPipelineState1");
static_assert(NameIs(kSlotInfo[slot::DispatchRays].name, "DispatchRays"), "DispatchRays");
static_assert(NameIs(kSlotInfo[slot::RSSetShadingRate].name, "RSSetShadingRate"), "RSSetShadingRate");
static_assert(NameIs(kSlotInfo[slot::RSSetShadingRateImage].name, "RSSetShadingRateImage"), "RSSetShadingRateImage");
static_assert(NameIs(kSlotInfo[slot::DispatchMesh].name, "DispatchMesh"), "DispatchMesh");
static_assert(NameIs(kSlotInfo[slot::Barrier].name, "Barrier"), "Barrier");
static_assert(NameIs(kSlotInfo[slot::OMSetFrontAndBackStencilRef].name, "OMSetFrontAndBackStencilRef"), "OMSetFrontAndBackStencilRef");
static_assert(NameIs(kSlotInfo[slot::RSSetDepthBias].name, "RSSetDepthBias"), "RSSetDepthBias");
static_assert(NameIs(kSlotInfo[slot::IASetIndexBufferStripCutValue].name, "IASetIndexBufferStripCutValue"), "IASetIndexBufferStripCutValue");
static_assert(NameIs(kSlotInfo[slot::SetProgram].name, "SetProgram"), "SetProgram");
static_assert(NameIs(kSlotInfo[slot::DispatchGraph].name, "DispatchGraph"), "DispatchGraph");

}  // namespace cmdlist
