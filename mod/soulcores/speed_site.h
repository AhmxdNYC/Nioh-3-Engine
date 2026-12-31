// speed_site.h - Soul Cores' hold on the game's ComputeMotionSpeed 134E68 (FastThrow, SealSpeed, RunThrow, FastSummonSpeed).
// Two owners, two different places: the Combat tool hooks the function's head (boss / player speed), Soul Cores retargets the calls to it.
//   Soul Cores first: our hook calls the function's address, so a head hook that comes later runs inside our call.
//   Combat first: the head is a jump. The function is then known by the code after the head, and our hook calls the hooked address.
// Both orders give game speed x Combat x Soul Cores. Test: tests/speed_site_test.cpp (the real resolver and hookchain, both orders).
#pragma once
#include <windows.h>

#include <cstdint>
#include <cstring>
#include <vector>

#include "../shared/hookchain.h"  // HcForeignJump

namespace speedsite {
constexpr unsigned kHead = 19;  // mov rax,rsp + the four register saves: where an entry hook of any form lands
constexpr unsigned kLen = 36;
inline const uint8_t kStock[kLen] = {0x48, 0x8B, 0xC4, 0x48, 0x89, 0x58, 0x08, 0x48, 0x89, 0x68, 0x10, 0x48, 0x89, 0x70, 0x18, 0x48, 0x89, 0x78, 0x20,
                                     0x41, 0x54, 0x41, 0x56, 0x41, 0x57, 0x48, 0x83, 0xEC, 0x40, 0x48, 0x8B, 0xD9, 0x0F, 0x29, 0x70, 0xD8};
// The rvas.json pattern of 134E68 without its head, for gamerva::ResolveAs: unique with and without a hook on the head
// (tests/speed_site_dumps.py checks it on the game dumps).
constexpr const char* kHeadlessPattern =
    "?? ?? ?? ?? ?? ?? ?? ?? ?? ?? ?? ?? ?? ?? ?? ?? ?? ?? ?? 41 54 41 56 41 57 48 83 EC 40 48 8B D9 0F 29 70 D8";

// bytes = the kLen bytes read at fn. The game's own head or another module's entry jump, and the game's code after it.
inline bool IsSpeedFn(const uint8_t* fn, const uint8_t* bytes) {
    uintptr_t to = 0;
    if (memcmp(bytes + kHead, kStock + kHead, kLen - kHead)) return false;
    return !memcmp(bytes, kStock, kHead) || HcForeignJump(fn, bytes, &to) != 0;
}

// Every direct E8 call of base + fnRva inside a .pdata function (18 on v2.02, 19 on DLC2), as RVAs.
inline std::vector<uint32_t> Callers(uint64_t base, uint32_t fnRva) {
    std::vector<uint32_t> sites;
    const uint64_t target = base + fnRva;
    const auto* dos = (const IMAGE_DOS_HEADER*)base;
    const auto* nt = (const IMAGE_NT_HEADERS64*)(base + dos->e_lfanew);
    const IMAGE_SECTION_HEADER* sec = IMAGE_FIRST_SECTION(nt);
    for (unsigned i = 0; i < nt->FileHeader.NumberOfSections; ++i, ++sec) {
        if ((sec->Characteristics & (IMAGE_SCN_MEM_EXECUTE | IMAGE_SCN_MEM_READ)) != (IMAGE_SCN_MEM_EXECUTE | IMAGE_SCN_MEM_READ)) continue;
        if (sec->Misc.VirtualSize < 5) continue;
        const uint8_t* lo = (const uint8_t*)(base + sec->VirtualAddress);
        const uint8_t* hi = lo + sec->Misc.VirtualSize;
        for (const uint8_t* p = lo; p + 5 <= hi;) {
            const uint8_t* f = (const uint8_t*)memchr(p, 0xE8, (size_t)(hi - p) - 4);
            if (!f) break;
            int32_t rel = 0;
            memcpy(&rel, f + 1, 4);
            if ((uint64_t)(f + 5) + (int64_t)rel == target) {
                DWORD64 ib = 0;
                if (RtlLookupFunctionEntry((DWORD64)f, &ib, nullptr)) sites.push_back((uint32_t)((uint64_t)f - base));
            }
            p = f + 1;
        }
    }
    return sites;
}
}  // namespace speedsite
