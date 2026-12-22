// fwarp_fgdraw.cpp - FrameWarp Mode B (frame gen on): the FSR present callback that draws the warp on the presenter thread.
#include "fwarp_internal.h"

namespace fwarp {
namespace {

constexpr int kFgDescSlots = 4;  // Mode B presenter descriptor ring slots

std::atomic<int64_t> g_lastFgGpuUseQpc{0}; // QPC timestamp of last presenter warp draw referencing g_fg / g_copy
SRWLOCK g_fgLock = SRWLOCK_INIT;        // shared non-blocking in WarpFgPresentBody; exclusive during teardown

// ---- Mode B: Presenter-Owned D3D12 Pipeline (NO swapchain refs, NO command queue ops, NO blocking locks!) ------------
struct FgGpuCtx {
    ID3D12Device* dev = nullptr;
    ID3D12RootSignature* rs = nullptr;
    ID3D12PipelineState* pso = nullptr;
    DXGI_FORMAT psoFmt = DXGI_FORMAT_UNKNOWN;
    ID3D12DescriptorHeap* rtv = nullptr;
    ID3D12DescriptorHeap* srv = nullptr;
    UINT rtvInc = 0;
    UINT srvInc = 0;
    uint64_t slot = 0;
    bool ok = false;
};
FgGpuCtx g_fg;

void DestroyFgGpu(FgGpuCtx& c) {
    Rel(c.pso);
    Rel(c.rs);
    Rel(c.rtv);
    Rel(c.srv);
    c = FgGpuCtx{};
}

bool EnsureFgGpu(FgGpuCtx& c, ID3D12Device* dev, DXGI_FORMAT rawRtvFmt) {
    const DXGI_FORMAT rtvFmt = ResolveRtvFormat(rawRtvFmt);
    if (c.ok && c.dev == dev && c.pso && c.psoFmt == rtvFmt) return true;
    if (c.dev != dev) DestroyFgGpu(c);
    if (!CompileShaders()) return false;

    if (!c.ok) {
        c.dev = dev;
        D3D12_DESCRIPTOR_HEAP_DESC hd{};
        hd.Type = D3D12_DESCRIPTOR_HEAP_TYPE_RTV;
        hd.NumDescriptors = kFgDescSlots;
        if (FAILED(dev->CreateDescriptorHeap(&hd, IID_PPV_ARGS(&c.rtv)))) {
            DestroyFgGpu(c);
            return false;
        }
        c.rtvInc = dev->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);
        hd.Type = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;
        hd.NumDescriptors = kFgDescSlots * 3;
        hd.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
        if (FAILED(dev->CreateDescriptorHeap(&hd, IID_PPV_ARGS(&c.srv)))) {
            DestroyFgGpu(c);
            return false;
        }
        c.srvInc = dev->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);

        using SerializeFn =
            HRESULT(WINAPI*)(const D3D12_ROOT_SIGNATURE_DESC*, D3D_ROOT_SIGNATURE_VERSION, ID3DBlob**, ID3DBlob**);
        HMODULE d3d12 = GetModuleHandleW(L"d3d12.dll");
        auto serialize =
            d3d12 ? reinterpret_cast<SerializeFn>(GetProcAddress(d3d12, "D3D12SerializeRootSignature")) : nullptr;
        if (!serialize) {
            DestroyFgGpu(c);
            return false;
        }

