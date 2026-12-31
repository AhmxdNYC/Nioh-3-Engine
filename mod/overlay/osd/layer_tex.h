// layer_tex.h - GPU textures of the external image layers (layers.h), one set per drawing context. Present thread only; it never waits
// for the GPU: a texture that got the wrong size is put aside with the fence value of the last frame that may use it and released once
// that value has passed. Needs <d3d12.h>, kLayers and ExtLayer. Tests: Nioh3EngineFix/tests/layer_tex_test.cpp.
#pragma once

constexpr int kLayerOld = 6;                         // textures that may wait for the GPU at once
constexpr int kLayerSlots = kLayers + kLayerOld;     // SRV descriptors: one written while a frame in flight uses it is not allowed
constexpr uint64_t kLayerRetryMs = 30000;            // a layer whose texture could not be made tries again after this long

// Layer i's texture could not be made at this time (0 = fine). One layer's trouble never turns off another one.
volatile LONG64 g_layerFailAt[kLayers] = {};
bool LayerFailed(int i) {
    const uint64_t at = (uint64_t)InterlockedCompareExchange64(&g_layerFailAt[i], 0, 0);
    return at && GetTickCount64() - at < kLayerRetryMs;
}
void LayerFailsForget() {  // a new drawing context: everything may work again
    for (volatile LONG64& f : g_layerFailAt) InterlockedExchange64(&f, 0);
}

struct LayerTex {
    ID3D12Resource *tex = nullptr, *stage = nullptr;
    uint8_t* map = nullptr;
    UINT pitch = 0;
    int slot = -1;                // descriptor
    int capW = 0, capH = 0;       // texture size; the image fills its top left w x h
    int w = 0, h = 0;
    uint64_t gen = 0, stageVal = 0;
    bool ready = false;           // holds an image and is in PIXEL_SHADER_RESOURCE
};
struct LayerTexSet {
    LayerTex cur[kLayers];
    struct Old { LayerTex t; uint64_t val; } old[kLayerOld];
    int oldN = 0;
    bool used[kLayerSlots] = {};
};

void LayerTexFree(LayerTexSet& s, LayerTex& t) {
    if (t.stage && t.map) t.stage->Unmap(0, nullptr);
    if (t.stage) t.stage->Release();
    if (t.tex) t.tex->Release();
    if (t.slot >= 0) s.used[t.slot] = false;
    t = LayerTex{};
}
// what the GPU is done with
void LayerTexCollect(LayerTexSet& s, uint64_t doneVal) {
    for (int k = 0; k < s.oldN;) {
        if (s.old[k].val > doneVal) { ++k; continue; }
        LayerTexFree(s, s.old[k].t);
        s.old[k] = s.old[--s.oldN];
        s.old[s.oldN] = {};
    }
}
void LayerTexFreeAll(LayerTexSet& s) {  // the context ends (its GPU work is done)
    for (LayerTex& t : s.cur) LayerTexFree(s, t);
    LayerTexCollect(s, ~0ull);
}

bool LayerTexMake(ID3D12Device* dev, D3D12_CPU_DESCRIPTOR_HANDLE firstSlot, UINT inc, LayerTexSet& s, LayerTex& t, int w, int h, HRESULT* why) {
    D3D12_HEAP_PROPERTIES hp{};
    hp.Type = D3D12_HEAP_TYPE_DEFAULT;
    D3D12_RESOURCE_DESC td{};
    td.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
    td.Width = (UINT64)w;
    td.Height = (UINT)h;
    td.DepthOrArraySize = 1;
    td.MipLevels = 1;
    td.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    td.SampleDesc.Count = 1;
    td.Layout = D3D12_TEXTURE_LAYOUT_UNKNOWN;
    HRESULT hr = dev->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &td, D3D12_RESOURCE_STATE_COPY_DEST, nullptr, IID_PPV_ARGS(&t.tex));
    if (SUCCEEDED(hr)) {
        D3D12_PLACED_SUBRESOURCE_FOOTPRINT fp{};
        UINT64 total = 0;
        dev->GetCopyableFootprints(&td, 0, 1, 0, &fp, nullptr, nullptr, &total);
        t.pitch = fp.Footprint.RowPitch;
        hp.Type = D3D12_HEAP_TYPE_UPLOAD;
        D3D12_RESOURCE_DESC bd{};
        bd.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
        bd.Width = total;
        bd.Height = 1;
        bd.DepthOrArraySize = 1;
        bd.MipLevels = 1;
        bd.SampleDesc.Count = 1;
        bd.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
        hr = dev->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &bd, D3D12_RESOURCE_STATE_GENERIC_READ, nullptr, IID_PPV_ARGS(&t.stage));
        D3D12_RANGE none{0, 0};
        if (SUCCEEDED(hr)) hr = t.stage->Map(0, &none, (void**)&t.map);
    }
    *why = hr;
    if (FAILED(hr) || !t.map) { LayerTexFree(s, t); return false; }
    t.capW = w;
    t.capH = h;
    for (t.slot = 0; s.used[t.slot];) ++t.slot;  // there is one: current + waiting textures never exceed kLayerSlots
    s.used[t.slot] = true;
    D3D12_SHADER_RESOURCE_VIEW_DESC sd{};
    sd.Format = td.Format;
    sd.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
    sd.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
    sd.Texture2D.MipLevels = 1;
    firstSlot.ptr += (SIZE_T)t.slot * inc;
    dev->CreateShaderResourceView(t.tex, &sd, firstSlot);
    return true;
}

