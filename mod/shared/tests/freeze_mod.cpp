// freeze_mod.cpp - one "mod" for freeze_guard_test.cpp: a DLL with its own copy of codepatch.h. The test loads two copies of it.
#include <windows.h>
#include <tlhelp32.h>
#include <new>
#include "../codepatch.h"
#include "../hookchain.h"

#define EXPORT extern "C" __declspec(dllexport)

EXPORT int ModWrite(uint8_t* at, const uint8_t* bytes, size_t n) { return codepatch::FrozenWriteBytes(at, bytes, n); }
EXPORT int ModWrite2(uint8_t* a, uint8_t* b, const uint8_t* bytes) {
    struct W { uint8_t* at; uint8_t bytes[5]; unsigned len; } w[2] = {{a, {}, 5}, {b, {}, 5}};
    for (W& x : w) memcpy(x.bytes, bytes, 5);
    return codepatch::FrozenWrite<2>(w, 2);
}
// The writers that stop no thread. how: 0 PatchAtomic, 1 PatchSpin, 2 WritePtr, 3 hookchain.h HcSwap, 4 a C mod's N3Page. n = 5 (2: 8) bytes at `at`.
EXPORT int ModPatch(int how, uint8_t* at, const uint8_t* now, const uint8_t* bytes) {
    if (how == 0) return codepatch::PatchAtomic(at, bytes, 5);
    if (how == 1) return codepatch::PatchSpin(at, bytes, 5);
    if (how == 2) return codepatch::WritePtr((void**)at, *(void* const*)bytes);
    if (how == 3) return HcSwap(at, now, bytes, 5) == HC_OK;
    N3Page pg;
    if (!N3PageOpen(&pg, at, 5, PAGE_EXECUTE_READWRITE)) return 0;
    memcpy(at, bytes, 5);
    N3PageClose(&pg);
    return 1;
}
// a write that faults while every other thread is stopped
EXPORT int ModFault(uint8_t* unmapped) {
    return codepatch::FrozenRun([](uintptr_t) { return false; }, [&] { *(volatile uint8_t*)unmapped = 1; });
}
// takes the guard and ends the calling thread without giving it back
EXPORT void ModDieHolding() {
    alignas(codepatch::FreezeGuard) static char mem[sizeof(codepatch::FreezeGuard)];
    new (mem) codepatch::FreezeGuard;
    ExitThread(7);
}
EXPORT int ModTryGuard(DWORD ms) { return static_cast<bool>(codepatch::FreezeGuard(ms)); }
