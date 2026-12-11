// devresetguard.h - DeviceResetGuard ([General] DeviceResetGuard = 1 by default; GitHub #215 / #216).
//
// Changing VSync or Frame Generation in the game's options makes DisplaySettingsWatcher 1350210 arm a display reset
// (watcher+138h = 1, countdown watcher+13Ch = 5 ticks, 1350A8B). When the countdown runs out it calls
// DisplayResetRebuildSwapchain 226D140 (1350CA4), which tears the swapchain and the KTGL command stream down
// (2EEC4C8 / 2EEDEF8 zero GfxDevice+3C30..3C50) and rebuilds them in RecreateSwapchainDevice 2EEA690. 226D140 returns
// that result in al, but the watcher ignores it and clears the pending flag (1350CB0 `mov byte [rdi+138h],0`). When
// the recreate fails (2EEAD8C), the device stays torn down and the next frame uses it: RenderFrameBegin 4A529C reads
// the null swapchain GfxDevice+4278h (4A5335, #216) or writes through the null stream pointer GfxDevice+3C40h
// (2526D1 via WaitSubmitThread 7D9B6C, #215). The same frame has more stream writers (3D2650 / 5F17C before the
// render, 32FE938 at 4A53D0 after a size change, renderer slot +100h at 1A746EE), so the guard sits in the frame loop
// 1A74130 above all of them.
//
// The guard makes the game handle its own failure, with the game's own paths:
//  1. 1350CB0: the pending-flag clear becomes a call. A failed reset re-arms the watcher's own retry (pending flag 1,
//     countdown kRetryFrames, and the "full reset" byte watcher+139h the watcher saved at [rsp+39h]), so the game
//     runs the same teardown + recreate again a moment later. Teardown is idempotent (release + null; 1896AC8 skips
//     its stream flush once its byte D20h is clear) and 2EEA690 creates a swapchain when GfxDevice+4278h is null
//     (2EEAC75). The watcher is a sibling app slot of the frame (12399D0 vs 27049CC), so it keeps ticking.
//  2. 1A749CB `call 3D1F20` (render + present of one frame): while GfxDevice+4278h or +3C30h is null the call is not
//     made and the loop sees al = 0, the result the frame itself returns when it could not render (RenderFrameBegin
//     4A56C1 -> 112E22 skips frame end + Present). 3D1F20's own engine+1F0 bit set / clear pair is skipped as a whole.
//  3. 1A746EE `call [rax+100h]` (renderer pre-frame stream work after a frame that was not rendered): not made while
//     the device is torn down; its result is not used (1A746F4 `xor edx,edx`).
// Device = [[engine+F8h]+70h] (engine = r13 in 1A74130; renderer = [engine+F8h], RenderFrameBegin's rbx).
// A successful reset leaves everything stock: the guard only acts on al == 0 and on a null swapchain / stream.
// After kGiveUpSec of failed retries the guard puts the frame sites back (the game then fails as stock, so the crash
// report still reaches us) and logs it.
#pragma once
#include <cstdint>

namespace devresetguard {

struct StartInfo {
    void (*log)(const char* fmt, ...) = nullptr;
    const wchar_t* iniPath = nullptr;  // [General] DeviceResetGuard (default 1)
    uintptr_t base = 0;
    bool knownBuild = false;
};

constexpr uint32_t kRsClear = 0x1350CB0;  // v2.02 watcher `mov byte [rdi+138h],0` after `call 226D140` (7 bytes)
constexpr uint32_t kRsArm = 0x1350A8B;    // v2.02 watcher arm `mov dword [rdi+13Ch],5; mov byte [rdi+138h],1`
constexpr uint32_t kFrameCall = 0x1A749CB;  // v2.02 frame loop `call 3D1F20` (5 bytes)
constexpr uint32_t kPreCall = 0x1A746EE;    // v2.02 frame loop `call qword [rax+100h]` (6 bytes)

constexpr int32_t kRetryFrames = 30;  // watcher ticks between retries (the game's own first wait is 5)
constexpr uint32_t kGiveUpSec = 30;   // stop retrying after this long without a successful reset

void Start(const StartInfo& info);
bool Installed();
bool GaveUp();

// Counters (also used by the harness).
uint64_t ResetFails();      // failed resets seen
uint64_t ResetRecovered();  // successful resets that followed a failed one
uint64_t FramesSkipped();   // frames not rendered because the device was torn down
uint64_t PreSkipped();      // renderer pre-frame calls skipped because the device was torn down

// Tests only: install on a fake image (sites at base + the k* RVAs; the frame call's target replaced by frameFn).
using FrameFn = uint8_t(__fastcall*)(void* engine, uint64_t a2, uint64_t a3, uint64_t a4);
bool InstallForTest(uintptr_t base, void (*log)(const char*, ...), FrameFn frameFn);
void SetClockForTest(uint32_t (*nowMs)());

}  // namespace devresetguard

// Called by the asm thunk at kRsClear (devresetguard.asm) with the watcher, the reset result and its saved byte 139h.
extern "C" void DrgResetResult(uint8_t* watcher, uint32_t ok, uint32_t force);
// The frame call's new target (kFrameCall): same arguments and result as 3D1F20.
extern "C" uint8_t DrgFrame(void* engine, uint64_t a2, uint64_t a3, uint64_t a4);
