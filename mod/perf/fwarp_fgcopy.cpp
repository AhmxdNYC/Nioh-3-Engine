// fwarp_fgcopy.cpp - FrameWarp Mode B: copies the HUD-less color and the UI mask on the game queue, for the presenter to read.
#include "fwarp_internal.h"

namespace fwarp {
namespace {

// ---- Game RVAs (every use goes through Grva() -> rvas.json / rvas_gen.h) ---------------------------------------------
constexpr uint32_t kRvaGfxDevice   = 0x45BA588;  // CGraphicsDevice*: +0x7748 UI mask, +0x7740 UI velocity
constexpr uint32_t kOffGfxUiMask   = 0x7748;
}  // namespace

GameCopyRing g_copy;

namespace {
void WaitCopyIdle(GameCopyRing& r) {
    if (r.fence && r.ev && r.fence->GetCompletedValue() < r.fenceVal &&
        SUCCEEDED(r.fence->SetEventOnCompletion(r.fenceVal, r.ev)))
        WaitForSingleObject(r.ev, 1000);
}

}  // namespace

void DestroyCopyRing(GameCopyRing& r) {
    AcquireSRWLockExclusive(&r.lock);
    WaitCopyIdle(r);
    for (auto& s : r.slots) {
        s.hasHudless.store(false, std::memory_order_release);
        s.hasUiMask.store(false, std::memory_order_release);
        s.frameID.store(UINT64_MAX, std::memory_order_release);
        Rel(s.hudless);
        Rel(s.uiMask);
        s.hudW = s.hudH = s.maskW = s.maskH = 0;
        s.hudFmt = s.maskFmt = DXGI_FORMAT_UNKNOWN;
    }
    Rel(r.cl);
    for (auto& a : r.alloc) Rel(a);
    Rel(r.fence);
    if (r.ev) {
        CloseHandle(r.ev);
        r.ev = nullptr;
    }
    r.dev = nullptr;
    r.q = nullptr;
    r.fenceVal = 0;
    for (auto& v : r.slotVal) v = 0;
    r.submitIdx = 0;
    r.ok = false;
    ReleaseSRWLockExclusive(&r.lock);
}

namespace {
bool EnsureCopyRing(GameCopyRing& r, ID3D12Device* dev, ID3D12CommandQueue* q) {
    if (r.dead) return false;
    if (r.ok && r.dev == dev && r.q == q) return true;
    DestroyCopyRing(r);
    AcquireSRWLockExclusive(&r.lock);
    bool built = false;
    do {
        r.dev = dev;
        r.q = q;
        for (auto& a : r.alloc)
            if (FAILED(dev->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&a)))) break;
        if (!r.alloc[kRing - 1]) break;
        if (FAILED(dev->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, r.alloc[0], nullptr, IID_PPV_ARGS(&r.cl))))
            break;
        r.cl->Close();
        if (FAILED(dev->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&r.fence)))) break;
        r.ev = CreateEventW(nullptr, FALSE, FALSE, nullptr);
        if (!r.ev) break;
        r.ok = true;
        g_fgHasGpu.store(true, std::memory_order_release);
        built = true;
    } while (false);
    ReleaseSRWLockExclusive(&r.lock);
    if (!built) {
        DestroyCopyRing(r);
        r.dead = true;
        FLOG("FG copy ring build failed - UI split disabled (using FI output fallback)");
    }
    return built;
}

