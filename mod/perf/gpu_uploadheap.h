// gpu_uploadheap.h - Promote D3D12_HEAP_TYPE_UPLOAD heaps and committed upload buffers into CPU-visible
// local VRAM (D3D12_HEAP_TYPE_GPU_UPLOAD / CUSTOM WRITE_COMBINE + L1) on discrete ReBAR-capable GPUs.
//
// Why: KTGL allocates a ~700 MB UPLOAD ring (0x2F035C8 -> 0x2F02FEC -> ID3D12Device::CreateHeap with
// D3D12_HEAP_FLAG_ALLOW_ONLY_BUFFERS, suballocated via UploadHeapSuballoc 0x62D688 -> CreatePlacedResource
// with D3D12_RESOURCE_STATE_GENERIC_READ) plus UPLOAD meshlet scene / staging buffers (0x4E828, 0x2EF2C34,
// etc. -> CreateCommittedResource with usage=2 / GENERIC_READ). On discrete GPUs where the driver keeps
// stock D3D12_HEAP_TYPE_UPLOAD in system RAM (L0) despite ReBAR hardware support, GPU reads spill over PCIe
// (+4-8.5 ms). Promoting UPLOAD to D3D12_HEAP_TYPE_GPU_UPLOAD (5) or CUSTOM(WRITE_COMBINE, L1) places those
// write-only CPU->GPU buffers directly in local VRAM (L1) with 100% identical rendering.
//
// Safety:
//   - Default OFF ([Patches] GpuUploadHeap = 0).
//   - Skips Wine/Proton (vkd3d-proton manages host-visible VRAM itself), software/WARP adapters, and
//     UMA/APU adapters (ARCHITECTURE1.UMA == TRUE, where L0 == L1).
//   - Requires >= 5.5 GB local VRAM budget and keeps CurrentUsage + alloc < 85% of DXGI local budget,
//     bounded by [Tuning] GpuUploadHeap_MaxMB (default 1024 MB).
//   - Runs a live 64 KB probe (CreateHeap + CreatePlacedResource(GENERIC_READ) + Map/Unmap +
//     CreateCommittedResource(GENERIC_READ)) before enabling promotion; stays 100% passive on probe failure.
//   - Never touches D3D12_HEAP_TYPE_READBACK (usage=3) or D3D12_HEAP_TYPE_DEFAULT.
//   - Transparent fallback: any promoted CreateHeap / CreateCommittedResource failure immediately retries
//     with the original stock D3D12_HEAP_TYPE_UPLOAD descriptor.
#pragma once

#include <cstddef>
#include <cstdint>

struct ID3D12Device;

namespace gpu_uploadheap {

using LogFn = void (*)(const char* fmt, ...);

// Configure before BootInit / HookDevice.
// enable: [Patches] GpuUploadHeap (0 = off, 1 = on)
// maxMb:  [Tuning]  GpuUploadHeap_MaxMB (<= 0 uses default 1024 MB)
void Init(bool enable, int maxMb, LogFn log);

// Hook an ID3D12Device* vtable (slots 27 CreateCommittedResource & 28 CreateHeap).
// Safe to call multiple times or from multiple sites (idempotent per vtable).
void HookDevice(ID3D12Device* dev);

// Early boot initialization: hooks Nioh3.exe's D3D12CreateDevice IAT entry (dynamic PE import lookup with
// v2.02 Grva(0x38E2E18) fallback) before D3D12CreateDevice runs, so the returned ID3D12Device* is hooked
// before KTGL allocates its boot 700 MB UPLOAD ring. Also monitors GfxDevice+0x4268 as a fallback if the
// device was created before BootInit ran.
void BootInit(uint8_t* base, size_t imageSize);

// Logs cumulative promotion / fallback / skip statistics (e.g., from the 30 s stats thread).
void LogStats();

}  // namespace gpu_uploadheap
