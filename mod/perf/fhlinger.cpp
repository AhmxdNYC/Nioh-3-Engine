// fhlinger.cpp - FileLinger ([Patches] FileLinger = 0 by default). Contract, game objects and hooks: fhlinger.h.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "../Nioh3EngineFix/src/patch_defaults.h"
#include <intrin.h>

#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstring>

#include "fhlinger.h"
#include "fhlinger_calc.h"
#include "../shared/gamerva.h"
#include "../shared/codepatch.h"
#include "../shared/pattern_skip.h"  // #163749: report line when a byte check turns a feature off

namespace fhlinger {
namespace {

// ---- v2.02 (RVAs; bytes from the decrypted image, notes/streaming-guard-117226.md) ----
constexpr uint32_t kVtable = 0x38F4E38;    // archive file entry vtable
constexpr uint32_t kAcquire = 0x491B30;    // vt+10h
constexpr uint32_t kRelease = 0x493050;    // vt+28h
constexpr uint32_t kClose = 0x751784;      // close-on-last (handle, in-flight wait, open--)
constexpr uint32_t kSite = 0x4930B5;       // in Release: mov rcx,rdi ; [E8 -> kClose] ; jmp 493083
constexpr uint32_t kBlock = 0x4930B0;      // 16-byte aligned block holding the site (one cmpxchg16b)
const uint8_t kBlockBytes[16] = {0x48, 0x8B, 0xCF, 0xE8, 0x88, 0x53, 0x7D, 0x00, 0xEB, 0xDA, 0xCC, 0xCC, 0x48, 0x89, 0x5C, 0x24};
const uint8_t kCloseBytes[16] = {0x48, 0x89, 0x5C, 0x24, 0x18, 0x48, 0x89, 0x74, 0x24, 0x20, 0x57, 0x48, 0x83, 0xEC, 0x20, 0x48};
const uint8_t kAcqBytes[16] = {0x48, 0x8B, 0xC4, 0x48, 0x89, 0x58, 0x08, 0x48, 0x89, 0x68, 0x10, 0x48, 0x89, 0x70, 0x18, 0x48};
const uint8_t kRelBytes[16] = {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x74, 0x24, 0x10, 0x57, 0x48, 0x83, 0xEC, 0x20, 0x48};
constexpr uint32_t kOffOwner = 0x08, kOffHandle = 0x10, kOffRefs = 0x28, kOffUsers = 0x2C, kOffSpin = 0x34;
constexpr uint32_t kOffCap = 0x84, kOffOpen = 0x88;
// #299: vt+08h RefRelease (v2.02 493024; 3.00.01 / 3.00.02 +899A0): refs-- (+28h); at 0 -> call Unregister(owner = [e+8], e).
// Reached only through the vtable; Unregister has this one caller. Neither it nor the destructor closes the handle.
constexpr uint32_t kRefRel = 0x493024;
const uint8_t kRefRelBytes[41] = {0x40, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x83, 0xCB, 0xFF, 0xF0, 0x0F, 0xC1, 0x59, 0x28,
                                  0x83, 0xEB, 0x01, 0x74, 0x08, 0x8B, 0xC3, 0x48, 0x83, 0xC4, 0x20, 0x5B, 0xC3, 0x48,
                                  0x8B, 0xD1, 0x48, 0x8B, 0x49, 0x08, 0xE8, 0x00, 0x00, 0x00, 0x00, 0xEB, 0xEA};
constexpr int kRefRelCall = 34;  // E8 rel32 at +22h (rel32 masked; its target is the Unregister this build calls)

using CloseFn = void(__fastcall*)(uintptr_t entry);
using AcquireFn = uint64_t(__fastcall*)(uintptr_t entry, uint64_t mode);  // al = acquired; rest passed through
using UnregFn = void(__fastcall*)(uintptr_t owner, uintptr_t entry);

void (*g_log)(const char*, ...) = nullptr;
uintptr_t g_vt = 0;
CloseFn g_close = nullptr;
AcquireFn g_acquire = nullptr;
uintptr_t g_refRel = 0;
UnregFn g_unreg = nullptr;

constexpr int kRing = 64;
SRWLOCK g_lock = SRWLOCK_INIT;

inline int I32(uintptr_t a) { return *reinterpret_cast<volatile int*>(a); }
inline uintptr_t Ptr(uintptr_t a) { return *reinterpret_cast<volatile uintptr_t*>(a); }

// The game, for fhlinger_calc.h.
struct GameEnv {
    bool IsEntry(uintptr_t e) { return e && Ptr(e) == g_vt; }
    uintptr_t Owner(uintptr_t e) { return Ptr(e + kOffOwner); }
    uintptr_t Handle(uintptr_t e) { return Ptr(e + kOffHandle); }
    int Users(uintptr_t e) { return I32(e + kOffUsers); }
    int Open(uintptr_t owner) { return I32(owner + kOffOpen); }
    int Cap(uintptr_t owner) { return I32(owner + kOffCap); }
    bool TryLock(uintptr_t e) { return InterlockedCompareExchange(reinterpret_cast<volatile LONG*>(e + kOffSpin), 1, 0) == 0; }
    void Lock(uintptr_t e) {  // the game's own spin (cmpxchg 0 -> 1), with a yield after a while
        for (unsigned n = 0; !TryLock(e); ++n) {
            if (n < 64) _mm_pause();
            else SwitchToThread();
        }
    }
    void Unlock(uintptr_t e) { InterlockedCompareExchange(reinterpret_cast<volatile LONG*>(e + kOffSpin), 0, 1); }
    void Close(uintptr_t e) { g_close(e); }
    void LockRing() { AcquireSRWLockExclusive(&g_lock); }
    void UnlockRing() { ReleaseSRWLockExclusive(&g_lock); }
};
GameEnv g_env;
fhlcalc::Linger<GameEnv, kRing> g_core;

// Replaces the call to kClose inside Release: the entry's spinlock is held and its users count just reached 0.
void __fastcall OnLastRelease(uintptr_t e) { g_core.OnLastRelease(e); }

uint64_t __fastcall AcquireWrap(uintptr_t e, uint64_t mode) {
    g_core.BeforeAcquire(e);
    return g_acquire(e, mode);
}

// vt+08h, same steps as the game's RefRelease (lock xadd -1; at 0 Unregister(owner, e); returns the new count), plus
// OnRefZero first: a lingering handle is closed (slot back) before the entry is unregistered and later destroyed / rebuilt.
uint32_t __fastcall RefReleaseWrap(uintptr_t e) {
    const LONG n = InterlockedDecrement(reinterpret_cast<volatile LONG*>(e + kOffRefs));
    if (n == 0) {
        g_core.OnRefZero(e);
        g_unreg(Ptr(e + kOffOwner), e);
    }
    return (uint32_t)n;
}

DWORD WINAPI Reporter(LPVOID) {
    char last[400] = {};
    for (unsigned tick = 1;; ++tick) {
        Sleep(30000);
        const fhlcalc::Stats& s = g_core.st;
        char line[400];
        snprintf(line, sizeof line,
                 "kept %llu, reused open %llu, evicted %llu (busy %llu, in use %llu, valve %llu), closed at once %llu (ring full "
                 "%llu), closed at refcount 0 %llu (not in ring %llu), valve trips %llu, lost %llu, lingering now %d | open %d/%d, "
                 "peak %d",
                 (unsigned long long)s.kept.load(), (unsigned long long)s.reused.load(), (unsigned long long)s.evicted.load(),
                 (unsigned long long)s.busy.load(), (unsigned long long)s.inUse.load(), (unsigned long long)s.valveClosed.load(),
                 (unsigned long long)s.closedNow.load(), (unsigned long long)s.closedFull.load(),
                 (unsigned long long)s.refZero.load(), (unsigned long long)s.refZeroUnlisted.load(),
                 (unsigned long long)s.valveTrips.load(), (unsigned long long)s.lost.load(), g_core.Count(), s.openNow.load(),
                 s.capNow.load(), s.peak.load());
        // unchanged lines are skipped (the report keeps the first and newest FileLinger lines); one every 5 min regardless
        if (strcmp(line, last) == 0 && tick % 10 != 0) continue;
        memcpy(last, line, sizeof last);
        g_log("FileLinger: %s", line);
    }
}
// AllocIn / AllocNear: mod/shared/codepatch.h (rewrite M6 F1).

// #anybuild: kBlockBytes with the call's rel32 (bytes 4..7) masked; the caller checks the call target itself.
bool BlockMatches(const uint8_t* live) {
    for (int i = 0; i < 16; ++i)
        if ((i < 4 || i > 7) && live[i] != kBlockBytes[i]) return false;
    return true;
}
// #299: RefRelease byte by byte except the call's rel32; returns the Unregister it calls (0 = bytes differ).
uintptr_t RefRelUnreg(uintptr_t fn) {
    const uint8_t* p = (const uint8_t*)fn;
    for (int i = 0; i < (int)sizeof kRefRelBytes; ++i)
        if ((i <= kRefRelCall || i > kRefRelCall + 4) && p[i] != kRefRelBytes[i]) return 0;
    int32_t r = 0;
    memcpy(&r, p + kRefRelCall + 1, 4);
    return fn + kRefRelCall + 5 + (intptr_t)r;
}
bool SwapSlot(uintptr_t* slot, uintptr_t want) {
    DWORD old = 0;
    if (!VirtualProtect(slot, 8, PAGE_READWRITE, &old)) return false;
    InterlockedExchange64((volatile LONG64*)slot, (LONG64)want);
    VirtualProtect(slot, 8, old, &old);
    return true;
}

}  // namespace

void Start(const StartInfo& info) {
    if (!info.log || !info.iniPath || !info.base) return;
    g_log = info.log;
    const int want = (int)patchdef::PatchIniInt(L"FileLinger", 0, info.iniPath);
    if (want != 1) return;
    uint32_t miss = 0;
    int nMiss = 0;
    if (!gamerva::SitesOk(info.knownBuild, "fhlinger.cpp", &miss, &nMiss)) {  // #anybuild
        g_log("FileLinger: not installed on this game build - %s", gamerva::SitesWhy(info.knownBuild, miss, nMiss));
        PSkip_UnknownBuild("EngineFix", "FileLinger", "FileLinger");  // #169438
        return;
    }
    if (!info.knownBuild) g_log("FileLinger: other game build - game addresses found by pattern, checked byte by byte");
    g_core.env = &g_env;
    g_core.maxLinger = fhlcalc::ClampMax((int)patchdef::PatchIniInt(L"FileLingerMax", 32, info.iniPath), kRing);
    g_core.freeSlots = fhlcalc::ClampFree((int)patchdef::PatchIniInt(L"FileLingerFree", 24, info.iniPath));

    const uintptr_t b = info.base;
    const uint32_t rBlk = Grva(kBlock), rSite = Grva(kSite);
    const size_t siteOff = (rSite >= rBlk) ? (size_t)(rSite - rBlk) : 99;
    uint8_t* blk = (uint8_t*)(b + rBlk);
    uintptr_t* slotAcq = (uintptr_t*)(b + Grva(kVtable) + 0x10);
    const uintptr_t* slotRel = (const uintptr_t*)(b + Grva(kVtable) + 0x28);
    uintptr_t* slotRef = (uintptr_t*)(b + Grva(kVtable) + 0x08);
    // #anybuild: the block is compared byte by byte except the call's rel32 (kBlockBytes + 4..7), whose target must be kClose
    // as found on this build; the cmpxchg below then compares the live 16 bytes.
    alignas(16) uint8_t live[16] = {};
    const bool addrs = rBlk && rSite && Grva(kClose) && Grva(kAcquire) && Grva(kRelease) && Grva(kVtable) && Grva(kRefRel) &&
                       siteOff == 3;
    if (addrs) memcpy(live, blk, 16);
    int32_t callRel = 0;
    memcpy(&callRel, live + 4, 4);
    if (!addrs || !BlockMatches(live) || (uintptr_t)(b + rSite + 5 + (intptr_t)callRel) != b + Grva(kClose) ||
        memcmp((void*)(b + Grva(kClose)), kCloseBytes, 16) != 0 ||
        memcmp((void*)(b + Grva(kAcquire)), kAcqBytes, 16) != 0 || memcmp((void*)(b + Grva(kRelease)), kRelBytes, 16) != 0 ||
        *slotAcq != b + Grva(kAcquire) || *slotRel != b + Grva(kRelease) || ((uintptr_t)blk & 15) != 0 ||
        blk[siteOff] != 0xE8 || *slotRef != b + Grva(kRefRel) || !RefRelUnreg(b + Grva(kRefRel))) {
        g_log("FileLinger: not installed (game bytes differ)");
        PSkip_Off("EngineFix", "FileLinger", "FileLinger");  // #163749
        return;
    }
    g_vt = b + Grva(kVtable);
    g_close = (CloseFn)(b + Grva(kClose));
    g_acquire = (AcquireFn)(b + Grva(kAcquire));
    g_refRel = b + Grva(kRefRel);
    g_unreg = (UnregFn)RefRelUnreg(g_refRel);

    const IMAGE_NT_HEADERS* nt = (const IMAGE_NT_HEADERS*)(b + ((const IMAGE_DOS_HEADER*)b)->e_lfanew);
    uint8_t* page = codepatch::AllocNear(b, b + nt->OptionalHeader.SizeOfImage, 4096);
    if (!page) {
        g_log("FileLinger: not installed (no page within rel32 reach)");
        return;
    }
    // thunk: mov rax, OnLastRelease ; jmp rax
    page[0] = 0x48; page[1] = 0xB8;
    const uint64_t fn = (uint64_t)&OnLastRelease;
    memcpy(page + 2, &fn, 8);
    page[10] = 0xFF; page[11] = 0xE0;
    DWORD old = 0;
    VirtualProtect(page, 4096, PAGE_EXECUTE_READ, &old);
    FlushInstructionCache(GetCurrentProcess(), page, 4096);

    const int64_t rel = (int64_t)(uintptr_t)page - (int64_t)(b + Grva(kSite) + 5);
    if (rel < INT32_MIN || rel > INT32_MAX) {
        g_log("FileLinger: not installed (thunk out of rel32 reach)");
        return;
    }
    // 1) #299 refcount slot first (no handle lingers before the release site is patched), then the acquire slot (aligned
    //    qwords in .rdata; each swap is atomic and both functions do what the game's do when nothing lingers)
    if (!SwapSlot(slotRef, (uintptr_t)&RefReleaseWrap)) {
        g_log("FileLinger: not installed (vtable protect failed)");
        return;
    }
    if (!SwapSlot(slotAcq, (uintptr_t)&AcquireWrap)) {
        SwapSlot(slotRef, g_refRel);
        g_log("FileLinger: not installed (vtable protect failed)");
        return;
    }
    // 2) the E8 rel32 at kSite, inside one aligned 16-byte cmpxchg
    alignas(16) LONG64 cmp[2], nw[2];
    memcpy(cmp, live, 16);
    memcpy(nw, live, 16);
    const int32_t r32 = (int32_t)rel;
    memcpy((uint8_t*)nw + siteOff + 1, &r32, 4);
    bool ok = false;
    if (VirtualProtect(blk, 16, PAGE_EXECUTE_READWRITE, &old)) {
        ok = InterlockedCompareExchange128((volatile LONG64*)blk, nw[1], nw[0], cmp) != 0;
        VirtualProtect(blk, 16, old, &old);
        FlushInstructionCache(GetCurrentProcess(), blk, 16);
    }
    if (!ok) {
        // put the slots back: the wrappers alone are harmless, but keep the set consistent
        SwapSlot(slotAcq, (uintptr_t)g_acquire);
        SwapSlot(slotRef, g_refRel);
        g_log("FileLinger: not installed (release site patch failed)");
        return;
    }
    if (HANDLE t = CreateThread(nullptr, 0, &Reporter, nullptr, 0, nullptr)) CloseHandle(t);
    g_log("FileLinger: on (keep up to %d released archive handles, %d slots kept free under the game's cap; lingering handles "
          "closed at refcount 0, ring full, and within %d slots of the cap)",
          g_core.maxLinger, g_core.freeSlots, fhlcalc::kValve);
}

}  // namespace fhlinger
