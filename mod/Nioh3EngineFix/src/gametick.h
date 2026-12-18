// gametick.h - a per-frame callback on the game's own thread ([App]Game), installed on first use (Outfits tab, 2026-12-18).
// The mod menu runs on the Present thread, which is NOT the game thread on this game (crash 15:14:58: a look rebuild called
// from Present raced the game's own model-load tasks, AV at Nioh3+422B99 on a KIDSTaskScheduler worker). Game calls that
// change game objects go through here instead.
//
// Site: the per-frame call PerFrameUpdater -> FastTravelSeqTickCall (v2.02 56529C, 3.00.0x 539FBC; patches.json TT1,
// BossRematch's shared pump "PerFrameTickCall"). Found by pattern (unique in 3.00.02 and 3.00.01,
// tests/test_outfit_patterns.py); the call must lead to the callee found by its own pattern, or to another module's thunk
// outside the image (BossRematch / Tour chain here too). Installed chain-correct (shared/hookchain.h HcChainCall).
// The thunk saves rcx rdx r8-r11 rax xmm0-5, calls Dispatch, restores them and jumps to what the site called before.
#pragma once
#include <windows.h>
#include <cstdint>
#include <cstring>
#include <initializer_list>

#include "../../shared/hookchain.h"

namespace gametick {

inline constexpr const char* kSiteSig = "E8 ?? ?? ?? ?? 48 8B D3 E8 ?? ?? ?? ?? 48 8B 0D ?? ?? ?? ??";
inline constexpr const char* kCalleeSig =
    "48 83 EC 28 48 8B D1 48 8B 0D ?? ?? ?? ?? 48 85 C9 74 05 E8 08 00 00 00 48 83 C4 28 C3 CC CC CC 48 89 5C 24 10 48 89 74 24 18 55 57";

inline void (*volatile g_fn)() = nullptr;
inline volatile LONG g_state = 0;  // 0 not tried, 1 installed, -1 failed (not retried)
inline volatile LONG64 g_calls = 0;

inline void Dispatch() {
    InterlockedIncrement64(&g_calls);
    if (void (*f)() = g_fn) f();
}

// Thunk bytes (BossRematch hooks.cpp InstallPump layout). Entry rsp = 8 mod 16; 7 pushes + 80h keep the call aligned.
inline size_t BuildThunk(uint8_t* t, void (*fn)(), uint8_t** litOut) {
    uint8_t* w = t;
    auto put = [&](std::initializer_list<uint8_t> x) {
        for (uint8_t c : x) *w++ = c;
    };
    put({0x51, 0x52, 0x41, 0x50, 0x41, 0x51, 0x41, 0x52, 0x41, 0x53, 0x50});  // push rcx rdx r8 r9 r10 r11 rax
    put({0x48, 0x81, 0xEC, 0x80, 0x00, 0x00, 0x00});                          // sub rsp,80h
    for (uint8_t i = 0; i < 6; ++i) put({0xF3, 0x0F, 0x7F, (uint8_t)(0x44 | (i << 3)), 0x24, (uint8_t)(0x20 + 0x10 * i)});  // movdqu [rsp+20h+10h*i],xmm i
    put({0x48, 0xB8});                                                         // mov rax, fn
    const uint64_t f = (uint64_t)(uintptr_t)fn;
    memcpy(w, &f, 8);
    w += 8;
    put({0xFF, 0xD0});  // call rax
    for (uint8_t i = 0; i < 6; ++i) put({0xF3, 0x0F, 0x6F, (uint8_t)(0x44 | (i << 3)), 0x24, (uint8_t)(0x20 + 0x10 * i)});
    put({0x48, 0x81, 0xC4, 0x80, 0x00, 0x00, 0x00});
    put({0x58, 0x41, 0x5B, 0x41, 0x5A, 0x41, 0x59, 0x41, 0x58, 0x5A, 0x59});  // pop rax r11 r10 r9 r8 rdx rcx
    put({0xFF, 0x25, 0, 0, 0, 0});                                             // jmp [rip+0] -> previous target
    *litOut = w;
    w += 8;
    return (size_t)(w - t);
}

// find(sig, &first) = matches in the game's code (2 = 2+). fn runs once per game frame on the game thread.
inline bool Install(uint8_t* base, int (*find)(const char*, uint8_t**), void (*fn)(), void (*log)(const char*, ...)) {
    if (g_state) {
        if (g_state > 0) g_fn = fn;
        return g_state > 0;
    }
    g_state = -1;
    if (!base || !find || !fn) return false;
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(base + dos->e_lfanew);
    const uintptr_t lo = (uintptr_t)base, hi = lo + nt->OptionalHeader.SizeOfImage;
    uint8_t *site = nullptr, *callee = nullptr;
    const int ns = find(kSiteSig, &site), nc = find(kCalleeSig, &callee);
    if (ns != 1 || nc != 1 || !site || !callee || site[0] != 0xE8) {
        if (log) log("GAMETICK: not installed (call site %d hit(s), callee %d hit(s) - need 1 each)", ns, nc);
        return false;
    }
    int32_t rel = 0;
    memcpy(&rel, site + 1, 4);
    const uintptr_t cur = (uintptr_t)(site + 5 + rel);
    MEMORY_BASIC_INFORMATION mbi{};
    const bool foreignOk = (cur < lo || cur >= hi) && VirtualQuery((void*)cur, &mbi, sizeof mbi) &&
                           (mbi.Protect & (PAGE_EXECUTE | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE));
    if (cur != (uintptr_t)callee && !foreignOk) {
        if (log) log("GAMETICK: not installed (the per-frame call at +%llX leads somewhere unexpected)", (unsigned long long)((uintptr_t)site - lo));
        return false;
    }
    uint8_t* page = HcNearPage(site, 4096);
    if (!page) {
        if (log) log("GAMETICK: not installed (no executable page within 2 GB)");
        return false;
    }
    uint8_t* lit = nullptr;
    BuildThunk(page, &Dispatch, &lit);
    FlushInstructionCache(GetCurrentProcess(), page, 4096);
    g_fn = fn;
    uintptr_t prev = 0;
    const int r = HcChainCall(site, (uintptr_t)page, [](void* ctx, uintptr_t p) { memcpy(ctx, &p, 8); }, lit, &prev);
    if (r != HC_OK) {
        g_fn = nullptr;
        if (log) log("GAMETICK: not installed (site write failed: %d)", r);
        return false;
    }
    g_state = 1;
    if (log)
        log("GAMETICK: per-frame call +%llX now runs the mod's game-thread tick first, then %s", (unsigned long long)((uintptr_t)site - lo),
            prev >= lo && prev < hi ? "the original" : "another module's thunk (chained)");
    return true;
}

}  // namespace gametick
