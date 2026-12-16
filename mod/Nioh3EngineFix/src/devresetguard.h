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
//  4. GH #224 (v1.9.1 crash, Nioh3+2526D1 27 ms after the guard logged the failed reset): the watcher is NOT a
//     sibling of the frame. It is a frame listener ticked from INSIDE the frame call: 3D1F20 -> 3D2073 renderer +E0h ->
//     3254E38 listener walk (3254E77 `call [rax+30h]`) -> App slot 12399D0 -> 1239A08 `call 1350210`, before
//     3D2115 -> 112DD8 -> renderer +110h -> RenderFrameBegin 4A529C. So site 2 had already passed when the reset
//     failed, and the same frame went on to RenderFrameBegin on the torn device. Two more sites in RenderFrameBegin,
//     after the watcher: 4A532E (swapchain load, null -> 4A5359, the game's path for no global device) and 4A5461
//     (device load + test: no stream / stream cursor / after a failed reset no swapchain -> 4A5468 takes the game's
//     own "no device" exit 4A56C4, al = 0). And because site 2 holds the whole 3D1F20, it also held the watcher, so
//     the armed retry could never run: DrgFrame now ticks the watcher itself while held after a failed reset
//     (1350210(App, engine, 0), as the listener call; App = the watcher object the reset thunk saw).
//  5. GH #227 (v1.9.4 crash, Nioh3+3D2D09 divide by zero 22 ms after the guard logged the failed reset): after the
//     frame call returns, the loop flushes the renderer's two submit queues when engine+3B8h is set: 1A74A0B
//     `call [r8+88h]` / 1A74A24 `call [rax+88h]` (edx = 0) -> 3D2198 -> 3D21D4 (queue +1EF2E8 / +1EF2C0) -> 3D2650 ->
//     3D2B90 -> 3D2C64 -> 3D2CE8, a resource-handle lookup in the device's hash table (GfxDevice+3C18h bucket count,
//     +3C20h buckets) that divides by the bucket count; the teardown leaves it 0. While the device is torn down the
//     flush call is not made (result unused: 1A74A12 jmp / 1A74A2A reload). Nothing is marked submitted, so the
//     queue waits in 3D1B00 (spin while +24h is set) pass at once; the next flush after recovery runs as stock.
//  6. GH #256 / #257 (v1.9.20 crash at Nioh3+2F13EA5, v1.9.21 crash at Nioh3+2EE8479 read 0x40000000 on retry 1 after
//     turning Frame Generation on):
//     (a) Root cause of both crashes: DisplaySettingsWatcher 1350210 takes (App*, renderer*, bool) where [renderer+70h]
//         is GfxDevice* (1350389 `mov rcx,[r15+70h]`, 1350C96 `mov r8,r15; call 226D140`, 226D170 `mov rsi,[r8+70h]`).
//         GH #224's DrgFrame had passed `engine` instead of `renderer` (`*(engine+F8h)`), so retry 1 read [engine+70h]
//         (a static global in .data, Nioh3+475A738, where +5B0h==0 caused #256 and +6A10h==0x40000000 caused #257)
//         instead of the real DX12 device! drgRs now captures r15 (the exact renderer pointer 1350210 received) and
//         DrgFrame passes that renderer (falling back to [engine+F8h], never `engine`).
//     (b) Teardown ring-flush guard (2F00A82): on a real torn-down GfxDevice*, teardown 1 (2F00BC4 -> 2F00F3A / 2F14364)
//         zeroed [dev+590h], [dev+5B0h+10h] (ring entries) and [dev+598h] (waiter) while leaving ring head/tail = 0.
//         Guarding 2F00A82 skips 2F14328 cleanly when [rcx+5B0h] or [rcx+588h] is null so retry 1 finishes teardown
//         and recreates the swapchain cleanly.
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
constexpr uint32_t kRfbSwap = 0x4A532E;     // v2.02 RenderFrameBegin `mov rcx,[rcx+4278h]` (7 bytes, GH #224)
constexpr uint32_t kRfbDev = 0x4A5461;      // v2.02 RenderFrameBegin `mov rbp,[rbx+70h]; test rbp,rbp` (7 bytes, GH #224)
constexpr uint32_t kPostA = 0x1A74A0B;     // v2.02 frame loop `call qword [r8+88h]` (7 bytes, GH #227)
constexpr uint32_t kPostB = 0x1A74A24;     // v2.02 frame loop `call qword [rax+88h]` (6 bytes, GH #227)
constexpr uint32_t kFlush = 0x2F00A82;     // v2.02 teardown flush `lea rdx,[rcx+588h]` after `[rcx+580h]==0` (7 bytes, GH #256)
constexpr uint32_t kWatcher = 0x1350210;    // v2.02 DisplaySettingsWatcher(App, renderer, bool) (GH #224 / #257)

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
uint64_t FrameBeginSkipped();  // RenderFrameBegin calls sent to the game's no-device path (torn device, GH #224)
uint64_t HeldWatcherTicks();   // watcher ticks made by held frames after a failed reset (GH #224)
uint64_t PostSkipped();        // post-frame submit-queue flushes skipped because the device was torn down (GH #227)
uint64_t FlushSkipped();       // double-teardown ring flushes skipped on a retry (GH #256, Nioh3+2F13EA5)

// Tests only: install on a fake image (sites at base + the k* RVAs; the frame call's target replaced by frameFn).
using FrameFn = uint8_t(__fastcall*)(void* engine, uint64_t a2, uint64_t a3, uint64_t a4);
using WatcherFn = void(__fastcall*)(void* app, void* renderer, uint64_t flag);
bool InstallForTest(uintptr_t base, void (*log)(const char*, ...), FrameFn frameFn, WatcherFn watcherFn);
void SetClockForTest(uint32_t (*nowMs)());

}  // namespace devresetguard

// Called by the asm thunk at kRsClear (devresetguard.asm) with the watcher, reset result, saved byte 139h, and r15 (renderer).
extern "C" void DrgResetResult(uint8_t* watcher, uint32_t ok, uint32_t force, void* renderer);
// The frame call's new target (kFrameCall): same arguments and result as 3D1F20.
extern "C" uint8_t DrgFrame(void* engine, uint64_t a2, uint64_t a3, uint64_t a4);