// Brings layer i's texture up to date with image L: makes one when the size does not fit and records the copy of the changed lines into
// this frame's command list. `sent` = fence value of the last submitted frame, `done` = what the GPU has finished; this frame will be
// sent + 1. round > 1: the texture is made a little larger, so a menu that is being resized mostly keeps the one it has.
// False = nothing to draw for it this frame.
bool LayerTexUpdate(ID3D12Device* dev, ID3D12GraphicsCommandList* cl, D3D12_CPU_DESCRIPTOR_HANDLE firstSlot, UINT inc, LayerTexSet& s, int i,
                    const ExtLayer& L, uint64_t sent, uint64_t done, int round) {
    LayerTex& t = s.cur[i];
    LayerTexCollect(s, done);
    const int cw = (L.w + round - 1) / round * round, ch = (L.h + round - 1) / round * round;
    const bool fits = t.tex && (round > 1 ? L.w <= t.capW && L.h <= t.capH && (int64_t)t.capW * t.capH <= 2ll * cw * ch : t.capW == L.w && t.capH == L.h);
    if (!fits) {
        if (LayerFailed(i)) return false;
        if (t.tex && s.oldN == kLayerOld) return t.ready;  // the GPU is far behind: the last image stays for now
        if (t.tex) {
            s.old[s.oldN++] = {t, sent};
            t = LayerTex{};
        }
        HRESULT hr = S_OK;
        if (!LayerTexMake(dev, firstSlot, inc, s, t, cw, ch, &hr)) {
            InterlockedExchange64(&g_layerFailAt[i], (LONG64)GetTickCount64());
            static int said = 0;
            if (said++ < 8) OLOG("external layer %d: texture %dx%d failed (hr %08lX) - this layer is off, next try in %d s", i, cw, ch, (unsigned long)hr, (int)(kLayerRetryMs / 1000));
            return false;
        }
        InterlockedExchange64(&g_layerFailAt[i], 0);
        static int made = 0;
        if (made++ < 8) OLOG("external layer %d: %dx%d texture ready", i, cw, ch);
    }
    // a new image: only when the staging buffer's last copy is done (else this frame draws the previous image)
    if ((L.gen != t.gen || L.w != t.w || L.h != t.h) && done >= t.stageVal) {
        const size_t row = (size_t)L.w * 4;
        const bool part = t.ready && L.w == t.w && L.h == t.h && L.dirty1 > L.dirty0 && L.dirty1 <= L.h && t.gen >= L.dirtyBase;  // the rest is on the GPU already
        const int y0 = part ? L.dirty0 : 0, y1 = part ? L.dirty1 : L.h;
        for (int y = y0; y < y1; ++y) memcpy(t.map + (size_t)y * t.pitch, L.px + (size_t)y * row, row);
        D3D12_RESOURCE_BARRIER br{};
        br.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
        br.Transition.pResource = t.tex;
        br.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
        if (t.ready) {
            br.Transition.StateBefore = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
            br.Transition.StateAfter = D3D12_RESOURCE_STATE_COPY_DEST;
            cl->ResourceBarrier(1, &br);
        }
        D3D12_TEXTURE_COPY_LOCATION dst{}, src{};
        dst.pResource = t.tex;
        dst.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
        src.pResource = t.stage;
        src.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
        src.PlacedFootprint.Footprint.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
        src.PlacedFootprint.Footprint.Width = (UINT)t.capW;
        src.PlacedFootprint.Footprint.Height = (UINT)t.capH;
        src.PlacedFootprint.Footprint.Depth = 1;
        src.PlacedFootprint.Footprint.RowPitch = t.pitch;
        const D3D12_BOX lines{0, (UINT)y0, 0, (UINT)L.w, (UINT)y1, 1};
        cl->CopyTextureRegion(&dst, 0, (UINT)y0, 0, &src, &lines);
        br.Transition.StateBefore = D3D12_RESOURCE_STATE_COPY_DEST;
        br.Transition.StateAfter = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
        cl->ResourceBarrier(1, &br);
        t.w = L.w;
        t.h = L.h;
        t.gen = L.gen;
        L.dirtySeen = L.gen;
        t.stageVal = sent + 1;  // the Signal that follows this frame's ExecuteCommandLists
        t.ready = true;
    }
    return t.ready;
}