// Safely validate whether a game FfxApiResource.resource pointer is a direct ID3D12Resource* or an engine texture
// wrapper with ID3D12Resource* at [tex+0x10] (notes/framewarp-fgon-192430.md §2 & §5 item 2).
// Returns an AddRef'd ID3D12Resource* on success (caller must Release).
bool TryQueryD3D12Resource(void* candidate, ID3D12Resource** outRes) {
    *outRes = nullptr;
    if (!candidate || reinterpret_cast<uintptr_t>(candidate) < 0x10000) return false;
    __try {
        void* vt = *reinterpret_cast<void* const*>(candidate);
        if (!vt || reinterpret_cast<uintptr_t>(vt) < 0x10000) return false;
        IUnknown* unk = reinterpret_cast<IUnknown*>(candidate);
        ID3D12Resource* res = nullptr;
        if (SUCCEEDED(unk->QueryInterface(IID_PPV_ARGS(&res))) && res) {
            *outRes = res;
            return true;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    return false;
}

bool ExtractGameD3D12Resource(void* rawPtr, ID3D12Device* expectedDev, ID3D12Resource** outRes, bool* outViaWrapper,
                              D3D12_RESOURCE_DESC* outDesc) {
    *outRes = nullptr;
    *outViaWrapper = false;
    if (!rawPtr || reinterpret_cast<uintptr_t>(rawPtr) < 0x10000) return false;
    ID3D12Resource* res = nullptr;
    bool viaWrap = false;
    if (!TryQueryD3D12Resource(rawPtr, &res)) {
        void* inner = nullptr;
        if (!Rd(reinterpret_cast<uintptr_t>(rawPtr) + 0x10, &inner, 8) || !TryQueryD3D12Resource(inner, &res))
            return false;
        viaWrap = true;
    }
    ID3D12Device* rDev = nullptr;
    const bool sameDev = SUCCEEDED(res->GetDevice(IID_PPV_ARGS(&rDev))) && rDev == expectedDev;
    if (rDev) rDev->Release();
    if (!sameDev) {
        res->Release();
        return false;
    }
    const D3D12_RESOURCE_DESC d = res->GetDesc();
    if (d.Dimension != D3D12_RESOURCE_DIMENSION_TEXTURE2D || d.Width < 64 || d.Height < 64 ||
        d.SampleDesc.Count != 1 || d.Format == DXGI_FORMAT_UNKNOWN) {
        res->Release();
        return false;
    }
    *outRes = res;
    *outViaWrapper = viaWrap;
    *outDesc = d;
    return true;
}

bool EnsureCopyTex(ID3D12Device* dev, ID3D12Resource*& tex, uint32_t& curW, uint32_t& curH, DXGI_FORMAT& curFmt,
                   const D3D12_RESOURCE_DESC& srcDesc) {
    if (tex && curW == (uint32_t)srcDesc.Width && curH == srcDesc.Height && curFmt == srcDesc.Format) return true;
    Rel(tex);
    D3D12_HEAP_PROPERTIES hp{};
    hp.Type = D3D12_HEAP_TYPE_DEFAULT;
    D3D12_RESOURCE_DESC rd{};
    rd.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
    rd.Width = srcDesc.Width;
    rd.Height = srcDesc.Height;
    rd.DepthOrArraySize = 1;
    rd.MipLevels = 1;
    rd.Format = srcDesc.Format;
    rd.SampleDesc.Count = 1;
    if (FAILED(dev->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &rd,
                                            D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, nullptr, IID_PPV_ARGS(&tex)))) {
        curW = curH = 0;
        curFmt = DXGI_FORMAT_UNKNOWN;
        return false;
    }
    curW = (uint32_t)srcDesc.Width;
    curH = srcDesc.Height;
    curFmt = srcDesc.Format;
    return true;
}

}  // namespace

