// hidpoll.h - HidPollOnChange ([Perf] HidPollOnChange, default 0; board #747, pc GO #184116). Same look, CPU only.
//
// The game's PlayStation pad backend thread (v2.02 fn AF2AC0, notes/hidpoll-747.md) rescans every HID interface
// every 500 ms: SetupDiGetClassDevsW(HID) -> clear the "present" byte of its 4 + 8 pad slots -> re-mark known paths ->
// CreateFileW(RW, overlapped) every unknown path (mice/keyboards fail and are retried every pass) -> Sony VID/PID
// check -> tear down slots not seen -> Sleep(500). Main PC field: ~1.5-2% of one core, ~80 HID opens/s (#184052).
//
// Fix: the pass stays exactly as the game wrote it (it is also the removal path); only its trigger changes. The one
// `call [Sleep]` after the pass goes to Wait(): CM_Register_Notification(GUID_DEVINTERFACE_HID) sets an event on any
// HID interface arrival/removal (callback = SetEvent only), and Wait() returns after the next 500 ms slice in which
//   - the event fired (plug / unplug, USB or Bluetooth; never sooner than 500 ms after the last pass), or
//   - the game's exit flag is 0 (thread shutting down, same latency as stock), or
//   - an open slot has its pending feature-report flag set (the pass's per-slot work), or
//   - the last pass saw a Sony path it could NOT open (Steam Input / DS4Windows holding it): stock 500 ms cadence
//     until it opens, so a pad freed later is picked up as fast as today, or
//   - 10 s passed since the last pass (safety rescan).
// CM_Register_Notification missing or failing (old Wine/Proton) -> plain Sleep(500) = stock.
//
// All sites are found by signature inside the module's executable sections, each must match exactly once, and the
// two `FF 15` calls must go through the KERNEL32 Sleep / CreateFileW import slots of the game's own import table.
// Any miss -> nothing is patched, one log line. Mode 2 = count-only (hooks in, stock Sleep(500) timing) for the OFF arm.
#pragma once
#include <cstddef>
#include <cstdint>

namespace hidpoll {

struct StartInfo {
    void (*log)(const char* fmt, ...) = nullptr;
    const wchar_t* iniPath = nullptr;  // [Perf] HidPollOnChange: 0 off (default), 1 on, 2 count-only
    uintptr_t base = 0;                // game image base
};

void Start(const StartInfo& info);
// DLL_PROCESS_DETACH. processExit = lpReserved != nullptr (other threads are gone; the OS frees the registration).
// FreeLibrary: disarm only; a live CM registration is leaked (never-freed SetEvent stub callback, event kept open).
void Stop(bool processExit);

// ---- offline harness surface (tests/hidpoll_harness.cpp) ----
struct Sites {
    uint8_t* sleepCall = nullptr;         // FF 15 [Sleep] after `mov ecx,1F4h`
    uint8_t* cfCall = nullptr;            // FF 15 [CreateFileW] on the unknown-path open
    uint8_t* setupDiCall = nullptr;       // FF 15 [SetupDiGetClassDevsW] (flags 12h)
    volatile uint8_t* exitFlag = nullptr; // loop runs while != 0
    uint8_t* slots = nullptr;             // 8-slot table (open pads)
    uint8_t* slotsEnd = nullptr;
    uint32_t stride = 0, pendingOff = 0;  // 0x2018 / 0x2014 in v2.02
    void* const* sleepIat = nullptr;
    void* const* cfIat = nullptr;
};
// nullptr = ok, else the reason. Image must be mapped with section RVAs (a dump with file offset == RVA works).
const char* Resolve(uintptr_t base, Sites& out);
bool IsSonyHidPath(const wchar_t* path);
// Arm on already-resolved sites (harness: fake exit flag / slots / sleep). register_ = false skips CM.
bool ArmForTest(const Sites& s, int mode, void (*log)(const char*, ...), bool registerCm);
void SignalForTest();  // what the CM callback does
bool FireCmStubForTest();  // call the real (never-freed) CM callback stub once; true = it returned ERROR_SUCCESS
void __stdcall Wait(uint32_t ms);
void* __stdcall OpenHook(const wchar_t* path, uint32_t access, uint32_t share, void* sa, uint32_t disp, uint32_t flags,
                         void* tmpl);
struct Counters {
    uint64_t waits, wakeDevice, wakeExit, wakePending, wakeSonyFail, wakeSafety, plainSleeps, opens, openFails, sonyFails;
    uint64_t wakeFloor;  // device wakes that waited out the rest of 500 ms since the last pass
};
Counters Get();
bool CmActiveForTest();  // a real CM registration is live
void SetSafetyMsForTest(uint32_t ms);

}  // namespace hidpoll
