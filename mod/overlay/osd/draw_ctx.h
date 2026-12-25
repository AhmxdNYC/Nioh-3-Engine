// ---- drawing with D3D12 -----------------------------------------------------------------------------------------------
// What the overlay needs on the GPU, one set per context of the Present tool: made on its first DRAW, released on its CONTEXT_LOST. No
// reference to a back buffer is kept.
template <class T>
void SafeRelease(T*& p) {
    if (p) p->Release();
    p = nullptr;
}
#include "layer_tex.h"

struct Ctx {
    uint64_t id = 0;                 // the tool's context this belongs to (0 = nothing made)
    bool ok = false;                 // false with an id: it failed, nothing is drawn on that context
    ID3D12Device* dev = nullptr;     // the tool's, valid until CONTEXT_LOST
    ID3D12Fence* fence = nullptr;
    HANDLE ev = nullptr;
    uint64_t fenceVal = 0, slotVal[kRing] = {};
    ID3D12CommandAllocator* alloc[kRing] = {};
    ID3D12GraphicsCommandList* cl = nullptr;
    ID3D12DescriptorHeap* rtv = nullptr;
    UINT rtvInc = 0;
    ID3D12Resource* upload = nullptr;
    uint8_t* mapped = nullptr;
    ID3D12RootSignature* rs = nullptr;
    ID3D12PipelineState* pso = nullptr;
    // controller-display atlases: SRV heap slot 0 = null SRV (nothing uploaded yet), 1 = Xbox, 2 = DualSense (each written once,
    // before any command list references it)
    ID3D12DescriptorHeap* srv = nullptr;
    UINT srvInc = 0;
    ID3D12Resource* tex[2] = {};
    ID3D12Resource* texUp[2] = {};  // staging buffer, released once the copy's fence value passed
    uint64_t texUpVal[2] = {};
    LayerTexSet layers;  // external layers: SRV heap slots 3 + slot (layer_tex.h)
    DXGI_FORMAT psoFmt = DXGI_FORMAT_UNKNOWN;
    uint64_t frame = 0;
};
Ctx g_ctx;    // the game's
// #173519: with FSR frame generation the game draws real frames only; the presenter presents every displayed one on a context of its own.
Ctx g_fgCtx;
bool Drawing() { return !g_disabled && (g_ctx.ok || g_fgCtx.ok); }

void WaitIdle(Ctx& c, DWORD ms) {
    if (!c.fence || !c.ev || c.fence->GetCompletedValue() >= c.fenceVal) return;
    if (SUCCEEDED(c.fence->SetEventOnCompletion(c.fenceVal, c.ev))) WaitForSingleObject(c.ev, ms);
}

void DestroyCtx(Ctx& c) {
    WaitIdle(c, 1500);  // the old context's last submission must be done before anything it uses is released
    if (c.upload && c.mapped) c.upload->Unmap(0, nullptr);
    for (int i = 0; i < 2; ++i) {
        SafeRelease(c.tex[i]);
        SafeRelease(c.texUp[i]);
    }
    LayerTexFreeAll(c.layers);
    LayerFailsForget();
    SafeRelease(c.srv);
    SafeRelease(c.pso);
    SafeRelease(c.rs);
    SafeRelease(c.upload);
    SafeRelease(c.rtv);
    SafeRelease(c.cl);
    for (auto& a : c.alloc) SafeRelease(a);
    SafeRelease(c.fence);
    if (c.ev) CloseHandle(c.ev);
    c = Ctx{};
}

#define CHECK(expr, what)                                                                     \
    do {                                                                                      \
        HRESULT hr_ = (expr);                                                                 \
        if (FAILED(hr_)) {                                                                    \
            OLOG("%s failed (hr %08lX) - nothing is drawn on this swapchain", what, (unsigned long)hr_); \
            return false;                                                             \
        }                                                                                     \
    } while (0)

