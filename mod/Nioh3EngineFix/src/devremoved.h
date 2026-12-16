// devremoved.h - GPU removal reason for crash records (#96825; port of the 1.7.61 devlost.cpp idea, reason line only).
// The game's "Fatal error! DXGI_ERROR_DEVICE_REMOVED" box (0xE0000001) says only that ITS check saw 0x887A0005; the real
// cause is what GetDeviceRemovedReason returns (TDR vs access error). The overlay already holds the game's device, so no
// new hook: it hands the pointer over, and the crash report asks it once, at fatal time, off every hot path.
// DRED (#192866, GH #237 device lost with no breadcrumbs): [Debug] Dred = 1 (default) turns on page-fault data only (cheap: the
// runtime keeps a list of live/recently freed allocations), 2 = + auto-breadcrumbs (GPU time on every command list: which GPU
// work did not finish), 0 = off. Set before the device exists; native Windows only (skipped under Wine/Proton).
#pragma once
#include <cstddef>

struct ID3D12Device;

namespace devremoved {

// osd.cpp: the device of the presenting queue (borrowed; Forget before the overlay releases it).
void NoteDevice(ID3D12Device* dev);
void Forget(ID3D12Device* dev);

constexpr int kDredDefault = 1;  // the [Debug] Dred value when the key is missing (= the shipped ini value)

// [Debug] Dred = 1 / 2: enable DRED settings (call before the game creates its device; native Windows only).
void Start(const wchar_t* iniPath, bool wine);
int Mode();                      // DRED mode actually set by Start (0 = off / Wine / no debug interface)
const char* ModeName(int mode);  // "off" / "page-fault data" / "page-fault data + auto-breadcrumbs"
const char* OpName(int op);      // D3D12_AUTO_BREADCRUMB_OP name, "?" when unknown. Pure.

// Name of a removal HRESULT ("DXGI_ERROR_DEVICE_REMOVED"), "?" when unknown. Pure.
const char* ReasonName(long hr);

// Crash path. Writes "GetDeviceRemovedReason = 887A0005 DXGI_ERROR_DEVICE_REMOVED" (or why there is none) into out.
// SEH-guarded, no allocation, no locks. With Dred on, appends the page-fault VA (+ the allocations at it) and, with Dred = 2, the
// unfinished command lists (name, queue, ops done, next op) and their count. Give it ~2 KB.
void Describe(char* out, size_t cap);

// Same, for an explicit device (offline test with a fake device).
void DescribeDevice(void* dev /* ID3D12Device* */, char* out, size_t cap);

}  // namespace devremoved
