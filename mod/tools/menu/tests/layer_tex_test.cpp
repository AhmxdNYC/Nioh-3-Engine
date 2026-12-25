// layer_tex_test.cpp - the overlay's layer textures (overlay/osd/layer_tex.h) on a real D3D12 device (WARP): resizing never waits for the
// GPU and never frees what a frame in flight may use; one layer's failure stays its own; the picture arrives right, whole or by lines.
#include <windows.h>
#include <d3d12.h>
#include <dxgi1_4.h>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>
#pragma comment(lib, "d3d12.lib")
#pragma comment(lib, "dxgi.lib")
constexpr int kLayers = 10;
struct ExtLayer {
    uint8_t* px = nullptr;
    int w = 0, h = 0;
    uint64_t gen = 0;
    int dirty0 = 0, dirty1 = 0;
    uint64_t dirtyBase = 0;
    mutable volatile uint64_t dirtySeen = 0;
};
#define OLOG(...) (printf(__VA_ARGS__), printf("\n"))
#include "../../../overlay/osd/layer_tex.h"

static int g_bad = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); ++g_bad; } } while (0)
#define HR(e) do { if (FAILED(e)) { printf("FAIL line %d: %s\n", __LINE__, #e); return 1; } } while (0)
static ULONG Refs(IUnknown* p) { p->AddRef(); return p->Release(); }

