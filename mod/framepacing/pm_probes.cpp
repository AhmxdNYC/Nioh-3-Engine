// pm_probes.cpp - see pm_probes.h. The caves are hand-assembled into one block within rel32 reach of the game (the same
// instructions as the former EngineFix pmode.asm caveSiW / caveSiS), with unwind data registered for them.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <tlhelp32.h>
#include <cstring>
#include <initializer_list>

#include "../shared/codepatch.h"
#include "../shared/gamerva.h"
#include "../shared/pattern_skip.h"
#include "fp_scan.h"
#include "pm_probes.h"

namespace pmprobe {
namespace {

Cells g_zero{};

// DisplaySettingsWatcher (1350210 on v2.02): VSync slot vs its cache, the guard, then the store `mov [rcx+424Ch],eax` (PMw at +46)
constexpr char kWatcher[] =
    "8B 05 ?? ?? ?? ?? 3B 83 C8 01 00 00 74 26 89 83 C8 01 00 00 49 8B 4F 70 48 39 B9 38 25 00 00 74 08 39 B9 44 25 00 00 7D 0B "
    "85 C0 0F 48 C7 89 81 4C 42 00 00";
constexpr int kWatcherAt = 46;
// SyncInterval setter (2EEBB50 on v2.02): sub rsp,28h; guard; max(edx,0); store `mov [rcx+424Ch],edx` (PMs at +24); tail
constexpr char kSetter[] =
    "48 83 EC 28 E8 ?? ?? ?? ?? 45 33 C0 84 C0 75 10 85 D2 B0 01 41 0F 48 D0 89 91 4C 42 00 00 EB 02 32 C0 48 83 C4 28 C3";
constexpr int kSetterAt = 24;
// what the C++ side relies on (patches.json PM deps): the GfxDevice ctor default, GfxDevicePresent's SyncInterval read, the guard
constexpr const char* kDeps[] = {
    "C7 87 4C 42 00 00 01 00 00 00",
    "45 84 2E 74 08 45 8A E5 44 8B EE EB 0A 44 8B AF 4C 42 00 00",
    "33 C0 48 39 81 38 25 00 00 74 0A 39 81 44 25 00 00 7C 02 B0 01 C3",
};
constexpr uint8_t kWOrig[6] = {0x89, 0x81, 0x4C, 0x42, 0x00, 0x00};
constexpr uint8_t kSOrig[6] = {0x89, 0x91, 0x4C, 0x42, 0x00, 0x00};

struct Emit {
    uint8_t* p;
    void b(std::initializer_list<uint8_t> v) {
        for (uint8_t x : v) *p++ = x;
    }
    // opcode bytes of a rip-relative instruction, then disp32 to `target` (the instruction ends after the disp32)
    void rip(std::initializer_list<uint8_t> op, const volatile void* target) {
        b(op);
        const int32_t d = (int32_t)((intptr_t)target - (intptr_t)(p + 4));
        memcpy(p, &d, 4);
        p += 4;
    }
};

}  // namespace

Cells* volatile g_cells = &g_zero;

bool Install(uintptr_t base, void (*log)(const char*, ...), int (*hookClaim)(uintptr_t, uint32_t, const char*)) {
    const uintptr_t w = fpscan::Unique(base, kWatcher), s = fpscan::Unique(base, kSetter);
    const char* miss = !w ? "watcher store" : !s ? "setter store" : nullptr;
    for (const char* d : kDeps)
        if (!miss && !fpscan::Unique(base, d)) miss = "SyncInterval reader / ctor / guard bytes";
    if (miss) {
        log("PM: %s not found by byte pattern on this game build%s - writer probes off (the log names writers as unknown)", miss, gamerva::MissTail());
        PSkip_Off("FramePacing", "PM writer probes", "PresentModeLog");
        return false;
    }
    uint8_t* pw = (uint8_t*)(w + kWatcherAt);
    uint8_t* ps = (uint8_t*)(s + kSetterAt);
    if (memcmp(pw, kWOrig, 6) || memcmp(ps, kSOrig, 6)) {
        log("PM: a store is already changed by another module - writer probes off");
        return false;
    }
    if (hookClaim && (!hookClaim((uintptr_t)pw, 6, "FramePacing") || !hookClaim((uintptr_t)ps, 6, "FramePacing"))) {
        log("PM: a store site is owned by another module (Core hook ledger) - writer probes off");
        return false;
    }
    auto dos = (const IMAGE_DOS_HEADER*)base;
    auto nt = (const IMAGE_NT_HEADERS*)(base + dos->e_lfanew);
    uint8_t* blk = codepatch::AllocNear(base, base + nt->OptionalHeader.SizeOfImage, 0x1000);
    if (!blk) {
        log("PM: no memory within reach of the game code - writer probes off");
        return false;
    }
    Cells* c = reinterpret_cast<Cells*>(blk);  // zeroed by VirtualAlloc
    uint8_t* caveW = blk + 0x40;
    uint8_t* caveS = blk + 0x80;
    Emit e{caveW};
    e.b({0x50});                                 // push rax
    e.b({0x89, 0x81, 0x4C, 0x42, 0x00, 0x00});   // mov [rcx+424Ch],eax (the original store)
    e.rip({0x89, 0x05}, &c->wVal);               // mov [wVal],eax
    e.rip({0x48, 0x89, 0x0D}, &c->wDev);         // mov [wDev],rcx
    e.rip({0x48, 0x8B, 0x05}, &c->wSeq);         // mov rax,[wSeq]
    e.b({0x48, 0x8D, 0x40, 0x01});               // lea rax,[rax+1] (no flags touched)
    e.rip({0x48, 0x89, 0x05}, &c->wSeq);         // mov [wSeq],rax
    e.b({0x58, 0xC3});                           // pop rax ; ret
    const uint32_t lenW = (uint32_t)(e.p - caveW);
    e.p = caveS;
    e.b({0x50});                                 // push rax
    e.b({0x89, 0x91, 0x4C, 0x42, 0x00, 0x00});   // mov [rcx+424Ch],edx (the original store)
    e.rip({0x89, 0x15}, &c->sVal);               // mov [sVal],edx
    e.rip({0x48, 0x89, 0x0D}, &c->sDev);         // mov [sDev],rcx
    e.b({0x48, 0x8B, 0x44, 0x24, 0x38});         // mov rax,[rsp+38h]: the setter's caller (rax 8 + cave return 8 + frame 28h)
    e.rip({0x48, 0x89, 0x05}, &c->sRet);         // mov [sRet],rax
    e.rip({0x48, 0x8B, 0x05}, &c->sSeq);         // mov rax,[sSeq]
    e.b({0x48, 0x8D, 0x40, 0x01});               // lea rax,[rax+1]
    e.rip({0x48, 0x89, 0x05}, &c->sSeq);         // mov [sSeq],rax
    e.b({0x58, 0xC3});                           // pop rax ; ret
    const uint32_t lenS = (uint32_t)(e.p - caveS);
    // unwind: both caves push rax at offset 0 (UWOP_PUSH_NONVOL rax), so a stack walk from inside them works
    uint8_t* uw = blk + 0x100;
    const uint8_t info[8] = {0x01, 0x01, 0x01, 0x00, 0x01, 0x00, 0x00, 0x00};
    memcpy(uw, info, sizeof info);
    auto* rf = reinterpret_cast<RUNTIME_FUNCTION*>(blk + 0x110);
    rf[0] = {(DWORD)(caveW - blk), (DWORD)(caveW - blk + lenW), (DWORD)(uw - blk)};
    rf[1] = {(DWORD)(caveS - blk), (DWORD)(caveS - blk + lenS), (DWORD)(uw - blk)};
    RtlAddFunctionTable(rf, 2, (DWORD64)blk);
    FlushInstructionCache(GetCurrentProcess(), blk, 0x1000);
    g_cells = c;  // before the stores can run: readers see the live cells from the first cave hit on
    auto callTo = [](uint8_t* at, uint8_t* to, uint8_t out[6]) {
        const int32_t d = (int32_t)((intptr_t)to - (intptr_t)(at + 5));
        out[0] = 0xE8;
        memcpy(out + 1, &d, 4);
        out[5] = 0x90;
    };
    uint8_t bw[6], bs[6];
    callTo(pw, caveW, bw);
    callTo(ps, caveS, bs);
    const bool okW = codepatch::PatchOrFreeze(pw, bw, 6);
    const bool okS = okW && codepatch::PatchOrFreeze(ps, bs, 6);
    if (!okW || !okS) {
        if (okW) codepatch::PatchOrFreeze(pw, kWOrig, 6);
        log("PM: store site write failed - writer probes off");
        return false;
    }
    log("PM: writer probes installed (watcher +%llX, setter +%llX; measurement only)", (unsigned long long)((uintptr_t)pw - base),
        (unsigned long long)((uintptr_t)ps - base));
    return true;
}

}  // namespace pmprobe