        D3D12_ROOT_PARAMETER rp[2]{};
        rp[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
        rp[0].Constants.ShaderRegister = 0;
        rp[0].Constants.Num32BitValues = 40;
        rp[0].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;

        D3D12_DESCRIPTOR_RANGE range{};
        range.RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV;
        range.NumDescriptors = 3;  // t0=warpSrc, t1=uiSrc, t2=uiMask
        rp[1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
        rp[1].DescriptorTable.NumDescriptorRanges = 1;
        rp[1].DescriptorTable.pDescriptorRanges = &range;
        rp[1].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;

        D3D12_STATIC_SAMPLER_DESC ss[2]{};
        ss[0].Filter = D3D12_FILTER_MIN_MAG_MIP_LINEAR;
        ss[0].AddressU = ss[0].AddressV = ss[0].AddressW = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
        ss[0].MaxLOD = D3D12_FLOAT32_MAX;
        ss[0].ShaderRegister = 0;
        ss[0].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;

        ss[1].Filter = D3D12_FILTER_MIN_MAG_MIP_POINT;
        ss[1].AddressU = ss[1].AddressV = ss[1].AddressW = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
        ss[1].MaxLOD = D3D12_FLOAT32_MAX;
        ss[1].ShaderRegister = 1;
        ss[1].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;

        D3D12_ROOT_SIGNATURE_DESC rsd{};
        rsd.NumParameters = 2;
        rsd.pParameters = rp;
        rsd.NumStaticSamplers = 2;
        rsd.pStaticSamplers = ss;

        ID3DBlob* blob = nullptr;
        ID3DBlob* err = nullptr;
        HRESULT hr = serialize(&rsd, D3D_ROOT_SIGNATURE_VERSION_1, &blob, &err);
        Rel(err);
        if (FAILED(hr)) {
            DestroyFgGpu(c);
            return false;
        }
        hr = dev->CreateRootSignature(0, blob->GetBufferPointer(), blob->GetBufferSize(), IID_PPV_ARGS(&c.rs));
        Rel(blob);
        if (FAILED(hr)) {
            DestroyFgGpu(c);
            return false;
        }
        c.ok = true;
        g_fgHasGpu.store(true, std::memory_order_release);
    }

    if (!c.pso || c.psoFmt != rtvFmt) {
        Rel(c.pso);
        D3D12_GRAPHICS_PIPELINE_STATE_DESC d{};
        d.pRootSignature = c.rs;
        d.VS = {g_vs->GetBufferPointer(), g_vs->GetBufferSize()};
        d.PS = {g_psFg->GetBufferPointer(), g_psFg->GetBufferSize()};
        d.BlendState.RenderTarget[0].RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;
        d.SampleMask = UINT_MAX;
        d.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID;
        d.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;
        d.RasterizerState.DepthClipEnable = TRUE;
        d.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
        d.NumRenderTargets = 1;
        d.RTVFormats[0] = rtvFmt;
        d.SampleDesc.Count = 1;
        if (FAILED(dev->CreateGraphicsPipelineState(&d, IID_PPV_ARGS(&c.pso)))) {
            FLOG("FG pipeline for format %d failed", (int)rtvFmt);
            return false;
        }
        c.psoFmt = rtvFmt;
    }
    return true;
}

// Fallback A: bit-exact copy matching stock FfxFiRecordCompositionPass (0x3780B48..0x3780BD1).
void RecordFallbackCopy(ID3D12GraphicsCommandList* cl, ID3D12Resource* src, D3D12_RESOURCE_STATES srcEntry,
                        ID3D12Resource* dst, D3D12_RESOURCE_STATES dstEntry) {
    if (!cl || !src || !dst) return;
    D3D12_RESOURCE_BARRIER pre[2]{};
    D3D12_RESOURCE_BARRIER post[2]{};
    UINT nPre = 0, nPost = 0;
    auto pushB = [](D3D12_RESOURCE_BARRIER* arr, UINT& n, ID3D12Resource* res, D3D12_RESOURCE_STATES before,
                    D3D12_RESOURCE_STATES after) {
        if (before == after) return;
        D3D12_RESOURCE_BARRIER& b = arr[n++];
        b.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
        b.Transition.pResource = res;
        b.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
        b.Transition.StateBefore = before;
        b.Transition.StateAfter = after;
    };
    pushB(pre, nPre, src, srcEntry, D3D12_RESOURCE_STATE_COPY_SOURCE);
    pushB(pre, nPre, dst, dstEntry, D3D12_RESOURCE_STATE_COPY_DEST);
    pushB(post, nPost, src, D3D12_RESOURCE_STATE_COPY_SOURCE, srcEntry);
    pushB(post, nPost, dst, D3D12_RESOURCE_STATE_COPY_DEST, dstEntry);
    if (nPre) cl->ResourceBarrier(nPre, pre);
    cl->CopyResource(dst, src);
    if (nPost) cl->ResourceBarrier(nPost, post);
}

void WarpFgPresentBody(FfxCallbackDescFrameGenerationPresent* d) {
    if (!d || !d->commandList || !d->device) return;
    ID3D12Device* dev = static_cast<ID3D12Device*>(d->device);
    ID3D12GraphicsCommandList* cl = static_cast<ID3D12GraphicsCommandList*>(d->commandList);
    ID3D12Resource* src = static_cast<ID3D12Resource*>(d->currentBackBuffer.resource);
    ID3D12Resource* dst = static_cast<ID3D12Resource*>(d->outputSwapChainBuffer.resource);
    if (!src || !dst) return;

    const D3D12_RESOURCE_STATES srcEntry =
        static_cast<D3D12_RESOURCE_STATES>(FfxStateToD3D12Bits(d->currentBackBuffer.state));
    const D3D12_RESOURCE_STATES dstEntry =
        static_cast<D3D12_RESOURCE_STATES>(FfxStateToD3D12Bits(d->outputSwapChainBuffer.state));

    const int curMode = g_mode.load(std::memory_order_acquire);
    if (g_fgFaulted.load(std::memory_order_acquire) || curMode == 0 || !g_cfg.fgOn ||
        !g_fgArmed.load(std::memory_order_acquire)) {
        RecordFallbackCopy(cl, src, srcEntry, dst, dstEntry);
        return;
    }

    const int64_t t0 = Qpc();
    const D3D12_RESOURCE_DESC srcRd = src->GetDesc();
    const D3D12_RESOURCE_DESC dstRd = dst->GetDesc();

    if (!g_fgSt.winStart) g_fgSt.winStart = t0;
    ++g_fgSt.calls;
    if (d->isGeneratedFrame) ++g_fgSt.genCalls;
    else ++g_fgSt.realCalls;
    if (g_fgSt.lastFrameId != UINT64_MAX && d->frameID < g_fgSt.lastFrameId) ++g_fgSt.nonMonoId;
    g_fgSt.lastFrameId = d->frameID;

    // Non-blocking shared check for game-queue HUD-less + R8 UI mask ring copies
    bool copyLocked = false;
    ID3D12Resource* ringHudless = nullptr;
    ID3D12Resource* ringUiMask = nullptr;
    if (g_cfg.uiSplit && g_copy.ok && TryAcquireSRWLockShared(&g_copy.lock)) {
        copyLocked = true;
        const int rSlot = (int)(d->frameID % (uint64_t)kCopyRing);
        const CopySlot& cs = g_copy.slots[rSlot];
        if (cs.frameID.load(std::memory_order_acquire) == d->frameID) {
            if (cs.hasHudless.load(std::memory_order_acquire) && cs.hudless &&
                cs.hudW == (uint32_t)srcRd.Width && cs.hudH == srcRd.Height) {
                ringHudless = cs.hudless;
            }
            if (cs.hasUiMask.load(std::memory_order_acquire) && cs.uiMask &&
                cs.maskW == (uint32_t)srcRd.Width && cs.maskH == srcRd.Height) {
                ringUiMask = cs.uiMask;
            }
        }
    }

    LogFgFirstFrameOnce(d, src, srcRd, dst, dstRd, ringHudless != nullptr, ringUiMask != nullptr);

    auto finishStats = [&]() {
        const double cpuUs = (double)(Qpc() - t0) * 1e6 / (double)g_freq;
        g_fgSt.sumCpuUs += cpuUs;
        if (cpuUs > g_fgSt.maxCpuUs) g_fgSt.maxCpuUs = cpuUs;
        if (Secs(t0 - g_fgSt.winStart) >= 30.0) {
            const uint32_t totWarp = g_fgSt.warpedGen + g_fgSt.warpedReal;
            FLOG("FG 30 s: calls %u (gen %u real %u) warped %u (gen %u real %u, avg %.2f max %.2f deg) "
                 "uiSplit %u hudless %u pred %u | copy: mode2=%u gated=%u dead=%u cut=%u noPose=%u badLens=%u fb=%u "
                 "nonMono=%u | cb cpu avg %.1f max %.1f us",
                 g_fgSt.calls, g_fgSt.genCalls, g_fgSt.realCalls, totWarp, g_fgSt.warpedGen, g_fgSt.warpedReal,
                 totWarp ? g_fgSt.sumDeg / totWarp : 0.0, g_fgSt.maxDeg, g_fgSt.uiSplitUsed, g_fgSt.hudlessUsed,
                 g_fgSt.predUsed, g_fgSt.copyMode2, g_fgSt.copyGated, g_fgSt.copyDeadzone, g_fgSt.copyCut,
                 g_fgSt.copyNoPose, g_fgSt.copyBadLens, g_fgSt.copyFallback, g_fgSt.nonMonoId,
                 g_fgSt.calls ? g_fgSt.sumCpuUs / g_fgSt.calls : 0.0, g_fgSt.maxCpuUs);
            const bool lg = g_fgSt.loggedGen, lr = g_fgSt.loggedReal;
            const uint64_t lfid = g_fgSt.lastFrameId;
            g_fgSt = FgStats{};
            g_fgSt.winStart = t0;
            g_fgSt.loggedGen = lg;
            g_fgSt.loggedReal = lr;
            g_fgSt.lastFrameId = lfid;
        }
    };

    // Mode 2: identity diagnostic pass (clean bit-exact copy matching 0x3780B48)
    if (curMode == 2) {
        RecordFallbackCopy(cl, src, srcEntry, dst, dstEntry);
        ++g_fgSt.copyMode2;
        if (copyLocked) ReleaseSRWLockShared(&g_copy.lock);
        finishStats();
        return;
    }

    // Resolve absolute source pose R_src (midpoint R_src_mid for generated frame, R_src for held real frame)
    // and latest destination pose R_dst (live camera + optional gated right-stick turn-rate prediction).
    const bool gated = IsGatedOff();
    FgPoseSnapshot snap{};
    const bool gotSnap = SharedReadForFg(d->frameID, d->isGeneratedFrame, g_cfg.maxDeg, snap);
    Pose live{};
    const bool gotLive = ReadPose(live, t0);
    Pose dstPose = gotLive ? live : (snap.haveNewest ? snap.newest : Pose{});

    bool usedPred = false;
    if (!gated && gotSnap && dstPose.valid && g_cfg.predict) {
        const uint64_t nowMs = GetTickCount64();
        int rx = 0, ry = 0;
        uint64_t sAt = 0;
        menulink::LastRightStick(&rx, &ry, &sAt);
        if (sAt && nowMs - sAt <= 200ull) {
            float leadSec = 0.f;
            if (d->isGeneratedFrame) {
                // Mid-pair generated frame: if logic hasn't ticked ahead yet, predict half a real frame forward.
                leadSec = (snap.haveNewest && dstPose.tick == snap.newest.tick)
                              ? std::clamp((float)(0.5 * snap.avgRealFrameSec), 0.f, 0.025f)
                              : std::clamp((float)Secs(t0 - dstPose.at), 0.f, 0.012f);
            } else {
                leadSec = std::clamp((float)Secs(t0 - dstPose.at), 0.f, 0.012f);
            }
            const float maxPredDeg = (std::min)(g_cfg.maxDeg * 0.5f, 6.f);
            dstPose = snap.predictor.Predict(dstPose, rx, ry, leadSec, maxPredDeg, gated, &usedPred);
        }
    }

    // Real frame uses HUD-less color copy as warp source + original backbuffer for unwarped UI pixels;
    // Generated frame warps FI output (interpolated animation) + keeps unwarped UI via R8 UI mask.
    const bool useHudless = (!d->isGeneratedFrame && ringHudless != nullptr && ringUiMask != nullptr);
    const bool hasUiMask = (ringUiMask != nullptr);

    const WarpEval ev = EvaluateWarp(snap.haveSrc ? snap.src : Pose{}, dstPose, (uint32_t)dstRd.Width, dstRd.Height,
                                     g_cfg.maxDeg, g_cfg.flip, gated, hasUiMask, useHudless);

    bool fgLocked = false;
    if (ev.decision == WarpDecision::kWarp && TryAcquireSRWLockShared(&g_fgLock)) {
        fgLocked = true;
    }

    if (ev.decision != WarpDecision::kWarp || !fgLocked || !g_fgArmed.load(std::memory_order_acquire) ||
        !EnsureFgGpu(g_fg, dev, dstRd.Format)) {
        if (fgLocked) ReleaseSRWLockShared(&g_fgLock);
        RecordFallbackCopy(cl, src, srcEntry, dst, dstEntry);
        switch (ev.decision) {
            case WarpDecision::kGated: ++g_fgSt.copyGated; break;
            case WarpDecision::kDeadzone: ++g_fgSt.copyDeadzone; break;
            case WarpDecision::kCut: ++g_fgSt.copyCut; break;
            case WarpDecision::kBadLens: ++g_fgSt.copyBadLens; break;
            case WarpDecision::kNoPose: ++g_fgSt.copyNoPose; break;
            default: ++g_fgSt.copyFallback; break;
        }
        if (copyLocked) ReleaseSRWLockShared(&g_copy.lock);
        finishStats();
        return;
    }

    // Record Mode B warp pass into FFX's open PresentQueue command list (never Close/Execute/Signal/Present!).
    ID3D12Resource* warpSrcTex = useHudless ? ringHudless : src;
    ID3D12Resource* maskTex = hasUiMask ? ringUiMask : src;  // valid binding even when tans.z == 0

    const UINT slotIdx = (UINT)(g_fg.slot++ % kFgDescSlots);
    D3D12_CPU_DESCRIPTOR_HANDLE rtvCpu = g_fg.rtv->GetCPUDescriptorHandleForHeapStart();
    rtvCpu.ptr += (SIZE_T)slotIdx * g_fg.rtvInc;
    D3D12_RENDER_TARGET_VIEW_DESC rtvDesc{};
    rtvDesc.Format = ResolveRtvFormat(dstRd.Format);
    rtvDesc.ViewDimension = D3D12_RTV_DIMENSION_TEXTURE2D;
    dev->CreateRenderTargetView(dst, &rtvDesc, rtvCpu);

    D3D12_CPU_DESCRIPTOR_HANDLE srvCpu = g_fg.srv->GetCPUDescriptorHandleForHeapStart();
    srvCpu.ptr += (SIZE_T)(slotIdx * 3) * g_fg.srvInc;
    D3D12_GPU_DESCRIPTOR_HANDLE srvGpu = g_fg.srv->GetGPUDescriptorHandleForHeapStart();
    srvGpu.ptr += (UINT64)(slotIdx * 3) * g_fg.srvInc;

    auto mkSrv = [&](ID3D12Resource* tex, DXGI_FORMAT fmt, UINT offset) {
        D3D12_SHADER_RESOURCE_VIEW_DESC sd{};
        sd.Format = ResolveSrvFormat(fmt);
        sd.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
        sd.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
        sd.Texture2D.MipLevels = 1;
        D3D12_CPU_DESCRIPTOR_HANDLE h = srvCpu;
        h.ptr += (SIZE_T)offset * g_fg.srvInc;
        dev->CreateShaderResourceView(tex, &sd, h);
    };
    mkSrv(warpSrcTex, useHudless ? warpSrcTex->GetDesc().Format : srcRd.Format, 0);
    mkSrv(src, srcRd.Format, 1);
    mkSrv(maskTex, hasUiMask ? maskTex->GetDesc().Format : srcRd.Format, 2);

    D3D12_RESOURCE_BARRIER pre[2]{};
    D3D12_RESOURCE_BARRIER post[2]{};
    UINT nPre = 0, nPost = 0;
    auto pushB = [](D3D12_RESOURCE_BARRIER* arr, UINT& n, ID3D12Resource* res, D3D12_RESOURCE_STATES before,
                    D3D12_RESOURCE_STATES after) {
        if (before == after) return;
        D3D12_RESOURCE_BARRIER& b = arr[n++];
        b.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
        b.Transition.pResource = res;
        b.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
        b.Transition.StateBefore = before;
        b.Transition.StateAfter = after;
    };
    // Note: ringHudless and ringUiMask are ALREADY in PIXEL_SHADER_RESOURCE (ordered before InterpolationFence).
    pushB(pre, nPre, src, srcEntry, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
    pushB(pre, nPre, dst, dstEntry, D3D12_RESOURCE_STATE_RENDER_TARGET);
    pushB(post, nPost, src, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, srcEntry);
    pushB(post, nPost, dst, D3D12_RESOURCE_STATE_RENDER_TARGET, dstEntry);

    if (nPre) cl->ResourceBarrier(nPre, pre);
    cl->SetPipelineState(g_fg.pso);
    cl->SetGraphicsRootSignature(g_fg.rs);
    ID3D12DescriptorHeap* heaps[1] = {g_fg.srv};
    cl->SetDescriptorHeaps(1, heaps);
    cl->SetGraphicsRootDescriptorTable(1, srvGpu);
    cl->SetGraphicsRoot32BitConstants(0, 40, ev.cb.k, 0);
    D3D12_VIEWPORT vp{0.f, 0.f, (float)dstRd.Width, (float)dstRd.Height, 0.f, 1.f};
    D3D12_RECT sr{0, 0, (LONG)dstRd.Width, (LONG)dstRd.Height};
    cl->RSSetViewports(1, &vp);
    cl->RSSetScissorRects(1, &sr);
    cl->OMSetRenderTargets(1, &rtvCpu, FALSE, nullptr);
    cl->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    cl->DrawInstanced(3, 1, 0, 0);
    if (nPost) cl->ResourceBarrier(nPost, post);
    g_lastFgGpuUseQpc.store(Qpc(), std::memory_order_release);
    ReleaseSRWLockShared(&g_fgLock);

    if (d->isGeneratedFrame) ++g_fgSt.warpedGen;
    else ++g_fgSt.warpedReal;
    if (hasUiMask) ++g_fgSt.uiSplitUsed;
    if (useHudless) ++g_fgSt.hudlessUsed;
    if (usedPred) ++g_fgSt.predUsed;
    g_fgSt.sumDeg += ev.angleDeg;
    g_fgSt.maxDeg = (std::max)(g_fgSt.maxDeg, (double)ev.angleDeg);

    if (copyLocked) ReleaseSRWLockShared(&g_copy.lock);
    finishStats();
}

void WarpFgPresentFallbackOnly(FfxCallbackDescFrameGenerationPresent* d) {
    __try {
        if (!d || !d->commandList || !d->currentBackBuffer.resource || !d->outputSwapChainBuffer.resource) return;
        RecordFallbackCopy(static_cast<ID3D12GraphicsCommandList*>(d->commandList),
                           static_cast<ID3D12Resource*>(d->currentBackBuffer.resource),
                           static_cast<D3D12_RESOURCE_STATES>(FfxStateToD3D12Bits(d->currentBackBuffer.state)),
                           static_cast<ID3D12Resource*>(d->outputSwapChainBuffer.resource),
                           static_cast<D3D12_RESOURCE_STATES>(FfxStateToD3D12Bits(d->outputSwapChainBuffer.state)));
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
}

}  // namespace

extern "C" int32_t WarpFgPresent(FfxCallbackDescFrameGenerationPresent* d, void* /*userCtx*/) {
    DWORD faultCode = 0;
    __try {
        WarpFgPresentBody(d);
    } __except (faultCode = GetExceptionCode(), EXCEPTION_EXECUTE_HANDLER) {
        if (!g_fgFaulted.exchange(true, std::memory_order_acq_rel)) {
            FLOG("FG-on callback faulted 0x%08lX - one-way fallback to bit-exact copy", (unsigned long)faultCode);
        }
        WarpFgPresentFallbackOnly(d);
    }
    return kFfxApiReturnOk;
}

void TeardownFgGpuResources(const char* reason) {
    if (!g_fgHasGpu.load(std::memory_order_acquire) && !g_copy.ok && !g_fg.ok) return;
    g_fgArmed.store(false, std::memory_order_release);
    AcquireSRWLockExclusive(&g_fgLock);
    // If a presenter-thread warp draw was recorded within the last 100 ms, wait out any in-flight GPU work
    // referencing g_fg / g_copy textures before releasing COM objects. In menus/teardown this is 0 ms.
    const int64_t lastUse = g_lastFgGpuUseQpc.load(std::memory_order_acquire);
    if (lastUse > 0) {
        const double elapsedMs = Secs(Qpc() - lastUse) * 1000.0;
        if (elapsedMs >= 0.0 && elapsedMs < 100.0) {
            const DWORD waitMs = static_cast<DWORD>(std::ceil(100.0 - elapsedMs));
            if (waitMs > 0 && waitMs <= 100) Sleep(waitMs);
        }
    }
    const bool hadAny = g_copy.ok || g_fg.ok;
    DestroyCopyRing(g_copy);
    DestroyFgGpu(g_fg);
    g_fgHasGpu.store(false, std::memory_order_release);
    ReleaseSRWLockExclusive(&g_fgLock);
    if (hadAny) {
        FLOG("FG-on GPU resources released (%s)", reason ? reason : "teardown");
    }
}

}  // namespace fwarp