bool BuildCtx(Ctx& c, const N3PrFrame& f) {
    c.id = f.context;
    c.dev = static_cast<ID3D12Device*>(f.device);
    CHECK(c.dev->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&c.fence)), "CreateFence");
    c.ev = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    if (!c.ev) { OLOG("CreateEvent failed"); return false; }
    for (auto& a : c.alloc) CHECK(c.dev->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&a)), "CreateCommandAllocator");
    CHECK(c.dev->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, c.alloc[0], nullptr, IID_PPV_ARGS(&c.cl)), "CreateCommandList");
    CHECK(c.cl->Close(), "CommandList::Close");

    D3D12_DESCRIPTOR_HEAP_DESC hd{};
    hd.Type = D3D12_DESCRIPTOR_HEAP_TYPE_RTV;
    hd.NumDescriptors = kRing;
    CHECK(c.dev->CreateDescriptorHeap(&hd, IID_PPV_ARGS(&c.rtv)), "CreateDescriptorHeap(RTV)");
    c.rtvInc = c.dev->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);
    D3D12_DESCRIPTOR_HEAP_DESC sh{};
    sh.Type = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;
    sh.NumDescriptors = 3 + kLayerSlots;
    sh.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
    CHECK(c.dev->CreateDescriptorHeap(&sh, IID_PPV_ARGS(&c.srv)), "CreateDescriptorHeap(SRV)");
    c.srvInc = c.dev->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
    {
        D3D12_SHADER_RESOURCE_VIEW_DESC nd{};
        nd.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        nd.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
        nd.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
        nd.Texture2D.MipLevels = 1;
        D3D12_CPU_DESCRIPTOR_HANDLE h = c.srv->GetCPUDescriptorHandleForHeapStart();
        for (int i = 0; i < 3 + kLayerSlots; ++i, h.ptr += c.srvInc) c.dev->CreateShaderResourceView(nullptr, &nd, h);
    }

    D3D12_HEAP_PROPERTIES hp{};
    hp.Type = D3D12_HEAP_TYPE_UPLOAD;
    D3D12_RESOURCE_DESC rd{};
    rd.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
    rd.Width = kFontCb + (UINT64)kRing * kSlotBytes;
    rd.Height = 1;
    rd.DepthOrArraySize = 1;
    rd.MipLevels = 1;
    rd.SampleDesc.Count = 1;
    rd.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    CHECK(c.dev->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &rd, D3D12_RESOURCE_STATE_GENERIC_READ, nullptr,
                                         IID_PPV_ARGS(&c.upload)),
          "CreateCommittedResource(upload)");
    D3D12_RANGE none{0, 0};
    void* m = nullptr;
    CHECK(c.upload->Map(0, &none, &m), "Map(upload)");
    c.mapped = (uint8_t*)m;
    memset(c.mapped, 0, kFontCb);
    memcpy(c.mapped, n3_osd_strokes, sizeof(n3_osd_strokes));

    using SerializeFn = HRESULT(WINAPI*)(const D3D12_ROOT_SIGNATURE_DESC*, D3D_ROOT_SIGNATURE_VERSION, ID3DBlob**, ID3DBlob**);
    HMODULE d3d12 = GetModuleHandleW(L"d3d12.dll");
    auto serialize = d3d12 ? reinterpret_cast<SerializeFn>(GetProcAddress(d3d12, "D3D12SerializeRootSignature")) : nullptr;
    if (!serialize) { OLOG("D3D12SerializeRootSignature not found"); return false; }
    D3D12_ROOT_PARAMETER rp[3]{};
    rp[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV;
    rp[0].Descriptor.ShaderRegister = 0;
    rp[0].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
    rp[1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
    rp[1].Constants.ShaderRegister = 1;
    rp[1].Constants.Num32BitValues = 4;
    rp[1].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;
    D3D12_DESCRIPTOR_RANGE range{};  // t0: controller-display atlas
    range.RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV;
    range.NumDescriptors = 1;
    range.BaseShaderRegister = 0;
    rp[2].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
    rp[2].DescriptorTable.NumDescriptorRanges = 1;
    rp[2].DescriptorTable.pDescriptorRanges = &range;
    rp[2].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
    D3D12_STATIC_SAMPLER_DESC ss{};
    ss.Filter = D3D12_FILTER_MIN_MAG_MIP_LINEAR;
    ss.AddressU = ss.AddressV = ss.AddressW = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
    ss.MaxLOD = D3D12_FLOAT32_MAX;
    ss.ShaderRegister = 0;
    ss.ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
    D3D12_ROOT_SIGNATURE_DESC rsd{};
    rsd.NumParameters = 3;
    rsd.pParameters = rp;
    rsd.NumStaticSamplers = 1;
    rsd.pStaticSamplers = &ss;
    rsd.Flags = D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT;
    ID3DBlob* blob = nullptr;
    ID3DBlob* err = nullptr;
    HRESULT hr = serialize(&rsd, D3D_ROOT_SIGNATURE_VERSION_1, &blob, &err);
    if (FAILED(hr)) {
        OLOG("D3D12SerializeRootSignature failed (hr %08lX) %s", (unsigned long)hr,
             err ? (const char*)err->GetBufferPointer() : "");
        SafeRelease(err);
        return false;
    }
    SafeRelease(err);
    hr = c.dev->CreateRootSignature(0, blob->GetBufferPointer(), blob->GetBufferSize(), IID_PPV_ARGS(&c.rs));
    SafeRelease(blob);
    CHECK(hr, "CreateRootSignature");
    c.ok = true;
    OLOG("ready to draw on context %llu (%ux%u, format %u%s)", (unsigned long long)c.id, f.width, f.height, f.format,
         f.flags & N3PR_FF_FG_CONTEXT ? ", every displayed frame" : "");
    return true;
}

// fixed blend / rasterizer / depth state of the overlay pipeline (EnsurePso)
static __forceinline void EnsurePsoState(D3D12_GRAPHICS_PIPELINE_STATE_DESC& d) {
    D3D12_RENDER_TARGET_BLEND_DESC& b = d.BlendState.RenderTarget[0];
    b.BlendEnable = TRUE;
    b.SrcBlend = D3D12_BLEND_SRC_ALPHA;
    b.DestBlend = D3D12_BLEND_INV_SRC_ALPHA;
    b.BlendOp = D3D12_BLEND_OP_ADD;
    b.SrcBlendAlpha = D3D12_BLEND_ZERO;
    b.DestBlendAlpha = D3D12_BLEND_ONE;
    b.BlendOpAlpha = D3D12_BLEND_OP_ADD;
    b.LogicOp = D3D12_LOGIC_OP_NOOP;
    b.RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;
    d.SampleMask = UINT_MAX;
    d.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID;
    d.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;
    d.RasterizerState.DepthClipEnable = TRUE;
    d.DepthStencilState.DepthEnable = FALSE;
    d.DepthStencilState.StencilEnable = FALSE;
}

bool EnsurePso(Ctx& c, DXGI_FORMAT fmt) {
    if (c.pso && c.psoFmt == fmt) return true;
    switch (fmt) {
        case DXGI_FORMAT_R8G8B8A8_UNORM:
        case DXGI_FORMAT_B8G8R8A8_UNORM:
        case DXGI_FORMAT_R10G10B10A2_UNORM:
        case DXGI_FORMAT_R16G16B16A16_FLOAT:
        case DXGI_FORMAT_R8G8B8A8_UNORM_SRGB:
        case DXGI_FORMAT_B8G8R8A8_UNORM_SRGB: break;
        default: OLOG("back buffer format %d not supported - nothing is drawn on this swapchain", (int)fmt); return false;
    }
    if (c.pso) {
        WaitIdle(c, 500);  // in-flight lists still reference the old PSO
        SafeRelease(c.pso);
    }
    static const D3D12_INPUT_ELEMENT_DESC il[4] = {
        {"RECT", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 0, D3D12_INPUT_CLASSIFICATION_PER_INSTANCE_DATA, 1},
        {"GLYPH", 0, DXGI_FORMAT_R32_UINT, 0, 16, D3D12_INPUT_CLASSIFICATION_PER_INSTANCE_DATA, 1},
        {"COLOR", 0, DXGI_FORMAT_R32_UINT, 0, 20, D3D12_INPUT_CLASSIFICATION_PER_INSTANCE_DATA, 1},
        {"UV", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 24, D3D12_INPUT_CLASSIFICATION_PER_INSTANCE_DATA, 1},
    };
    D3D12_GRAPHICS_PIPELINE_STATE_DESC d{};
    d.pRootSignature = c.rs;
    d.VS = {kOsdVS, sizeof(kOsdVS)};
    d.PS = {kOsdPS, sizeof(kOsdPS)};
    EnsurePsoState(d);
    d.InputLayout = {il, 4};
    d.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
    d.NumRenderTargets = 1;
    d.RTVFormats[0] = fmt;
    d.SampleDesc.Count = 1;
    CHECK(c.dev->CreateGraphicsPipelineState(&d, IID_PPV_ARGS(&c.pso)), "CreateGraphicsPipelineState");
    c.psoFmt = fmt;
    OLOG("pipeline created for back buffer format %d", (int)fmt);
    return true;
}

// records the upload of a decoded controller-display atlas into this frame's command list (once per skin and context) and
// writes its SRV. false = could not (the pad group is then dropped for this frame; logged once).
bool EnsurePadTexture(Ctx& c, int skin) {
    if (c.tex[skin]) return true;
    static bool logged = false;
    if (g_padAtlas[skin].state != 2) return false;
    const padviz_png::Atlas& A = g_padAtlas[skin].a;
    D3D12_HEAP_PROPERTIES hp{};
    hp.Type = D3D12_HEAP_TYPE_DEFAULT;
    D3D12_RESOURCE_DESC td{};
    td.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
    td.Width = (UINT64)A.w;
    td.Height = (UINT)A.h;
    td.DepthOrArraySize = 1;
    td.MipLevels = (UINT16)A.levels;
    td.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    td.SampleDesc.Count = 1;
    td.Layout = D3D12_TEXTURE_LAYOUT_UNKNOWN;
    ID3D12Resource* tex = nullptr;
    HRESULT hr = c.dev->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &td, D3D12_RESOURCE_STATE_COPY_DEST, nullptr,
                                                IID_PPV_ARGS(&tex));
    if (FAILED(hr) || !tex) {
        if (!logged) OLOG("controller display: CreateCommittedResource(atlas) failed (hr %08lX)", (unsigned long)hr);
        logged = true;
        return false;
    }
    D3D12_PLACED_SUBRESOURCE_FOOTPRINT fp[12]{};
    UINT rows[12]{};
    UINT64 rowBytes[12]{}, total = 0;
    c.dev->GetCopyableFootprints(&td, 0, (UINT)A.levels, 0, fp, rows, rowBytes, &total);
    D3D12_HEAP_PROPERTIES up{};
    up.Type = D3D12_HEAP_TYPE_UPLOAD;
    D3D12_RESOURCE_DESC bd{};
    bd.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
    bd.Width = total;
    bd.Height = 1;
    bd.DepthOrArraySize = 1;
    bd.MipLevels = 1;
    bd.SampleDesc.Count = 1;
    bd.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    ID3D12Resource* stage = nullptr;
    uint8_t* m = nullptr;
    hr = c.dev->CreateCommittedResource(&up, D3D12_HEAP_FLAG_NONE, &bd, D3D12_RESOURCE_STATE_GENERIC_READ, nullptr, IID_PPV_ARGS(&stage));
    D3D12_RANGE none{0, 0};
    if (FAILED(hr) || !stage || FAILED(stage->Map(0, &none, (void**)&m))) {
        if (!logged) OLOG("controller display: atlas staging buffer failed (hr %08lX)", (unsigned long)hr);
        logged = true;
        SafeRelease(stage);
        tex->Release();
        return false;
    }
    int lw = A.w, lh = A.h;
    for (int l = 0; l < A.levels; ++l) {
        const size_t srcRow = (size_t)lw * 4;
        for (UINT y = 0; y < rows[l] && y < (UINT)lh; ++y)
            memcpy(m + fp[l].Offset + (size_t)y * fp[l].Footprint.RowPitch, &A.px[A.off[l] + y * srcRow], srcRow);
        D3D12_TEXTURE_COPY_LOCATION dst{}, src{};
        dst.pResource = tex;
        dst.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
        dst.SubresourceIndex = (UINT)l;
        src.pResource = stage;
        src.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
        src.PlacedFootprint = fp[l];
        c.cl->CopyTextureRegion(&dst, 0, 0, 0, &src, nullptr);
        lw = std::max(1, lw / 2);
        lh = std::max(1, lh / 2);
    }
    stage->Unmap(0, nullptr);
    D3D12_RESOURCE_BARRIER br{};
    br.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    br.Transition.pResource = tex;
    br.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
    br.Transition.StateBefore = D3D12_RESOURCE_STATE_COPY_DEST;
    br.Transition.StateAfter = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
    c.cl->ResourceBarrier(1, &br);
    D3D12_SHADER_RESOURCE_VIEW_DESC sd{};
    sd.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    sd.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
    sd.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
    sd.Texture2D.MipLevels = (UINT)A.levels;
    D3D12_CPU_DESCRIPTOR_HANDLE h = c.srv->GetCPUDescriptorHandleForHeapStart();
    h.ptr += (SIZE_T)(1 + skin) * c.srvInc;
    c.dev->CreateShaderResourceView(tex, &sd, h);
    c.tex[skin] = tex;
    c.texUp[skin] = stage;
    c.texUpVal[skin] = c.fenceVal + 1;  // the Signal that follows this frame's ExecuteCommandLists
    OLOG("controller display: %s atlas uploaded (%dx%d, %d mips, %llu KB)", skin ? "DualSense" : "Xbox", A.w, A.h, A.levels,
         (unsigned long long)(total >> 10));
    return true;
}

