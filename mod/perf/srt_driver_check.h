#pragma once
// srt_driver_check.h - may SRT (cbvupload.cpp) compare texture tables by the bytes of their descriptors? D3D12 does not promise what a
// descriptor's memory holds, so the graphics driver of this PC is asked once, with a few descriptors of our own: every different view
// must have different bytes, and a copy the bytes of what was copied. Any maker, any driver, Proton too. A driver that keeps something
// else there, or memory that is slow to read, switches SRT off. tests/srt_driver_test.cpp.
#include <windows.h>
#include <d3d12.h>
#include <intrin.h>

#include <cstdint>
#include <cstring>

namespace srtcheck {
using BytesFn = const uint8_t* (*)(uint64_t cpuHandle, uint32_t inc);  // the bytes of a heap's first descriptor, null = not known

inline bool ReadPages(const uint8_t* p, size_t n, uint64_t* sum) {
    __try {
        uint64_t s = 0;
        for (size_t i = 0; i + 8 <= n; i += 8) s += *reinterpret_cast<const volatile uint64_t*>(p + i);
        *sum = s;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
// Ordinary memory reads 4 KB the second time in well under 2000 cycles; memory the processor may not cache needs over 50000.
inline bool FastToRead(const uint8_t* p, size_t n = 4096) {
    uint64_t best = ~0ull, sum = 0;
    for (int i = 0; i < 6; ++i) {
        const uint64_t t = __rdtsc();
        if (!ReadPages(p, n, &sum)) return false;
        _mm_lfence();
        const uint64_t d = __rdtsc() - t;
        best = d < best ? d : best;
    }
    return best < 20000;
}

// null = yes, else why not
inline const char* Ask(ID3D12Device* dev, BytesFn bytes) {
    constexpr UINT kViews = 6, kHeap = 256;
    const UINT inc = dev->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
    D3D12_DESCRIPTOR_HEAP_DESC hd{};
    hd.Type = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;
    hd.NumDescriptors = kHeap;
    ID3D12DescriptorHeap* heap = nullptr;
    ID3D12Resource* buf[2] = {};
    const char* why = "no test objects";
    D3D12_HEAP_PROPERTIES hp{};
    hp.Type = D3D12_HEAP_TYPE_DEFAULT;
    D3D12_RESOURCE_DESC rd{};
    rd.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
    rd.Width = 65536;
    rd.Height = rd.DepthOrArraySize = rd.MipLevels = 1;
    rd.SampleDesc.Count = 1;
    rd.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    bool ok = inc >= 8 && inc <= 256 && SUCCEEDED(dev->CreateDescriptorHeap(&hd, IID_PPV_ARGS(&heap)));
    for (auto& b : buf)
        ok = ok && SUCCEEDED(dev->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &rd, D3D12_RESOURCE_STATE_COMMON, nullptr, IID_PPV_ARGS(&b)));
    if (ok) {
        const D3D12_CPU_DESCRIPTOR_HANDLE h0 = heap->GetCPUDescriptorHandleForHeapStart();
        auto at = [&](UINT i) { return D3D12_CPU_DESCRIPTOR_HANDLE{h0.ptr + (SIZE_T)i * inc}; };
        auto view = [&](UINT slot, ID3D12Resource* r, UINT64 first, UINT n, DXGI_FORMAT f) {
            D3D12_SHADER_RESOURCE_VIEW_DESC d{};
            d.Format = f;
            d.ViewDimension = D3D12_SRV_DIMENSION_BUFFER;
            d.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
            d.Buffer.FirstElement = first;
            d.Buffer.NumElements = n;
            dev->CreateShaderResourceView(r, &d, at(slot));
        };
        auto make = [&](UINT v, UINT slot) {
            switch (v) {
            case 0: return view(slot, buf[0], 0, 64, DXGI_FORMAT_R32_FLOAT);
            case 1: return view(slot, buf[1], 0, 64, DXGI_FORMAT_R32_FLOAT);   // only another resource
            case 2: return view(slot, buf[0], 64, 64, DXGI_FORMAT_R32_FLOAT);  // only another place in it
            case 3: return view(slot, buf[0], 0, 65, DXGI_FORMAT_R32_FLOAT);
            case 4: return view(slot, buf[0], 0, 64, DXGI_FORMAT_R32_UINT);
            default: return view(slot, buf[1], 64, 64, DXGI_FORMAT_R32_UINT);
            }
        };
        for (UINT v = 0; v < kViews; ++v) make(v, v);
        const uint8_t* p = bytes((uint64_t)h0.ptr, inc);
        uint64_t sum = 0;
        if (!p) why = "the place of a descriptor's bytes is not known";
        else if (!ReadPages(p, (size_t)inc * kHeap, &sum)) why = "a descriptor cannot be read";
        else if (!FastToRead(p, (size_t)inc * kHeap < 4096 ? (size_t)inc * kHeap : 4096)) why = "descriptors are slow to read";
        else {
            why = nullptr;
            auto same = [&](UINT a, UINT b) { return memcmp(p + (size_t)a * inc, p + (size_t)b * inc, inc) == 0; };
            for (UINT a = 0; a < kViews; ++a)
                for (UINT b = 0; b < a; ++b)
                    if (same(a, b)) why = "different views have the same bytes";
            for (UINT v = 0; !why && v < kViews; ++v) {  // one place, one view after the other: copied, then made there
                dev->CopyDescriptorsSimple(1, at(kViews), at(v), D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
                if (!same(kViews, v)) why = "a copy has other bytes";
                make((v + 1) % kViews, kViews);
                if (!why && same(kViews, v)) why = "a new view in the same place keeps the bytes";
            }
        }
    }
    for (auto* b : buf)
        if (b) b->Release();
    if (heap) heap->Release();
    return why;
}
}  // namespace srtcheck