void CopyGameResourcesOnGameQueue(ID3D12Device* dev, ID3D12CommandQueue* gameQ, uint64_t frameID,
                                  uintptr_t fgDescAddr) {
    if (!g_cfg.uiSplit || g_copy.dead || !dev || !gameQ) return;
    FfxApiResource hudDesc{}, maskDesc{};
    if (!Rd(fgDescAddr + kOffFgHudless, &hudDesc, sizeof(hudDesc))) return;
    Rd(fgDescAddr + kOffFgUiMask, &maskDesc, sizeof(maskDesc));

    ID3D12Resource* hudRes = nullptr;
    ID3D12Resource* maskRes = nullptr;
    bool hudWrap = false, maskWrap = false;
    D3D12_RESOURCE_DESC hudRd{}, maskRd{};
    const bool haveHud = ExtractGameD3D12Resource(hudDesc.resource, dev, &hudRes, &hudWrap, &hudRd);
    const bool haveMask = ExtractGameD3D12Resource(maskDesc.resource, dev, &maskRes, &maskWrap, &maskRd);

    if (!g_copy.loggedTexProbe && (haveHud || haveMask)) {
        g_copy.loggedTexProbe = true;
        // Also verify §5 item 2: whether [CGraphicsDevice 0x45BA588]+0x7748 matches desc+0xA0 UI mask.
        uintptr_t gfxDev = 0;
        void* gfxMaskPtr = nullptr;
        if (Rd(g_base + Grva(kRvaGfxDevice), &gfxDev, 8) && gfxDev >= 0x10000)
            Rd(gfxDev + kOffGfxUiMask, &gfxMaskPtr, 8);
        FLOG("FG tex probe: hudless=%p(%s %llux%u fmt=%d ffxSt=0x%X) uiMask=%p(%s %llux%u fmt=%d ffxSt=0x%X) "
             "gfxDev+7748=%p match=%d",
             hudRes, hudWrap ? "wrap+10" : "direct", (unsigned long long)hudRd.Width, hudRd.Height, (int)hudRd.Format,
             hudDesc.state, maskRes, maskWrap ? "wrap+10" : "direct", (unsigned long long)maskRd.Width, maskRd.Height,
             (int)maskRd.Format, maskDesc.state, gfxMaskPtr, (gfxMaskPtr == maskDesc.resource) ? 1 : 0);
    }

    if (!haveHud && !haveMask) {
        Rel(hudRes);
        Rel(maskRes);
        return;
    }

    if (!EnsureCopyRing(g_copy, dev, gameQ)) {
        Rel(hudRes);
        Rel(maskRes);
        return;
    }

    const int ringSlot = (int)(frameID % (uint64_t)kCopyRing);
    CopySlot& s = g_copy.slots[ringSlot];
    const bool needAlloc =
        (haveHud && (!s.hudless || s.hudW != (uint32_t)hudRd.Width || s.hudH != hudRd.Height || s.hudFmt != hudRd.Format)) ||
        (haveMask && (!s.uiMask || s.maskW != (uint32_t)maskRd.Width || s.maskH != maskRd.Height || s.maskFmt != maskRd.Format));

    if (needAlloc) {
        AcquireSRWLockExclusive(&g_copy.lock);
        WaitCopyIdle(g_copy);
        if (haveHud) EnsureCopyTex(dev, s.hudless, s.hudW, s.hudH, s.hudFmt, hudRd);
        if (haveMask) EnsureCopyTex(dev, s.uiMask, s.maskW, s.maskH, s.maskFmt, maskRd);
        ReleaseSRWLockExclusive(&g_copy.lock);
    }

    const bool copyHud = haveHud && s.hudless != nullptr;
    const bool copyMask = haveMask && s.uiMask != nullptr;
    if (!copyHud && !copyMask) {
        Rel(hudRes);
        Rel(maskRes);
        return;
    }

    const int aSlot = (int)(g_copy.submitIdx % kRing);
    if (g_copy.fence->GetCompletedValue() < g_copy.slotVal[aSlot]) {
        if (FAILED(g_copy.fence->SetEventOnCompletion(g_copy.slotVal[aSlot], g_copy.ev)) ||
            WaitForSingleObject(g_copy.ev, 20) != WAIT_OBJECT_0) {
            Rel(hudRes);
            Rel(maskRes);
            return;  // game queue far behind: skip copy this frame, presenter falls back cleanly
        }
    }

    // Mark slot in-progress before recording
    s.hasHudless.store(false, std::memory_order_release);
    s.hasUiMask.store(false, std::memory_order_release);

    if (FAILED(g_copy.alloc[aSlot]->Reset()) || FAILED(g_copy.cl->Reset(g_copy.alloc[aSlot], nullptr))) {
        g_copy.dead = true;
        Rel(hudRes);
        Rel(maskRes);
        return;
    }

    D3D12_RESOURCE_BARRIER pre[4]{};
    D3D12_RESOURCE_BARRIER post[4]{};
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

    const D3D12_RESOURCE_STATES hudEntry = static_cast<D3D12_RESOURCE_STATES>(FfxStateToD3D12Bits(hudDesc.state));
    const D3D12_RESOURCE_STATES maskEntry = static_cast<D3D12_RESOURCE_STATES>(FfxStateToD3D12Bits(maskDesc.state));

    if (copyHud) {
        pushB(pre, nPre, hudRes, hudEntry, D3D12_RESOURCE_STATE_COPY_SOURCE);
        pushB(pre, nPre, s.hudless, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_COPY_DEST);
        pushB(post, nPost, hudRes, D3D12_RESOURCE_STATE_COPY_SOURCE, hudEntry);
        pushB(post, nPost, s.hudless, D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
    }
    if (copyMask) {
        pushB(pre, nPre, maskRes, maskEntry, D3D12_RESOURCE_STATE_COPY_SOURCE);
        pushB(pre, nPre, s.uiMask, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_COPY_DEST);
        pushB(post, nPost, maskRes, D3D12_RESOURCE_STATE_COPY_SOURCE, maskEntry);
        pushB(post, nPost, s.uiMask, D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
    }

    if (nPre) g_copy.cl->ResourceBarrier(nPre, pre);
    if (copyHud) g_copy.cl->CopyResource(s.hudless, hudRes);
    if (copyMask) g_copy.cl->CopyResource(s.uiMask, maskRes);
    if (nPost) g_copy.cl->ResourceBarrier(nPost, post);

    if (SUCCEEDED(g_copy.cl->Close())) {
        ID3D12CommandList* lists[1] = {g_copy.cl};
        gameQ->ExecuteCommandLists(1, lists);
        if (SUCCEEDED(gameQ->Signal(g_copy.fence, ++g_copy.fenceVal))) {
            g_copy.slotVal[aSlot] = g_copy.fenceVal;
            ++g_copy.submitIdx;
            // Ordered before InterpolationFence on gameQ, so presenter's Wait(InterpolationFence) makes this visible!
            s.frameID.store(frameID, std::memory_order_release);
            s.hasHudless.store(copyHud, std::memory_order_release);
            s.hasUiMask.store(copyMask, std::memory_order_release);
        }
    }
    Rel(hudRes);
    Rel(maskRes);
}

}  // namespace fwarp
