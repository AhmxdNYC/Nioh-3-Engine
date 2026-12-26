// callswap.h - an E8 call in the game's code gets our function as its target: the relay near the game and the new rel32 (the logo skip
// of Skip Load Prompt, the shorter load end of Fast Loading). The caller checks the bytes first and writes them (codepatch::FrozenWrite). Include after <windows.h>.
#pragma once
#include <cstdint>
#include <cstring>
#include "codepatch.h"

namespace callswap {

inline uintptr_t ImageEnd(uintptr_t base) {
    const IMAGE_NT_HEADERS* nt = (const IMAGE_NT_HEADERS*)(base + ((const IMAGE_DOS_HEADER*)base)->e_lfanew);
    return base + nt->OptionalHeader.SizeOfImage;
}
inline uint8_t* Target(uint8_t* call) {
    int32_t rel;
    std::memcpy(&rel, call + 1, 4);
    return call + 5 + rel;
}
// The 5 bytes that make `call` go to fn. false = no memory near the game, nothing to write.
inline bool Bytes(uintptr_t base, uintptr_t end, const uint8_t* call, void* fn, uint8_t out[5]) {
    uint8_t* page = codepatch::AllocNear(base, end, 4096);
    if (!page) return false;
    codepatch::WriteRelay(page, fn);
    DWORD old = 0;
    const int64_t rel = (int64_t)(uintptr_t)page - (int64_t)(uintptr_t)(call + 5);
    if (rel < INT32_MIN || rel > INT32_MAX || !VirtualProtect(page, 4096, PAGE_EXECUTE_READ, &old)) return false;
    FlushInstructionCache(GetCurrentProcess(), page, 4096);
    const int32_t r32 = (int32_t)rel;
    out[0] = 0xE8;
    std::memcpy(out + 1, &r32, 4);
    return true;
}

}  // namespace callswap
