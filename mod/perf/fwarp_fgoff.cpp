// fwarp_fgoff.cpp - FrameWarp Mode A (frame gen off): warps the finished back buffer at the bottom Present.
#include "fwarp_internal.h"

namespace fwarp {

Ctx g_c;

namespace {
void WaitIdle(Ctx& c) {
    if (c.fence && c.ev && c.fence->GetCompletedValue() < c.fenceVal &&
        SUCCEEDED(c.fence->SetEventOnCompletion(c.fenceVal, c.ev)))
        WaitForSingleObject(c.ev, 1000);
}

}  // namespace

void Destroy(Ctx& c) {
    WaitIdle(c);
    Rel(c.scratch);
    Rel(c.pso);
    Rel(c.rs);
    Rel(c.rtv);
    Rel(c.srv);
    Rel(c.cl);
    for (auto& a : c.alloc) Rel(a);
    Rel(c.fence);
    if (c.ev) {
        CloseHandle(c.ev);
        c.ev = nullptr;
    }
    c = Ctx{};
}

namespace {
bool Build(Ctx& c, ID3D12Device* dev, ID3D12CommandQueue* q) {
    c.dev = dev;
    c.q = q;
    if (!CompileShaders()) return false;
    for (auto& a : c.alloc)
        if (FAILED(dev->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&a)))) return false;
    if (FAILED(dev->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, c.alloc[0], nullptr, IID_PPV_ARGS(&c.cl))))
        return false;
    c.cl->Close();
    if (FAILED(dev->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&c.fence)))) return false;
    c.ev = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    if (!c.ev) return false;
    D3D12_DESCRIPTOR_HEAP_DESC hd{};
    hd.Type = D3D12_DESCRIPTOR_HEAP_TYPE_RTV;
    hd.NumDescriptors = kRing;
    if (FAILED(dev->CreateDescriptorHeap(&hd, IID_PPV_ARGS(&c.rtv)))) return false;
    c.rtvInc = dev->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);
    hd.Type = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;
    hd.NumDescriptors = 1;
    hd.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
    if (FAILED(dev->CreateDescriptorHeap(&hd, IID_PPV_ARGS(&c.srv)))) return false;

    using SerializeFn =
        HRESULT(WINAPI*)(const D3D12_ROOT_SIGNATURE_DESC*, D3D_ROOT_SIGNATURE_VERSION, ID3DBlob**, ID3DBlob**);
    HMODULE d3d12 = GetModuleHandleW(L"d3d12.dll");
    auto serialize = d3d12 ? reinterpret_cast<SerializeFn>(GetProcAddress(d3d12, "D3D12SerializeRootSignature")) : nullptr;
    if (!serialize) return false;
    D3D12_ROOT_PARAMETER rp[2]{};
    rp[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
    rp[0].Constants.ShaderRegister = 0;
    rp[0].Constants.Num32BitValues = 40;
    rp[0].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
    D3D12_DESCRIPTOR_RANGE range{};
    range.RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV;
    range.NumDescriptors = 1;
    rp[1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
    rp[1].DescriptorTable.NumDescriptorRanges = 1;
    rp[1].DescriptorTable.pDescriptorRanges = &range;
    rp[1].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
    D3D12_STATIC_SAMPLER_DESC ss{};
    ss.Filter = D3D12_FILTER_MIN_MAG_MIP_LINEAR;
    ss.AddressU = ss.AddressV = ss.AddressW = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
    ss.MaxLOD = D3D12_FLOAT32_MAX;
    ss.ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
    D3D12_ROOT_SIGNATURE_DESC rsd{};
    rsd.NumParameters = 2;
    rsd.pParameters = rp;
    rsd.NumStaticSamplers = 1;
    rsd.pStaticSamplers = &ss;
    ID3DBlob* blob = nullptr;
    ID3DBlob* err = nullptr;
    HRESULT hr = serialize(&rsd, D3D_ROOT_SIGNATURE_VERSION_1, &blob, &err);
    Rel(err);
    if (FAILED(hr)) return false;
    hr = dev->CreateRootSignature(0, blob->GetBufferPointer(), blob->GetBufferSize(), IID_PPV_ARGS(&c.rs));
    Rel(blob);
    if (FAILED(hr)) return false;
    c.ok = true;
    return true;
}

bool EnsurePso(Ctx& c, DXGI_FORMAT rawFmt) {
    const DXGI_FORMAT fmt = ResolveRtvFormat(rawFmt);
    if (c.pso && c.psoFmt == fmt) return true;
    WaitIdle(c);
    Rel(c.pso);
    D3D12_GRAPHICS_PIPELINE_STATE_DESC d{};
    d.pRootSignature = c.rs;
    d.VS = {g_vs->GetBufferPointer(), g_vs->GetBufferSize()};
    d.PS = {g_ps->GetBufferPointer(), g_ps->GetBufferSize()};
    d.BlendState.RenderTarget[0].RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;
    d.SampleMask = UINT_MAX;
    d.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID;
    d.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;
    d.RasterizerState.DepthClipEnable = TRUE;
    d.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
    d.NumRenderTargets = 1;
    d.RTVFormats[0] = fmt;
    d.SampleDesc.Count = 1;
    if (FAILED(c.dev->CreateGraphicsPipelineState(&d, IID_PPV_ARGS(&c.pso)))) {
        FLOG("pipeline for format %d failed - off", (int)fmt);
        return false;
    }
    c.psoFmt = fmt;
    return true;
}

bool EnsureScratch(Ctx& c, const D3D12_RESOURCE_DESC& bd) {
    if (c.scratch && c.sw == (UINT)bd.Width && c.sh == bd.Height && c.sfmt == bd.Format) return true;
    WaitIdle(c);
    Rel(c.scratch);
    D3D12_HEAP_PROPERTIES hp{};
    hp.Type = D3D12_HEAP_TYPE_DEFAULT;
    D3D12_RESOURCE_DESC rd{};
    rd.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
    rd.Width = bd.Width;
    rd.Height = bd.Height;
    rd.DepthOrArraySize = 1;
    rd.MipLevels = 1;
    rd.Format = bd.Format;
    rd.SampleDesc.Count = 1;
    if (FAILED(c.dev->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &rd,
                                              D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, nullptr,
                                              IID_PPV_ARGS(&c.scratch)))) {
        FLOG("scratch %llux%u format %d failed - off", (unsigned long long)bd.Width, bd.Height, (int)bd.Format);
        return false;
    }
    D3D12_SHADER_RESOURCE_VIEW_DESC sd{};
    sd.Format = ResolveSrvFormat(bd.Format);
    sd.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
    sd.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
    sd.Texture2D.MipLevels = 1;
    c.dev->CreateShaderResourceView(c.scratch, &sd, c.srv->GetCPUDescriptorHandleForHeapStart());
    c.sw = (UINT)bd.Width;
    c.sh = bd.Height;
    c.sfmt = bd.Format;
    FLOG("scratch %ux%u format %d ready", c.sw, c.sh, (int)c.sfmt);
    return true;
}
}  // namespace