// external layers visible this frame: their quads go after the overlay's (g_n grows); g_layerInst[i] = instance index or -1
void BuildLayers(UINT W, UINT H) {
    for (int i = 0; i < kLayers; ++i) g_layerInst[i] = -1;
    const uint64_t nowMs = GetTickCount64();
    AcquireSRWLockShared(&g_layerLock);
    {   // 2.0.16-test6: the Boss Rush HUD's on-screen state is logged on every change (test5: whether the end card was on screen was not in the log)
        const ExtLayer& R = g_layer[kRushLayer];
        const int st = !R.on || !R.px ? 0 : nowMs - R.stampMs > (uint64_t)kLayerStaleMs ? 1 : g_rushLayerHide ? 2 : g_rushAboveFade ? 4 : 3;
        static int last = 0;
        if (st != last) {
            static const char* const kSt[] = {"off", "stale (not refreshed for 1 s): hidden", "hidden (game menu / mod menu open)", "drawn (run HUD, under the fade)", "drawn (end card, over the fade)"};
            OLOG("Boss Rush HUD layer: %s -> %s (%dx%d at %d,%d)", kSt[last], kSt[st], R.w, R.h, R.x, R.y);
            last = st;
        }
    }
    for (int i = 0; i < kLayers; ++i) {
        const ExtLayer& L = g_layer[i];
        if (LayerFailed(i) || !L.on || !L.px || L.w <= 0 || L.h <= 0 || L.alpha <= 0.0f || nowMs - L.stampMs > (uint64_t)kLayerStaleMs) continue;
        // hidden over a game menu / the mod menu, whoever sent it (the sender need not ask)
        if (i == kRushLayer ? g_rushLayerHide : i != kMenuLayer && g_menu->hide_layer(i)) continue;
        if (g_n >= kMaxInst) break;
        // caller pixels -> back buffer pixels (the same when the back buffer matches the client area); whole pixels keep it sharp
        const float sx = (float)W / (float)L.refW, sy = (float)H / (float)L.refH;
        const float x = std::floor(L.x * sx + 0.5f), y = std::floor(L.y * sy + 0.5f);
        const float w = std::floor(L.w * sx + 0.5f), h = std::floor(L.h * sy + 0.5f);
        const uint32_t a = (uint32_t)std::clamp(L.alpha * 255.0f + 0.5f, 0.0f, 255.0f);
        g_layerInst[i] = g_n;
        g_inst[g_n++] = {x, y, w, h, kSprite, 0x00FFFFFFu | (a << 24), 0, 0, 1, 1};
    }
    ReleaseSRWLockShared(&g_layerLock);
}