int main() {
    IDXGIFactory4* f = nullptr;
    IDXGIAdapter* warp = nullptr;
    ID3D12Device* dev = nullptr;
    HR(CreateDXGIFactory1(IID_PPV_ARGS(&f)));
    HR(f->EnumWarpAdapter(IID_PPV_ARGS(&warp)));
    HR(D3D12CreateDevice(warp, D3D_FEATURE_LEVEL_11_0, IID_PPV_ARGS(&dev)));
    D3D12_COMMAND_QUEUE_DESC qd{};
    ID3D12CommandQueue* q = nullptr;
    ID3D12CommandAllocator* al = nullptr;
    ID3D12GraphicsCommandList* cl = nullptr;
    ID3D12Fence* fence = nullptr;
    ID3D12DescriptorHeap* heap = nullptr;
    HR(dev->CreateCommandQueue(&qd, IID_PPV_ARGS(&q)));
    HR(dev->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&al)));
    HR(dev->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, al, nullptr, IID_PPV_ARGS(&cl)));
    HR(dev->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&fence)));
    D3D12_DESCRIPTOR_HEAP_DESC hd{};
    hd.Type = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;
    hd.NumDescriptors = kLayerSlots;
    HR(dev->CreateDescriptorHeap(&hd, IID_PPV_ARGS(&heap)));
    const UINT inc = dev->GetDescriptorHandleIncrementSize(hd.Type);
    const auto slot0 = heap->GetCPUDescriptorHandleForHeapStart();
    static LayerTexSet s;
    std::vector<uint8_t> px((size_t)4096 * 2200 * 4, 0);
    ExtLayer L;
    L.px = px.data();
    uint64_t sent = 0;
    auto up = [&](int i, int w, int h, uint64_t done, int round) {
        L.w = w; L.h = h; ++L.gen;
        return LayerTexUpdate(dev, cl, slot0, inc, s, i, L, sent, done, round);
    };

    // ---- 1. sizes change every frame while the GPU has finished nothing: no wait, nothing in use is freed, descriptors are not reused
    CHECK(up(0, 600, 300, 0, 1));
    ++sent;
    std::vector<ID3D12Resource*> texs{s.cur[0].tex};
    texs[0]->AddRef();
    int slots = 1 << s.cur[0].slot;
    const ULONGLONG t0 = GetTickCount64();
    for (int n = 1; n <= kLayerOld; ++n, ++sent) {
        CHECK(up(0, 600 + n, 300, 0, 1));
        texs.push_back(s.cur[0].tex);
        texs.back()->AddRef();
        CHECK(!(slots & 1 << s.cur[0].slot));
        slots |= 1 << s.cur[0].slot;
    }
    CHECK(s.oldN == kLayerOld);
    CHECK(up(0, 700, 300, 0, 1) && s.cur[0].tex == texs.back() && s.cur[0].w == 600 + kLayerOld);  // too far behind: the last image stays
    CHECK(GetTickCount64() - t0 < 400);
    for (auto* t : texs) CHECK(Refs(t) == 2);                                   // ours and theirs: all alive
    LayerTexCollect(s, 3);                                                      // the GPU finished frame 3
    CHECK(s.oldN == kLayerOld - 3 && Refs(texs[0]) == 1 && Refs(texs[2]) == 1 && Refs(texs[3]) == 2);
    CHECK(up(0, 700, 300, sent, 1) && s.cur[0].capW == 700 && s.oldN == 1);     // everything done but the one just put aside
    LayerTexCollect(s, sent);
    CHECK(s.oldN == 0);
    for (auto* t : texs) CHECK(t->Release() == 0);

    // ---- 2. the menu's layer keeps its texture for small changes, and gives a far too large one back
    CHECK(up(5, 1044, 950, sent, 128));
    ID3D12Resource* menu = s.cur[5].tex;
    CHECK(s.cur[5].capW == 1152 && s.cur[5].capH == 1024);
    ++sent;
    for (int w = 1000; w <= 1152; w += 8, ++sent) CHECK(up(5, w, 960, sent, 128) && s.cur[5].tex == menu && s.cur[5].w == w);
    CHECK(up(5, 1153, 950, sent, 128) && s.cur[5].tex != menu && up(5, 300, 200, sent, 128) && s.cur[5].capW == 384);

    // ---- 3. one layer's failure is its own, and over with a new context
    CHECK(!up(1, 100000, 100000, sent, 1) && LayerFailed(1) && !LayerFailed(0) && !LayerFailed(5));
    CHECK(!up(1, 64, 64, sent, 1));                                             // not tried again every frame
    CHECK(up(2, 64, 64, sent, 1) && up(5, 310, 200, sent, 128));
    LayerFailsForget();
    CHECK(!LayerFailed(1) && up(1, 64, 64, sent, 1));
    CHECK(up(1, 64, 64, sent, 1));
    CHECK(!up(1, 100000, 100000, sent, 1) && LayerFailed(1));
    InterlockedExchange64(&g_layerFailAt[1], (LONG64)(GetTickCount64() - kLayerRetryMs));
    CHECK(!LayerFailed(1) && up(1, 64, 64, sent, 1) && !g_layerFailAt[1]);      // in the same context: after a while

    // ---- 4. the pixels: a whole image, then a part of it, read back from the texture
    HR(cl->Close()); HR(al->Reset()); HR(cl->Reset(al, nullptr));               // what was recorded so far is never run
    LayerTexFreeAll(s);
    for (size_t i = 0; i < px.size(); ++i) px[i] = (uint8_t)(i * 7 + i / 4096);
    const int w = 333, h = 77;
    CHECK(up(5, w, h, sent, 128));
    const uint64_t base = L.gen;
    auto run = [&](ID3D12Resource* back) {
        if (back) {
            D3D12_RESOURCE_BARRIER b{};
            b.Transition.pResource = s.cur[5].tex;
            b.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
            b.Transition.StateBefore = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
            b.Transition.StateAfter = D3D12_RESOURCE_STATE_COPY_SOURCE;
            cl->ResourceBarrier(1, &b);
            D3D12_TEXTURE_COPY_LOCATION d{}, sr{};
            d.pResource = back;
            d.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
            d.PlacedFootprint.Footprint = {DXGI_FORMAT_B8G8R8A8_UNORM, (UINT)s.cur[5].capW, (UINT)s.cur[5].capH, 1, s.cur[5].pitch};
            sr.pResource = s.cur[5].tex;
            sr.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
            cl->CopyTextureRegion(&d, 0, 0, 0, &sr, nullptr);
        }
        bool ok = SUCCEEDED(cl->Close());
        ID3D12CommandList* l[] = {cl};
        q->ExecuteCommandLists(1, l);
        q->Signal(fence, ++sent);
        const HANDLE e = CreateEventW(nullptr, FALSE, FALSE, nullptr);
        fence->SetEventOnCompletion(sent, e);
        ok &= WaitForSingleObject(e, 20000) == WAIT_OBJECT_0;
        CloseHandle(e);
        return ok && SUCCEEDED(al->Reset()) && SUCCEEDED(cl->Reset(al, nullptr)) && SUCCEEDED(dev->GetDeviceRemovedReason());
    };
    CHECK(run(nullptr));
    for (int y = 20; y < 31; ++y) for (int x = 0; x < w * 4; ++x) px[(size_t)y * w * 4 + x] ^= 0x5A;
    px[(size_t)50 * w * 4] ^= 0xFF;  // not in the lines that are said to have changed: must not arrive
    L.dirty0 = 20; L.dirty1 = 31; L.dirtyBase = base;
    CHECK(up(5, w, h, fence->GetCompletedValue(), 128) && L.dirtySeen == L.gen);
    D3D12_HEAP_PROPERTIES hp{};
    hp.Type = D3D12_HEAP_TYPE_READBACK;
    D3D12_RESOURCE_DESC bd{};
    bd.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
    bd.Width = (UINT64)s.cur[5].pitch * s.cur[5].capH;
    bd.Height = bd.DepthOrArraySize = bd.MipLevels = 1;
    bd.SampleDesc.Count = 1;
    bd.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    ID3D12Resource* back = nullptr;
    HR(dev->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &bd, D3D12_RESOURCE_STATE_COPY_DEST, nullptr, IID_PPV_ARGS(&back)));
    CHECK(run(back));
    const uint8_t* m = nullptr;
    HR(back->Map(0, nullptr, (void**)&m));
    px[(size_t)50 * w * 4] ^= 0xFF;
    int wrong = 0;
    for (int y = 0; y < h; ++y) wrong += memcmp(m + (size_t)y * s.cur[5].pitch, &px[(size_t)y * w * 4], (size_t)w * 4) != 0;
    CHECK(wrong == 0);

    {   // what one whole 4K menu picture costs the calling thread (WARP's memory is not a graphics card's: a rough number)
        LARGE_INTEGER a, b, fr;
        ++sent;
        QueryPerformanceFrequency(&fr);
        L.dirty1 = 0;
        for (int n = 0; n < 8; ++n) {
            QueryPerformanceCounter(&a);
            CHECK(up(5, 2088 + n, 1900, sent + 9 + n, 128) && s.cur[5].w == 2088 + n);
            QueryPerformanceCounter(&b);
            printf("whole 4K menu picture%s: %.2f ms\n", n ? "" : " and a new texture", (double)(b.QuadPart - a.QuadPart) * 1000 / (double)fr.QuadPart);
        }
        run(nullptr);
    }
    LayerTexFreeAll(s);
    for (bool u : s.used) CHECK(!u);
    if (g_bad) return 1;
    puts("PASS: layer textures are resized without waiting, freed only when the GPU is done, fail one by one and carry the right pixels");
    return 0;
}
