// fgstamp3_harness.cpp - FgStamp = 3 (#168566) smoke on a real D3D12 device: 3 copy lists (256 / 64 / 4 MB) per frame through
// fgstamp::Before/After at a fake split site, first PSO tags via OnListCall. Pass: 3 per-tag + 3 per-list FGS3 rows, no device removal.
// Windows: tests/run_fgstamp3_harness.py (MSVC). Linux: zig c++ + Proton wine with vkd3d-proton d3d12/d3d12core + dxvk dxgi in the prefix.
#include <windows.h>
#include <d3d12.h>
#include <cstdio>
#include <cstdarg>
#include <cstring>
#include "../../perf/fgstamp.h"
static int g_fgs3 = 0, g_T = 0, g_L = 0;
static void Log(const char* f, ...) { char b[600]; va_list a; va_start(a, f); vsnprintf(b, sizeof b, f, a); va_end(a); puts(b);
    if (strstr(b, "FGS3: ")) ++g_fgs3; if (strstr(b, "FGS3: T ")) ++g_T; if (strstr(b, "FGS3: L ")) ++g_L; }
__declspec(noinline) void Submit(ID3D12CommandQueue* q, UINT n, ID3D12CommandList* const* lists, void* site) {
    fgstamp::Call c;
    bool on = fgstamp::Before(q, n, lists, site, c);
    q->ExecuteCommandLists(n, lists);
    if (on) fgstamp::After(c);
}
int main() {
    // fake exe image: our own module; site = an address inside it
    HMODULE self = GetModuleHandleW(nullptr);
    wchar_t ini[MAX_PATH]; GetFullPathNameW(L"t.ini", MAX_PATH, ini, nullptr);
    const auto* dos = (const IMAGE_DOS_HEADER*)self;
    const uint32_t rva = 0x1234;
    wchar_t site[32]; swprintf(site, 32, L"%X", rva);
    WritePrivateProfileStringW(L"Profiler", L"FgStamp", L"3", ini);
    WritePrivateProfileStringW(L"Profiler", L"FgStamp_Site", site, ini);
    (void)dos;
    fgstamp::Start(Log, ini, (const unsigned char*)self);
    if (!fgstamp::WantsHooks()) { puts("FAIL WantsHooks"); return 1; }
    ID3D12Device* dev = nullptr;
    if (FAILED(D3D12CreateDevice(nullptr, D3D_FEATURE_LEVEL_11_0, IID_PPV_ARGS(&dev)))) { puts("FAIL device"); return 1; }
    D3D12_COMMAND_QUEUE_DESC qd = {D3D12_COMMAND_LIST_TYPE_DIRECT};
    ID3D12CommandQueue* q; dev->CreateCommandQueue(&qd, IID_PPV_ARGS(&q));
    const UINT64 sz[3] = {256ull << 20, 64ull << 20, 4ull << 20};
    ID3D12Resource *src[3], *dst[3];
    D3D12_HEAP_PROPERTIES hp = {D3D12_HEAP_TYPE_DEFAULT};
    for (int i = 0; i < 3; ++i) {
        D3D12_RESOURCE_DESC rd = {}; rd.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER; rd.Width = sz[i]; rd.Height = rd.DepthOrArraySize = rd.MipLevels = 1;
        rd.SampleDesc.Count = 1; rd.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
        if (FAILED(dev->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &rd, D3D12_RESOURCE_STATE_COMMON, nullptr, IID_PPV_ARGS(&src[i]))) ||
            FAILED(dev->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &rd, D3D12_RESOURCE_STATE_COMMON, nullptr, IID_PPV_ARGS(&dst[i])))) { puts("FAIL res"); return 1; }
    }
    ID3D12CommandAllocator* al[3]; ID3D12GraphicsCommandList* l[3];
    for (int i = 0; i < 3; ++i) { dev->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&al[i]));
        dev->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, al[i], nullptr, IID_PPV_ARGS(&l[i])); l[i]->Close(); }
    ID3D12Fence* f; dev->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&f)); UINT64 fv = 0;
    void* siteAddr = (unsigned char*)self + rva;
    ID3D12CommandList* other = l[2];
    for (int frame = 0; frame < 120; ++frame) {
        for (int i = 0; i < 3; ++i) {
            al[i]->Reset(); l[i]->Reset(al[i], nullptr);
            fgstamp::OnListCall(l[i], 10, (uintptr_t)al[i], 0);                 // Reset, no initial PSO
            fgstamp::OnListCall(l[i], 25, (uintptr_t)(0x1001 + i), 0);         // first SetPipelineState -> set 1..3
            fgstamp::OnListCall(l[i], 25, (uintptr_t)0x10FF, 0);               // later binds ignored
            l[i]->CopyBufferRegion(dst[i], 0, src[i], 0, sz[i]);
            l[i]->Close();
        }
        ID3D12CommandList* ls[3] = {l[0], l[1], l[2]};
        Submit(q, 2, ls, siteAddr);          // call 0: lists 0,1 split
        Submit(q, 1, &ls[2], siteAddr);      // call 1: list 2 split
        q->Signal(f, ++fv);
        while (f->GetCompletedValue() < fv) Sleep(0);
        fgstamp::OnFrame();
        (void)other;
    }
    // one more call to harvest the last entries
    al[0]->Reset(); l[0]->Reset(al[0], nullptr); l[0]->Close();
    ID3D12CommandList* l0 = l[0]; Submit(q, 1, &l0, siteAddr); q->Signal(f, ++fv); while (f->GetCompletedValue() < fv) Sleep(0);
    Submit(q, 1, &l0, siteAddr); q->Signal(f, ++fv); while (f->GetCompletedValue() < fv) Sleep(0);
    fgstamp::LogLine();
    printf("RESULT fgs3=%d T=%d L=%d removed=0x%08lX\n", g_fgs3, g_T, g_L, (unsigned long)dev->GetDeviceRemovedReason());
    return (g_T >= 3 && g_L >= 3 && dev->GetDeviceRemovedReason() == S_OK) ? 0 : 1;
}

namespace psotool {   // stub: PSO pointers 0x1000 + id are "known" sets
bool Tracking() { return true; }
uint32_t PsoSetId(const void* p) { uintptr_t v = (uintptr_t)p; return v >= 0x1000 && v < 0x1100 ? (uint32_t)(v - 0x1000) : 0; }
int DescribeSet(uint32_t id, char* b, size_t n) { return snprintf(b, n, "cs=fake%u", id); }
}