// ---- Mode A (FG off, opt-in via FrameWarpFgOff = 1): Late Camera Warp at Bottom Present (#192458 + #192773) ----------
bool Apply(ID3D12Device* dev, ID3D12CommandQueue* q, IDXGISwapChain3* sc3, int64_t now) {
    if (!On() || !g_cfg.fgOff || !dev || !q || !sc3) return false;
    if (g_mode.load(std::memory_order_acquire) == 2) return false;  // Mode 2 = Mode B identity diagnostic only
    const int64_t t0 = Qpc();
    bool warped = false;
    struct Done {
        const int64_t t0;
        const bool& w;
        ~Done() { CostAdd(w ? 0 : 7, Qpc() - t0); }
    } doneTimer{t0, warped};

    // ---- poses ----
    Pose p{};
    const bool have = ReadPose(p, now);
    Pose dst{};
    Pose src{};
    bool haveSrc = false;
    if (have) {
        SharedWrite([&](SharedPoseState& s) {
            s.ring.Push(p);
            if (const Pose* n = s.ring.Newest()) {
                dst = *n;
                if (const Pose* sp = s.ring.FindAtOrBefore(dst.tick - (uint32_t)g_cfg.lag)) {
                    src = *sp;
                    haveSrc = true;
                }
            }
        });
    }

    if (!g_w.start) g_w.start = now;
    ++g_w.presents;
    if (Secs(now - g_w.start) >= 30.0) {
        FLOG("30 s: presents %u warped %u (avg %.2f max %.2f deg) identity: same pose %u, no src pose %u, "
             "cut %u, bad lens %u, gated %u",
             g_w.presents, g_w.warped, g_w.warped ? g_w.sumDeg / g_w.warped : 0.0, g_w.maxDeg, g_w.same, g_w.noPose,
             g_w.cut, g_w.badLens, g_w.gated);
        CostLog();
        g_w = Win{};
        g_w.start = now;
    }

    if (!have || !dst.valid || !haveSrc) {
        ++g_w.noPose;
        return false;
    }

    const bool gated = IsGatedOff();
    // Evaluate gating/deadzone/cut before touching the GPU
    const WarpEval preEv = EvaluateWarp(src, dst, 1920, 1080, g_cfg.maxDeg, g_cfg.flip, gated);
    if (preEv.decision != WarpDecision::kWarp) {
        switch (preEv.decision) {
            case WarpDecision::kGated: ++g_w.gated; break;
            case WarpDecision::kDeadzone: ++g_w.same; break;
            case WarpDecision::kCut: ++g_w.cut; break;
            case WarpDecision::kBadLens: ++g_w.badLens; break;
            default: ++g_w.noPose; break;
        }
        return false;
    }

    // ---- GPU ----
    int64_t tp = Qpc();
    CostAdd(1, tp - t0);
    if (g_c.ok && g_c.q != q) Destroy(g_c);
    if (!g_c.ok && !Build(g_c, dev, q)) {
        FLOG("context build failed - off for this session");
        Destroy(g_c);
        g_dead.store(true, std::memory_order_release);
        return false;
    }
    Ctx& c = g_c;
    const UINT idx = sc3->GetCurrentBackBufferIndex();
    ID3D12Resource* bb = nullptr;
    if (FAILED(sc3->GetBuffer(idx, IID_PPV_ARGS(&bb))) || !bb) return false;
    bool done = false;
    WarpEval ev{};
    do {
        const D3D12_RESOURCE_DESC rd = bb->GetDesc();
        if (rd.Width < 64 || rd.Height < 64) break;
        ev = EvaluateWarp(src, dst, (uint32_t)rd.Width, rd.Height, g_cfg.maxDeg, g_cfg.flip, gated);
        if (ev.decision != WarpDecision::kWarp) break;
        if (!EnsurePso(c, rd.Format) || !EnsureScratch(c, rd)) {
            g_dead.store(true, std::memory_order_release);
            break;
        }
        const int slot = (int)(c.frame % kRing);
        {
            const int64_t t = Qpc();
            CostAdd(2, t - tp);
            tp = t;
        }
        if (c.fence->GetCompletedValue() < c.slotVal[slot]) {
            if (g_cost) ++g_cost->waits;
            if (FAILED(c.fence->SetEventOnCompletion(c.slotVal[slot], c.ev)) ||
                WaitForSingleObject(c.ev, 50) != WAIT_OBJECT_0)
                break;  // GPU far behind: no warp this frame
        }
        {
            const int64_t t = Qpc();
            CostAdd(3, t - tp);
            tp = t;
        }
        if (FAILED(c.alloc[slot]->Reset()) || FAILED(c.cl->Reset(c.alloc[slot], c.pso))) {
            g_dead.store(true, std::memory_order_release);
            break;
        }
        D3D12_RESOURCE_BARRIER b[2]{};
        for (auto& x : b) {
            x.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
            x.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
        }
        b[0].Transition.pResource = bb;
        b[0].Transition.StateBefore = D3D12_RESOURCE_STATE_PRESENT;
        b[0].Transition.StateAfter = D3D12_RESOURCE_STATE_COPY_SOURCE;
        b[1].Transition.pResource = c.scratch;
        b[1].Transition.StateBefore = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
        b[1].Transition.StateAfter = D3D12_RESOURCE_STATE_COPY_DEST;
        c.cl->ResourceBarrier(2, b);
        c.cl->CopyResource(c.scratch, bb);
        b[0].Transition.StateBefore = D3D12_RESOURCE_STATE_COPY_SOURCE;
        b[0].Transition.StateAfter = D3D12_RESOURCE_STATE_RENDER_TARGET;
        b[1].Transition.StateBefore = D3D12_RESOURCE_STATE_COPY_DEST;
        b[1].Transition.StateAfter = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
        c.cl->ResourceBarrier(2, b);

        D3D12_CPU_DESCRIPTOR_HANDLE rtv = c.rtv->GetCPUDescriptorHandleForHeapStart();
        rtv.ptr += (SIZE_T)slot * c.rtvInc;
        D3D12_RENDER_TARGET_VIEW_DESC rtvDesc{};
        rtvDesc.Format = ResolveRtvFormat(rd.Format);
        rtvDesc.ViewDimension = D3D12_RTV_DIMENSION_TEXTURE2D;
        {
            const int64_t t = Qpc();
            c.dev->CreateRenderTargetView(bb, &rtvDesc, rtv);
            const int64_t t2 = Qpc();
            CostAdd(8, t2 - t);
            tp += t2 - t;
        }
        c.cl->OMSetRenderTargets(1, &rtv, FALSE, nullptr);
        D3D12_VIEWPORT vp{0, 0, (float)rd.Width, (float)rd.Height, 0, 1};
        D3D12_RECT sr{0, 0, (LONG)rd.Width, (LONG)rd.Height};
        c.cl->RSSetViewports(1, &vp);
        c.cl->RSSetScissorRects(1, &sr);
        c.cl->SetGraphicsRootSignature(c.rs);
        c.cl->SetDescriptorHeaps(1, &c.srv);
        c.cl->SetGraphicsRootDescriptorTable(1, c.srv->GetGPUDescriptorHandleForHeapStart());
        c.cl->SetGraphicsRoot32BitConstants(0, 40, ev.cb.k, 0);
        c.cl->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        c.cl->DrawInstanced(3, 1, 0, 0);
        b[0].Transition.StateBefore = D3D12_RESOURCE_STATE_RENDER_TARGET;
        b[0].Transition.StateAfter = D3D12_RESOURCE_STATE_PRESENT;
        c.cl->ResourceBarrier(1, b);
        if (FAILED(c.cl->Close())) {
            g_dead.store(true, std::memory_order_release);
            break;
        }
        {
            const int64_t t = Qpc();
            CostAdd(4, t - tp);
            tp = t;
        }
        ID3D12CommandList* lists[1] = {c.cl};
        q->ExecuteCommandLists(1, lists);
        {
            const int64_t t = Qpc();
            CostAdd(5, t - tp);
            tp = t;
        }
        const HRESULT shr = q->Signal(c.fence, ++c.fenceVal);
        CostAdd(6, Qpc() - tp);
        if (FAILED(shr)) {
            FLOG("Signal failed (device removed?) - off");
            g_dead.store(true, std::memory_order_release);
            break;
        }
        c.slotVal[slot] = c.fenceVal;
        ++c.frame;
        done = true;
    } while (false);
    bb->Release();
    if (g_dead.load(std::memory_order_acquire)) FLOG("disabled after a failure");
    if (!done) return false;
    warped = true;
    ++g_w.warped;
    g_w.sumDeg += ev.angleDeg;
    g_w.maxDeg = (std::max)(g_w.maxDeg, (double)ev.angleDeg);
    if (g_w.logged < (uint32_t)g_cfg.logFrames) {
        ++g_w.logged;
        FLOG("POSE t=%.4f tick %u->%u yaw %.3f->%.3f pitch %.3f->%.3f d=%.3f deg eye moved %.2f lens %.2f deg",
             Secs(now - g_w.start), src.tick, dst.tick, YawDeg(ev.bs), YawDeg(ev.bd), PitchDeg(ev.bs), PitchDeg(ev.bd),
             ev.angleDeg, ev.eyeMove, src.lens * kRadToDeg);
    }
    return true;
}

}  // namespace fwarp
