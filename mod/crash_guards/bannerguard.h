// bannerguard.h - BannerGuard ([General] BannerGuard = 1 by default; GitHub #213).
//
// The area-name banner ("<area name>  Lv. N", HUD widget vtable 0x401A840) shows a queued area in its update
// 0x3A238C: state 0 pops the queue into widget+0x410..0x42F, starts the intro animation (303714, 351784), then
// re-reads +0x410 and calls the text builder A1D280 at 3A291E. A1D280 looks the area id up in the area table
// ([DataDb+0x278], lookup 3A1CD0) and reads the record's level field (3A010C) WITHOUT a null check. Every other
// caller of 3A1CD0 in the game checks for "not found" (test rax, rax); this is the only one that does not.
//
// The widget's Close (vtable slot 0x38 = 1CEEEF4, reached from the "close HUD widgets" path on menu / pause
// transitions) resets the key to its default {0, 1, 0, 0} but leaves the state alone. #213: Shift+Tab (Steam
// overlay) paused the game (stop flags 588 + 58D) as a banner was starting; the key at the call was the default
// (id 0), the lookup returned null and the game read [0+0x90] (Nioh3.exe+0x3a0130).
//
// The guard retargets that one call: when the key's id is 0 or is not in the area table, the text build is
// skipped (the banner plays with its previous text and resets in its own state 3); otherwise A1D280 runs as
// stock. That is what the producer 3A2170 already does for an area it cannot find (it shows no banner).
#pragma once
#include <cstdint>

namespace bannerguard {

struct StartInfo {
    void (*log)(const char* fmt, ...) = nullptr;
    const wchar_t* iniPath = nullptr;  // [General] BannerGuard (default 1)
    uintptr_t base = 0;
    bool knownBuild = false;
};

constexpr uint32_t kCall = 0x3A291E;  // v2.02 `call A1D280` in the banner update (rvas.json)

void Start(const StartInfo& info);
bool Installed();

// Tests only: what Start decoded from the callee (RVAs relative to info.base), and the guard entry itself.
uint32_t DataDbPtrRva();
uint32_t LookupRva();
uint32_t TextBuildRva();
uint64_t Skipped();
using BuildFn = void(__fastcall*)(void* widget, const uint32_t* key);
using LookupFn = void*(__fastcall*)(void* table, uint32_t id);
void SetTargetsForTest(BuildFn build, LookupFn lookup, void** dataDbPtr);
void __fastcall Guard(void* widget, const uint32_t* key);

}  // namespace bannerguard