// f: the tool's DRAW stage. Returns true when something was drawn.
bool DrawFrame(Ctx& c, const N3PrFrame& f) {
    if (c.id != f.context) {
        DestroyCtx(c);
        if (!BuildCtx(c, f)) return false;
    }
    if (!c.ok) return false;
    auto* const bb = static_cast<ID3D12Resource*>(f.back_buffer);
    const DXGI_FORMAT fmt = (DXGI_FORMAT)f.format;
    const UINT W = f.width, H = f.height;
    bool drawn = false;
    do {
        if (W < 64 || H < 64) break;
        if (!EnsurePso(c, fmt)) { c.ok = false; break; }
        BuildOverlay(W, H, f.qpc);
        int nOverlay = g_n;  // quads [0, nOverlay) are the overlay's; the external layers' follow
        BuildLayers(W, H);
        if (g_n == 0) break;
        const int slot = (int)(c.frame % kRing);
        if (c.fence->GetCompletedValue() < c.slotVal[slot]) {
            if (FAILED(c.fence->SetEventOnCompletion(c.slotVal[slot], c.ev)) ||
                WaitForSingleObject(c.ev, 50) != WAIT_OBJECT_0) {
                ++g_st.skips;  // GPU far behind: skip the overlay this frame rather than stall the presenter
                break;
            }
        }
        const UINT64 off = kFontCb + (UINT64)slot * kSlotBytes;
        memcpy(c.mapped + off, g_inst, (size_t)g_n * kInstBytes);
        if (FAILED(c.alloc[slot]->Reset()) || FAILED(c.cl->Reset(c.alloc[slot], c.pso))) {
            OLOG("command allocator/list reset failed - overlay off");
            c.ok = false;
            break;
        }
        D3D12_RESOURCE_BARRIER br{};
        br.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
        br.Transition.pResource = bb;
        br.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
        br.Transition.StateBefore = D3D12_RESOURCE_STATE_PRESENT;
        br.Transition.StateAfter = D3D12_RESOURCE_STATE_RENDER_TARGET;
        c.cl->ResourceBarrier(1, &br);
        for (int i = 0; i < 2; ++i)  // staging buffers of finished atlas uploads
            if (c.texUp[i] && c.fence->GetCompletedValue() >= c.texUpVal[i]) SafeRelease(c.texUp[i]);
        for (int i = 0; i < kLayers; ++i) {  // external layers: upload a new image (read under the lock; skipped while the caller writes)
            if (g_layerInst[i] < 0) continue;
            bool ok = false;
            if (TryAcquireSRWLockShared(&g_layerLock)) {
                const ExtLayer& L = g_layer[i];
                if (L.px && L.w > 0 && L.h > 0) {
                    D3D12_CPU_DESCRIPTOR_HANDLE first = c.srv->GetCPUDescriptorHandleForHeapStart();
                    first.ptr += (SIZE_T)3 * c.srvInc;
                    ok = LayerTexUpdate(c.dev, c.cl, first, c.srvInc, c.layers, i, L, c.fenceVal, c.fence->GetCompletedValue(), i == kMenuLayer ? 128 : 1);
                }
                ReleaseSRWLockShared(&g_layerLock);
            } else {
                ok = c.layers.cur[i].ready;
            }
            if (!ok) { g_layerInst[i] = -1; continue; }
            const LayerTex& lt = c.layers.cur[i];  // the image is the top left part of its texture
            Inst* quad = reinterpret_cast<Inst*>(c.mapped + off) + g_layerInst[i];
            quad->u1 = (float)lt.w / (float)lt.capW;
            quad->v1 = (float)lt.h / (float)lt.capH;
        }
        if (g_padSkin >= 0 && g_nPad > g_nMain && !EnsurePadTexture(c, g_padSkin)) {
            // no atlas on the GPU: drop the pad group (the menu quads after it move down)
            const int drop = g_nPad - g_nMain;
            memmove(c.mapped + off + (size_t)g_nMain * kInstBytes, c.mapped + off + (size_t)g_nPad * kInstBytes,
                    (size_t)(g_n - g_nPad) * kInstBytes);
            g_n -= drop;
            g_nPad = g_nMain;
            g_nRush -= drop;
            g_padSkin = -1;
            nOverlay -= drop;
            for (int i = 0; i < kLayers; ++i)
                if (g_layerInst[i] >= 0) g_layerInst[i] -= drop;
        }
        D3D12_CPU_DESCRIPTOR_HANDLE rtv = c.rtv->GetCPUDescriptorHandleForHeapStart();
        rtv.ptr += (SIZE_T)slot * c.rtvInc;
        c.dev->CreateRenderTargetView(bb, nullptr, rtv);
        c.cl->OMSetRenderTargets(1, &rtv, FALSE, nullptr);
        D3D12_VIEWPORT vp{0, 0, (float)W, (float)H, 0, 1};
        D3D12_RECT sr{0, 0, (LONG)W, (LONG)H};
        c.cl->RSSetViewports(1, &vp);
        c.cl->RSSetScissorRects(1, &sr);
        c.cl->SetGraphicsRootSignature(c.rs);
        const D3D12_GPU_VIRTUAL_ADDRESS va = c.upload->GetGPUVirtualAddress();
        c.cl->SetGraphicsRootConstantBufferView(0, va);
        c.cl->SetDescriptorHeaps(1, &c.srv);
        D3D12_GPU_DESCRIPTOR_HANDLE th = c.srv->GetGPUDescriptorHandleForHeapStart();
        if (g_padSkin >= 0 && c.tex[g_padSkin]) th.ptr += (UINT64)(1 + g_padSkin) * c.srvInc;
        c.cl->SetGraphicsRootDescriptorTable(2, th);
        float bright = 1.0f;
        if (fmt == DXGI_FORMAT_R16G16B16A16_FLOAT) bright = 2.5f;  // scRGB: 1.0 = 80 nits
        else if (fmt == DXGI_FORMAT_R10G10B10A2_UNORM && f.color_space == DXGI_COLOR_SPACE_RGB_FULL_G2084_NONE_P2020)
            bright = 0.55f;  // HDR10 PQ: keep text near 150-200 nits instead of 10000
        // the pixel shader derives font texels from one scale constant, so the counter and the menu are two draws
        float consts[4] = {1.0f / W, 1.0f / H, CounterScaleImpl(W, H), bright * g_cfg.brightness};
        c.cl->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
        D3D12_VERTEX_BUFFER_VIEW vbv{va + off, (UINT)g_n * kInstBytes, kInstBytes};
        c.cl->IASetVertexBuffers(0, 1, &vbv);
        const bool rushAbove = g_rushAboveFade;  // 2.0.16-test6: the Boss Rush end card goes over the fade (drawn after the main group)
        for (int i = 0; i < kLayers; ++i) {  // external layers first: under the fade, the FPS counter and the mod menu
            if (g_layerInst[i] < 0 || i == kMenuLayer || (i == kRushLayer && rushAbove)) continue;
            D3D12_GPU_DESCRIPTOR_HANDLE lh = c.srv->GetGPUDescriptorHandleForHeapStart();
            lh.ptr += (UINT64)(3 + c.layers.cur[i].slot) * c.srvInc;
            c.cl->SetGraphicsRootDescriptorTable(2, lh);
            c.cl->SetGraphicsRoot32BitConstants(1, 4, consts, 0);
            c.cl->DrawInstanced(4, 1, 0, (UINT)g_layerInst[i]);
        }
        c.cl->SetGraphicsRootDescriptorTable(2, th);
        if (g_nMain > 0) {
            c.cl->SetGraphicsRoot32BitConstants(1, 4, consts, 0);
            c.cl->DrawInstanced(4, (UINT)g_nMain, 0, 0);
        }
        if (rushAbove && g_layerInst[kRushLayer] >= 0) {  // over the fade quad (the first main quad) and the FPS counter, under the mod menu
            D3D12_GPU_DESCRIPTOR_HANDLE lh = c.srv->GetGPUDescriptorHandleForHeapStart();
            lh.ptr += (UINT64)(3 + c.layers.cur[kRushLayer].slot) * c.srvInc;
            c.cl->SetGraphicsRootDescriptorTable(2, lh);
            c.cl->SetGraphicsRoot32BitConstants(1, 4, consts, 0);
            c.cl->DrawInstanced(4, 1, 0, (UINT)g_layerInst[kRushLayer]);
            c.cl->SetGraphicsRootDescriptorTable(2, th);
        }
        if (g_nPad > g_nMain) {
            consts[2] = g_padScale;
            c.cl->SetGraphicsRoot32BitConstants(1, 4, consts, 0);
            c.cl->DrawInstanced(4, (UINT)(g_nPad - g_nMain), 0, (UINT)g_nMain);
        }
        if (g_nRush > g_nPad) {  // Boss Rush HUD (osd/rushhud.h)
            consts[2] = g_rushScale;
            c.cl->SetGraphicsRoot32BitConstants(1, 4, consts, 0);
            c.cl->DrawInstanced(4, (UINT)(g_nRush - g_nPad), 0, (UINT)g_nPad);
        }
        if (g_layerInst[kMenuLayer] >= 0) {  // the mod menu's picture: over everything, its quads (mouse pointer) on top
            D3D12_GPU_DESCRIPTOR_HANDLE lh = c.srv->GetGPUDescriptorHandleForHeapStart();
            lh.ptr += (UINT64)(3 + c.layers.cur[kMenuLayer].slot) * c.srvInc;
            c.cl->SetGraphicsRootDescriptorTable(2, lh);
            c.cl->SetGraphicsRoot32BitConstants(1, 4, consts, 0);
            c.cl->DrawInstanced(4, 1, 0, (UINT)g_layerInst[kMenuLayer]);
            c.cl->SetGraphicsRootDescriptorTable(2, th);
        }
        if (nOverlay > g_nRush) {
            consts[2] = g_menuScale;
            c.cl->SetGraphicsRoot32BitConstants(1, 4, consts, 0);
            c.cl->DrawInstanced(4, (UINT)(nOverlay - g_nRush), 0, (UINT)g_nRush);
        }
        std::swap(br.Transition.StateBefore, br.Transition.StateAfter);
        c.cl->ResourceBarrier(1, &br);
        if (FAILED(c.cl->Close())) {
            OLOG("command list Close failed - overlay off");
            c.ok = false;
            break;
        }
        ID3D12CommandList* lists[1] = {c.cl};
        // inside a frame-generation proxy's Present only the proxy's queue is ordered with its copy of the back buffer (#172772)
        auto* const sq = static_cast<ID3D12CommandQueue*>(f.proxy_queue ? f.proxy_queue : f.queue);
        sq->ExecuteCommandLists(1, lists);
        const HRESULT shr = sq->Signal(c.fence, ++c.fenceVal);
        if (FAILED(shr)) {
            OLOG("queue Signal failed (device removed?) - overlay off");
            c.ok = false;
            break;
        }
        c.slotVal[slot] = c.fenceVal;
        ++c.frame;
        drawn = true;
    } while (false);
    return drawn;
}
