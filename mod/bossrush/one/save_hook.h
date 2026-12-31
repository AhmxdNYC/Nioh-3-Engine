// save_hook.h - Boss Rush's hooks on the calls the game writes a save with: all of them or none. C++, needs only hookchain.h.
// Each call is known by its place (byte pattern), so it does not matter whether the Trips tool or the TestKit was there first: Boss Rush can be switched
// on in the middle of a session, long after a trip put their hooks in. First every place is checked and nothing is written; what is not exactly as
// expected (another call, a second way to the writer, a hook that leads nowhere) refuses, and then no boss match starts (rm_attempt.cpp g_holdOk).
// Test: tests/test_save_hook.py, with the real PrepareResumeHold.
#pragma once
#include <windows.h>
#include <cstdint>
#include <cstring>
#include "../../shared/hookchain.h"

namespace savehook {
struct Call {
    uint8_t* at;       // the game's `call`
    uintptr_t callee;  // the game's own function there
    uint8_t* stub;     // jumps to our function
    void** prev;       // what our function calls on: the game's function, or the hook that was there before
    const char* name;
    bool on;
};
// Where a save call may lead: to the game's own function, or out of the exe to the code of another mod
inline const char* LeadsWhy(uintptr_t to, uintptr_t callee, uintptr_t base, uintptr_t end) {
    if (to == callee) return nullptr;
    if (to >= base && to < end) return "it leads to another function of the game";
    MEMORY_BASIC_INFORMATION m;
    const DWORD exec = PAGE_EXECUTE | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY;
    if (!VirtualQuery((const void*)to, &m, sizeof m) || m.State != MEM_COMMIT || !(m.Protect & exec) || (m.Protect & PAGE_GUARD)) return "it leads to no code";
    return nullptr;
}
inline const char* CheckOne(const Call& c, uintptr_t base, uintptr_t end) {
    uint8_t b[5];
    const uintptr_t a = (uintptr_t)c.at;
    if (a < base || a + 5 > end || !c.callee) return "not found";
    if (!c.stub) return "no memory near the game code";
    memcpy(b, c.at, 5);
    if (b[0] != 0xE8) return "not a call";
    if (!HcRel32(c.at, (uintptr_t)c.stub, 0xE8, b)) return "no memory near the game code";
    memcpy(b, c.at, 5);
    return LeadsWhy(HcRel32Dest(c.at, b), c.callee, base, end);
}
// The first call or jump to `fn` in the game's code besides the one at `known`; 0 = there is no other way to it
inline uintptr_t FindOtherWay(uintptr_t base, uintptr_t fn, uintptr_t known) {
    const auto* nt = (const IMAGE_NT_HEADERS64*)(base + (uintptr_t)((const IMAGE_DOS_HEADER*)base)->e_lfanew);
    const IMAGE_SECTION_HEADER* s = IMAGE_FIRST_SECTION(nt);
    for (int k = 0; k < nt->FileHeader.NumberOfSections; ++k) {
        if (!(s[k].Characteristics & IMAGE_SCN_MEM_EXECUTE)) continue;
        const uint8_t *p = (const uint8_t*)(base + s[k].VirtualAddress), *hi = p + s[k].Misc.VirtualSize;
        for (; p + 5 <= hi; ++p)
            if ((*p & 0xFE) == 0xE8 && HcRel32Dest(p, p) == fn && (uintptr_t)p != known) return (uintptr_t)p;
    }
    return 0;
}
inline uintptr_t OtherWay(uintptr_t base, uintptr_t fn, uintptr_t known) {  // code that cannot be read counts as another way
    __try { return FindOtherWay(base, fn, known); } __except (EXCEPTION_EXECUTE_HANDLER) { return base; }
}
inline void Publish(void* prev, uintptr_t to) { *(void**)prev = (void*)to; }
// Takes our hooks out again, last one first. A call another mod has hooked since stays: its hook runs through ours, which passes everything on.
// The stubs and what they call on stay in memory: a save thread may be inside. = how many could not be taken out
inline int Remove(Call* c, int n) {
    int left = 0;
    for (int i = n - 1; i >= 0; --i) {
        uint8_t ours[5], was[5];
        if (!c[i].on) continue;
        if (HcRel32(c[i].at, (uintptr_t)c[i].stub, 0xE8, ours) && HcRel32(c[i].at, (uintptr_t)*c[i].prev, 0xE8, was) && HcSwap(c[i].at, ours, was, 5) == HC_OK) c[i].on = false;
        else ++left;
    }
    return left;
}
#ifndef SAVEHOOK_STEP
#define SAVEHOOK_STEP(i)  // the test changes the game between the check and a hook here
#endif
// nullptr = every call goes through our function. Else the reason, *bad = the call it is about, *left = hooks of ours that had to stay (they pass everything on)
inline const char* Install(Call* c, int n, uintptr_t base, uintptr_t end, int* bad, int* left) {
    *left = 0;
    for (int i = 0; i < n; ++i) {
        *bad = i;
        if (const char* why = CheckOne(c[i], base, end)) return why;
    }
    for (int i = 0; i < n; ++i) {
        *bad = i;
        SAVEHOOK_STEP(i);
        uintptr_t to = 0;
        const int r = HcChainCall(c[i].at, (uintptr_t)c[i].stub, &Publish, c[i].prev, &to);
        c[i].on = r == HC_OK;
        const char* why = r == HC_OK ? LeadsWhy(to, c[i].callee, base, end) : r == HC_FOREIGN ? "not a call" : "the hook could not be written";
        if (!why) continue;
        *left = Remove(c, i + 1);
        return why;
    }
    return nullptr;
}
}  // namespace savehook
