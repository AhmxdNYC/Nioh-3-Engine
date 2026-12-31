// dxb_pack.cpp - Engine-native DX12 Barrier & Cleanup Pack for Nioh 3 (Steam v2.02). See dxb_pack.h.
// This file: game addresses, install, settings, counters. The routines that replace the game's own: dxb_batches.cpp.
#include "dxb_pack_internal.h"

#include "../shared/gamerva.h"
#include "../shared/freeze_guard.h"
#include "../Nioh3EngineFix/src/patch_defaults.h"

namespace dxb {
namespace {

// ---- verified v2.02 RVAs (Nioh3.dump.exe, raw file offset == RVA) ----------------------------------------------
constexpr uint32_t kRvaClearStateCheck = 0x00490D97;  // inside CmdListRingClose (0x490D5C)
constexpr uint32_t kRvaClearStatePatch = 0x00490D9B;  // 11 bytes: xor edx,edx; mov rcx,r14; mov rax,[r14]; call [rax+58h]
constexpr uint32_t kRvaClearTracked    = 0x004591DC;  // SynClearRtvDsvTracked (tok 0x02/0x04)
constexpr uint32_t kRvaClearTok05      = 0x02EFBDA4;  // SynTokClearRtvDsv05   (tok 0x05)
constexpr uint32_t kRvaCopyA           = 0x007F6574;  // SynUpdateBufferCopyA  (tok 0x95 KtglCache buffer uploads)
constexpr uint32_t kRvaRtCheck         = 0x0011822C;  // inside SynFlushGfxStateForDraw (0x1180D0)
constexpr uint32_t kRvaRtPatch         = 0x00118235;  // 11 bytes: start of dirtyFlags & 1 block
constexpr uint32_t kRvaRtResume        = 0x001182C1;  // mov edx, [rbx+0xB24] right after OMSetRenderTargets
constexpr uint32_t kRvaUavTok8A        = 0x00113A0C;  // SynTokUavBarrier      (tok 0x8A)
constexpr uint32_t kRvaComputeEnd7D    = 0x008988A8;  // SynTokComputeEnd      (tok 0x7D)

// ---- unique v2.02 byte signatures (every signature verified count == 1 in .text of Nioh3.dump.exe) --------------
constexpr uint8_t kSigClearState[24] = {
    0x4C, 0x8B, 0x34, 0xEF, 0x33, 0xD2, 0x49, 0x8B, 0xCE, 0x49, 0x8B, 0x06,
    0xFF, 0x50, 0x58, 0x49, 0x8B, 0x06, 0x49, 0x8B, 0xCE, 0xFF, 0x50, 0x48};

constexpr uint8_t kSigClearTracked[28] = {
    0xF6, 0xC2, 0x3F, 0x0F, 0x84, 0x25, 0x02, 0x00, 0x00, 0x48, 0x89, 0x5C,
    0x24, 0x10, 0x55, 0x56, 0x57, 0x41, 0x54, 0x41, 0x55, 0x41, 0x56, 0x41,
    0x57, 0x48, 0x8B, 0xEC};

constexpr uint8_t kSigClearTok05[28] = {
    0xF6, 0xC2, 0x3F, 0x0F, 0x84, 0xBC, 0x01, 0x00, 0x00, 0x48, 0x89, 0x5C,
    0x24, 0x10, 0x55, 0x56, 0x57, 0x41, 0x54, 0x41, 0x55, 0x41, 0x56, 0x41,
    0x57, 0x48, 0x8B, 0xEC};

constexpr uint8_t kSigCopyA[48] = {
    0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x6C, 0x24, 0x10, 0x48, 0x89,
    0x74, 0x24, 0x18, 0x57, 0x41, 0x54, 0x41, 0x55, 0x41, 0x56, 0x41, 0x57,
    0x48, 0x83, 0xEC, 0x60, 0x83, 0x79, 0x24, 0x01, 0x4C, 0x8B, 0xFA, 0x4C,
    0x8B, 0xF1, 0x0F, 0x82, 0xB3, 0x00, 0x00, 0x00, 0x44, 0x8B, 0x69, 0x24};

constexpr uint8_t kSigRtBatch[28] = {
    0xF6, 0xC2, 0x01, 0x0F, 0x84, 0x92, 0x00, 0x00, 0x00, 0x44, 0x8B, 0x27,
    0x4D, 0x8B, 0xEF, 0x4C, 0x89, 0x7C, 0x24, 0x58, 0x44, 0x89, 0x64, 0x24,
    0x50, 0x45, 0x85, 0xE4};

constexpr uint8_t kSigRtResume[14] = {
    0x8B, 0x93, 0x24, 0x0B, 0x00, 0x00, 0x8B, 0xC2, 0xF7, 0xC2, 0x02, 0x00,
    0x01, 0x00};

constexpr uint8_t kSigUavTok8A[28] = {
    0x48, 0x83, 0xEC, 0x48, 0x48, 0x83, 0x02, 0x04, 0x48, 0x8B, 0x02, 0x83,
    0x64, 0x24, 0x24, 0x00, 0xC7, 0x44, 0x24, 0x20, 0x02, 0x00, 0x00, 0x00,
    0x44, 0x8B, 0x00, 0x44};

constexpr uint8_t kSigComputeEnd7D[28] = {
    0x40, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x83, 0x02, 0x04, 0x48, 0x8B,
    0xD9, 0x33, 0xD2, 0xE8, 0x18, 0xB1, 0x87, 0xFF, 0x83, 0x8B, 0x24, 0x0B,
    0x00, 0x00, 0x20, 0xC6};

}  // namespace

AtomicCounters g_counters{};

GetCurrentPassRecordFn g_fnGetPassRecord = nullptr;
GetCurrentScissorFn    g_fnGetScissor    = nullptr;
ClearRtvDsvTrackedFn   g_origClearTracked = nullptr;
ClearTok05Fn           g_origClearTok05   = nullptr;
CopyBufferAFn          g_origCopyA        = nullptr;
TokUavBarrierFn        g_origUavTok8A     = nullptr;
TokComputeEndFn        g_origComputeEnd7D = nullptr;

namespace {
// ---- module state ----------------------------------------------------------------------------------------------
Config g_cfg{};
LogFn g_log = nullptr;
bool g_applied = false;
uint32_t g_activeMask = 0;

uint8_t* g_page = nullptr;
size_t g_pageOff = 0;

#define DLOG(...) do { if (g_log) g_log(__VA_ARGS__); } while (0)

// ---- near-page memory allocation & atomic code patching (same proven pattern as poolopt.cpp) -------------------
uint8_t* AllocIn(uintptr_t lo, uintptr_t hi, size_t size) {
    SYSTEM_INFO si{};
    GetSystemInfo(&si);
    const uintptr_t gr = si.dwAllocationGranularity;
    MEMORY_BASIC_INFORMATION mbi{};
    for (uintptr_t a = (lo + gr - 1) & ~(gr - 1); a < hi;) {
        if (!VirtualQuery(reinterpret_cast<void*>(a), &mbi, sizeof(mbi))) break;
        const uintptr_t rb = reinterpret_cast<uintptr_t>(mbi.BaseAddress);
        const uintptr_t re = rb + mbi.RegionSize;
        if (mbi.State == MEM_FREE) {
            const uintptr_t c = (std::max)(a, (rb + gr - 1) & ~(gr - 1));
            if (c + size <= re && c + size <= hi) {
                if (void* p = VirtualAlloc(reinterpret_cast<void*>(c), size, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE)) {
                    return static_cast<uint8_t*>(p);
                }
            }
        }
        if (re <= a) break;
        a = re;
    }
    return nullptr;
}

uint8_t* AllocNear(uintptr_t lo, uintptr_t hi, size_t size) {
    const uintptr_t span = hi > lo ? (hi - lo) : 0;
    const uintptr_t reach = span < 0x7FF00000ull ? (0x7FF00000ull - span) : 0x70000000ull;
    if (uint8_t* p = AllocIn(hi, hi + reach, size)) return p;
    return AllocIn(lo > reach + 0x10000ull ? lo - reach : 0x10000ull, lo, size);
}

bool WriteCodeBytes(uintptr_t addr, const uint8_t* bytes, size_t len) {
    const uintptr_t w8  = addr & ~uintptr_t(7);
    const uintptr_t w16 = addr & ~uintptr_t(15);
    const bool fit8  = (addr + len <= w8 + 8);
    const bool fit16 = !fit8 && (addr + len <= w16 + 16);
    void* win = fit8 ? reinterpret_cast<void*>(w8)
                     : (fit16 ? reinterpret_cast<void*>(w16) : reinterpret_cast<void*>(addr));
    const size_t wlen = fit8 ? 8 : (fit16 ? 16 : len);

    codepatch::PageUnlock page(win, wlen);
    if (!page) return false;

    bool ok = false;
    if (fit8) {
        volatile LONG64* q = reinterpret_cast<volatile LONG64*>(w8);
        const LONG64 cur = *q;
        LONG64 nw = cur;
        memcpy(reinterpret_cast<uint8_t*>(&nw) + (addr - w8), bytes, len);
        ok = (InterlockedCompareExchange64(q, nw, cur) == cur);
    } else if (fit16) {
        volatile LONG64* q = reinterpret_cast<volatile LONG64*>(w16);
        alignas(16) LONG64 cur[2] = {q[0], q[1]};
        LONG64 nw[2] = {cur[0], cur[1]};
        memcpy(reinterpret_cast<uint8_t*>(nw) + (addr - w16), bytes, len);
        ok = (_InterlockedCompareExchange128(q, nw[1], nw[0], cur) != 0);
    } else {
        memcpy(reinterpret_cast<void*>(addr), bytes, len);
        ok = true;
    }

    page.Close();
    FlushInstructionCache(GetCurrentProcess(), win, wlen);
    return ok;
}

uint8_t* AllocSlot(size_t bytes) {
    const size_t aligned = (bytes + 15u) & ~size_t(15u);
    if (!g_page || g_pageOff + aligned > 4096u) return nullptr;
    uint8_t* p = g_page + g_pageOff;
    g_pageOff += aligned;
    return p;
}

bool CheckBoundsAndSig(const uint8_t* base, size_t imageSize, uint32_t rva, const uint8_t* sig, size_t sigLen) {
    if (static_cast<size_t>(Grva(rva)) + sigLen > imageSize) return false;
    return memcmp(base + Grva(rva), sig, sigLen) == 0;
}

bool DecodeRel32Call(const uint8_t* base, size_t imageSize, uint32_t callRva, uintptr_t* outTarget) {
    if (static_cast<size_t>(callRva) + 5u > imageSize) return false;
    if (base[callRva] != 0xE8u) return false;
    int32_t rel = 0;
    memcpy(&rel, base + callRva + 1, sizeof(rel));
    *outTarget = reinterpret_cast<uintptr_t>(base + callRva + 5) + static_cast<intptr_t>(rel);
    return true;
}

bool InstallPrologueHook(uintptr_t target, size_t stealLen, const void* detourFn, void** outOrig,
                         bool isTestDl3FJeRet) {
    if (!outOrig || stealLen < 5 || stealLen > 12) return false;

    uint8_t* slot = AllocSlot(64);
    if (!slot) return false;

    // 1. Detour thunk at slot+0x00: mov rax, imm64 ; jmp rax (12 bytes; rax is dead on entry to all hooked targets)
    uint8_t* thunk = slot;
    const uint64_t fnAddr = static_cast<uint64_t>(reinterpret_cast<uintptr_t>(detourFn));
    thunk[0] = 0x48;
    thunk[1] = 0xB8;
    memcpy(thunk + 2, &fnAddr, 8);
    thunk[10] = 0xFF;
    thunk[11] = 0xE0;

    // 2. Original trampoline at slot+0x10
    uint8_t* tramp = slot + 0x10;
    size_t tLen = 0;
    if (isTestDl3FJeRet) {
        // Relocate `test dl, 0x3f ; je <ret>` (9 bytes) into RIP-independent `test dl, 0x3f ; jne +1 ; ret` (6 bytes)
        tramp[0] = 0xF6;
        tramp[1] = 0xC2;
        tramp[2] = 0x3F;
        tramp[3] = 0x75;
        tramp[4] = 0x01;
        tramp[5] = 0xC3;
        tLen = 6;
    } else {
        memcpy(tramp, reinterpret_cast<const void*>(target), stealLen);
        tLen = stealLen;
    }
    tramp[tLen + 0] = 0xFF;
    tramp[tLen + 1] = 0x25;
    tramp[tLen + 2] = 0x00;
    tramp[tLen + 3] = 0x00;
    tramp[tLen + 4] = 0x00;
    tramp[tLen + 5] = 0x00;
    const uint64_t retAddr = static_cast<uint64_t>(target + stealLen);
    memcpy(tramp + tLen + 6, &retAddr, 8);

    FlushInstructionCache(GetCurrentProcess(), slot, 64);

    // Publish trampoline pointer BEFORE patching entry bytes
    *outOrig = tramp;
    MemoryBarrier();

    // 3. Patch target entry: E9 rel32 + multi-byte NOP pad to stealLen
    const intptr_t disp = reinterpret_cast<intptr_t>(thunk) - static_cast<intptr_t>(target + 5);
    if (disp < INT32_MIN || disp > INT32_MAX) {
        *outOrig = nullptr;
        return false;
    }
    uint8_t patch[12];
    patch[0] = 0xE9;
    const int32_t rel = static_cast<int32_t>(disp);
    memcpy(patch + 1, &rel, 4);

    const size_t pad = stealLen - 5;
    if (pad == 1) {
        patch[5] = 0x90;
    } else if (pad == 2) {
        patch[5] = 0x66;
        patch[6] = 0x90;
    } else if (pad == 3) {
        patch[5] = 0x0F;
        patch[6] = 0x1F;
        patch[7] = 0x00;
    } else if (pad == 4) {
        patch[5] = 0x0F;
        patch[6] = 0x1F;
        patch[7] = 0x40;
        patch[8] = 0x00;
    } else if (pad > 4) {
        memset(patch + 5, 0x90, pad);
    }

    if (!WriteCodeBytes(target, patch, stealLen)) {
        *outOrig = nullptr;
        return false;
    }
    return true;
}

// ---- per-feature installers ------------------------------------------------------------------------------------
bool InstallClearState(uint8_t* base, size_t imageSize) {
    if (!CheckBoundsAndSig(base, imageSize, kRvaClearStateCheck, kSigClearState, sizeof(kSigClearState))) {
        DLOG("DXB: ClearState signature mismatch at +0x%X - skipped", kRvaClearStateCheck);
        return false;
    }
    uint8_t* stub = AllocSlot(32);
    if (!stub) return false;

    // mov rax, &g_counters.clearStateSkipped ; lock inc qword ptr [rax] ; ret  (15 bytes)
    const uint64_t cntAddr = static_cast<uint64_t>(reinterpret_cast<uintptr_t>(&g_counters.clearStateSkipped));
    stub[0]  = 0x48;
    stub[1]  = 0xB8;
    memcpy(stub + 2, &cntAddr, 8);
    stub[10] = 0xF0;
    stub[11] = 0x48;
    stub[12] = 0xFF;
    stub[13] = 0x00;
    stub[14] = 0xC3;
    FlushInstructionCache(GetCurrentProcess(), stub, 16);

    const uintptr_t patchAddr = reinterpret_cast<uintptr_t>(base + Grva(kRvaClearStatePatch));
    const intptr_t disp = reinterpret_cast<intptr_t>(stub) - static_cast<intptr_t>(patchAddr + 5);
    if (disp < INT32_MIN || disp > INT32_MAX) return false;

    // call stub (5) + 6-byte NOP (replacing 11 bytes 0x490D9B..0x490DA5)
    uint8_t patch[11] = {0xE8, 0, 0, 0, 0, 0x66, 0x0F, 0x1F, 0x44, 0x00, 0x00};
    const int32_t rel = static_cast<int32_t>(disp);
    memcpy(patch + 1, &rel, 4);

    if (!WriteCodeBytes(patchAddr, patch, sizeof(patch))) {
        DLOG("DXB: ClearState WriteCodeBytes failed at +0x%X", kRvaClearStatePatch);
        return false;
    }
    DLOG("DXB: ClearState installed (CmdListRingClose +0x%X: skip redundant ClearState(NULL) before Close)", kRvaClearStatePatch);
    return true;
}

bool InstallClearBatch(uint8_t* base, size_t imageSize) {
    const bool okTracked = CheckBoundsAndSig(base, imageSize, kRvaClearTracked, kSigClearTracked, sizeof(kSigClearTracked));
    const bool okTok05   = CheckBoundsAndSig(base, imageSize, kRvaClearTok05, kSigClearTok05, sizeof(kSigClearTok05));
    if (!okTracked && !okTok05) {
        DLOG("DXB: ClearBatch signature mismatch at +0x%X and +0x%X - skipped", kRvaClearTracked, kRvaClearTok05);
        return false;
    }

    // Resolve engine helpers directly from verified E8 calls inside the matched target (+0x45 / +0x5F)
    const uint32_t srcRva = okTracked ? Grva(kRvaClearTracked) : Grva(kRvaClearTok05);
    uintptr_t passRecAddr = 0;
    uintptr_t scissorAddr = 0;
    if (!DecodeRel32Call(base, imageSize, srcRva + 0x45u, &passRecAddr) ||
        !DecodeRel32Call(base, imageSize, srcRva + 0x5Fu, &scissorAddr)) {
        DLOG("DXB: ClearBatch failed to decode helper calls inside +0x%X - skipped", srcRva);
        return false;
    }

    // Cross-check if both matched that both resolve to identical helper addresses
    if (okTracked && okTok05) {
        uintptr_t p2 = 0;
        uintptr_t s2 = 0;
        if (!DecodeRel32Call(base, imageSize, Grva(kRvaClearTok05) + 0x45u, &p2) ||
            !DecodeRel32Call(base, imageSize, Grva(kRvaClearTok05) + 0x5Fu, &s2) ||
            p2 != passRecAddr || s2 != scissorAddr) {
            DLOG("DXB: ClearBatch helper cross-check mismatch - skipped");
            return false;
        }
    }

    g_fnGetPassRecord = reinterpret_cast<GetCurrentPassRecordFn>(passRecAddr);
    g_fnGetScissor    = reinterpret_cast<GetCurrentScissorFn>(scissorAddr);

    int installed = 0;
    if (okTracked) {
        if (InstallPrologueHook(reinterpret_cast<uintptr_t>(base + Grva(kRvaClearTracked)), 9,
                                reinterpret_cast<const void*>(&HookSynClearRtvDsvTracked),
                                reinterpret_cast<void**>(&g_origClearTracked), true)) {
            ++installed;
        } else {
            DLOG("DXB: ClearBatch failed to hook SynClearRtvDsvTracked (+0x%X)", kRvaClearTracked);
        }
    }
    if (okTok05) {
        if (InstallPrologueHook(reinterpret_cast<uintptr_t>(base + Grva(kRvaClearTok05)), 9,
                                reinterpret_cast<const void*>(&HookSynTokClearRtvDsv05),
                                reinterpret_cast<void**>(&g_origClearTok05), true)) {
            ++installed;
        } else {
            DLOG("DXB: ClearBatch failed to hook SynTokClearRtvDsv05 (+0x%X)", kRvaClearTok05);
        }
    }

    if (installed > 0) {
        DLOG("DXB: ClearBatch installed (%d/2 hooks: SynClearRtvDsvTracked +0x%X, SynTokClearRtvDsv05 +0x%X)",
             installed, kRvaClearTracked, kRvaClearTok05);
        return true;
    }
    return false;
}

bool InstallCopyBatch(uint8_t* base, size_t imageSize) {
    if (!CheckBoundsAndSig(base, imageSize, kRvaCopyA, kSigCopyA, sizeof(kSigCopyA))) {
        DLOG("DXB: CopyBatch signature mismatch at +0x%X - skipped", kRvaCopyA);
        return false;
    }
    if (!InstallPrologueHook(reinterpret_cast<uintptr_t>(base + Grva(kRvaCopyA)), 5,
                             reinterpret_cast<const void*>(&HookSynUpdateBufferCopyA),
                             reinterpret_cast<void**>(&g_origCopyA), false)) {
        DLOG("DXB: CopyBatch failed to hook SynUpdateBufferCopyA (+0x%X)", kRvaCopyA);
        return false;
    }
    DLOG("DXB: CopyBatch installed (SynUpdateBufferCopyA +0x%X)", kRvaCopyA);
    return true;
}

bool InstallRtBatch(uint8_t* base, size_t imageSize) {
    if (!CheckBoundsAndSig(base, imageSize, kRvaRtCheck, kSigRtBatch, sizeof(kSigRtBatch)) ||
        !CheckBoundsAndSig(base, imageSize, kRvaRtResume, kSigRtResume, sizeof(kSigRtResume))) {
        DLOG("DXB: RtBatch signature mismatch at +0x%X/+0x%X - skipped", kRvaRtCheck, kRvaRtResume);
        return false;
    }

    uint8_t* stub = AllocSlot(32);
    if (!stub) return false;

    // sub rsp, 0x28 ; mov rcx, rbx ; mov rdx, rdi ; mov rax, &FlushRtDsvHelper ; call rax ; add rsp, 0x28 ; ret (27 B)
    const uint64_t fnAddr = static_cast<uint64_t>(reinterpret_cast<uintptr_t>(&FlushRtDsvHelper));
    stub[0]  = 0x48; stub[1]  = 0x83; stub[2]  = 0xEC; stub[3]  = 0x28;  // sub rsp, 0x28
    stub[4]  = 0x48; stub[5]  = 0x89; stub[6]  = 0xD9;                   // mov rcx, rbx
    stub[7]  = 0x48; stub[8]  = 0x89; stub[9]  = 0xFA;                   // mov rdx, rdi
    stub[10] = 0x48; stub[11] = 0xB8;                                    // mov rax, imm64
    memcpy(stub + 12, &fnAddr, 8);
    stub[20] = 0xFF; stub[21] = 0xD0;                                    // call rax
    stub[22] = 0x48; stub[23] = 0x83; stub[24] = 0xC4; stub[25] = 0x28;  // add rsp, 0x28
    stub[26] = 0xC3;                                                     // ret
    FlushInstructionCache(GetCurrentProcess(), stub, 32);

    const uintptr_t patchAddr  = reinterpret_cast<uintptr_t>(base + Grva(kRvaRtPatch));
    const uintptr_t resumeAddr = reinterpret_cast<uintptr_t>(base + Grva(kRvaRtResume));
    const intptr_t callDisp = reinterpret_cast<intptr_t>(stub) - static_cast<intptr_t>(patchAddr + 5);
    const intptr_t jmpDisp  = static_cast<intptr_t>(resumeAddr) - static_cast<intptr_t>(patchAddr + 10);
    if (callDisp < INT32_MIN || callDisp > INT32_MAX || jmpDisp < INT32_MIN || jmpDisp > INT32_MAX) {
        return false;
    }

    // call stub (5) + jmp 0x1182C1 (5) + nop (1) = 11 bytes replacing 0x118235..0x11823F
    uint8_t patch[11]{};
    patch[0] = 0xE8;
    const int32_t cRel = static_cast<int32_t>(callDisp);
    memcpy(patch + 1, &cRel, 4);
    patch[5] = 0xE9;
    const int32_t jRel = static_cast<int32_t>(jmpDisp);
    memcpy(patch + 6, &jRel, 4);
    patch[10] = 0x90;

    if (!WriteCodeBytes(patchAddr, patch, sizeof(patch))) {
        DLOG("DXB: RtBatch WriteCodeBytes failed at +0x%X", kRvaRtPatch);
        return false;
    }
    DLOG("DXB: RtBatch installed (SynFlushGfxStateForDraw +0x%X -> +0x%X)", kRvaRtPatch, kRvaRtResume);
    return true;
}

bool InstallUavBatch(uint8_t* base, size_t imageSize) {
    const bool ok8A = CheckBoundsAndSig(base, imageSize, kRvaUavTok8A, kSigUavTok8A, sizeof(kSigUavTok8A));
    // kSigComputeEnd7D bytes 16..19 are an E8 rel32 call target that shifts across builds; verify prefix [0..15] + tail [20..27].
    const uint32_t rva7D = Grva(kRvaComputeEnd7D);
    const bool ok7D = rva7D != 0 && static_cast<size_t>(rva7D) + sizeof(kSigComputeEnd7D) <= imageSize &&
                      memcmp(base + rva7D, kSigComputeEnd7D, 16) == 0 &&
                      memcmp(base + rva7D + 20, kSigComputeEnd7D + 20, sizeof(kSigComputeEnd7D) - 20) == 0;
    if (!ok8A && !ok7D) {
        DLOG("DXB: UavBatch signature mismatch at +0x%X and +0x%X - skipped", kRvaUavTok8A, kRvaComputeEnd7D);
        return false;
    }

    int installed = 0;
    if (ok8A) {
        if (InstallPrologueHook(reinterpret_cast<uintptr_t>(base + Grva(kRvaUavTok8A)), 8,
                                reinterpret_cast<const void*>(&HookSynTokUavBarrier),
                                reinterpret_cast<void**>(&g_origUavTok8A), false)) {
            ++installed;
        } else {
            DLOG("DXB: UavBatch failed to hook SynTokUavBarrier (+0x%X)", kRvaUavTok8A);
        }
    }
    if (ok7D) {
        if (InstallPrologueHook(reinterpret_cast<uintptr_t>(base + Grva(kRvaComputeEnd7D)), 6,
                                reinterpret_cast<const void*>(&HookSynTokComputeEnd),
                                reinterpret_cast<void**>(&g_origComputeEnd7D), false)) {
            ++installed;
        } else {
            DLOG("DXB: UavBatch failed to hook SynTokComputeEnd (+0x%X)", kRvaComputeEnd7D);
        }
    }

    if (installed > 0) {
        DLOG("DXB: UavBatch installed (%d/2 hooks: SynTokUavBarrier +0x%X, SynTokComputeEnd +0x%X)",
             installed, kRvaUavTok8A, kRvaComputeEnd7D);
        return true;
    }
    return false;
}

size_t ResolveImageSize(const uint8_t* base, size_t imageSize) {
    if (imageSize > 0) return imageSize;
    if (!base) return 0;
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    if (dos->e_magic != IMAGE_DOS_SIGNATURE) return 0;
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(base + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE) return 0;
    return static_cast<size_t>(nt->OptionalHeader.SizeOfImage);
}

inline uint64_t ReadAtomic64(volatile LONG64& v) {
    return static_cast<uint64_t>(InterlockedOr64(&v, 0));
}

}  // namespace

Config Config::FromMask(int raw) {
    Config c{};
    if (raw <= 0) return c;
    const uint32_t mask = (raw == 1) ? kAllSafeMask : (static_cast<uint32_t>(raw) & kAllSafeMask);
    c.clearState = (mask & kBitClearState) != 0;
    c.clearBatch = (mask & kBitClearBatch) != 0;
    c.copyBatch  = (mask & kBitCopyBatch)  != 0;
    c.rtBatch    = (mask & kBitRtBatch)    != 0;
    c.uavBatch   = (mask & kBitUavBatch)   != 0;
    return c;
}

Config Config::FromIni(const wchar_t* iniPath) {
    Config c{};
    if (!iniPath) return c;
    const int raw = static_cast<int>(patchdef::SecIniInt(L"Patches", L"DXB", 1, iniPath));
    c = FromMask(raw);

    auto applyOverride = [iniPath](const wchar_t* key, bool& field) {
        const int v = static_cast<int>(GetPrivateProfileIntW(L"Tuning", key, -1, iniPath));
        if (v == 0) field = false;
        else if (v > 0) field = true;
    };
    applyOverride(L"DXB_ClearState", c.clearState);
    applyOverride(L"DXB_ClearBatch", c.clearBatch);
    applyOverride(L"DXB_CopyBatch",  c.copyBatch);
    applyOverride(L"DXB_RtBatch",    c.rtBatch);
    applyOverride(L"DXB_UavBatch",   c.uavBatch);
    return c;
}

void Init(const Config& cfg, LogFn log) {
    g_cfg = cfg;
    g_log = log;
}

void Apply(uint8_t* base, size_t imageSize) {
    if (g_applied) return;
    g_applied = true;

    if (!g_cfg.AnyEnabled() || !base) return;

    const size_t imgSz = ResolveImageSize(base, imageSize);
    if (imgSz == 0) {
        DLOG("DXB: invalid imageSize (0) - skipped");
        return;
    }

    const uintptr_t lo = reinterpret_cast<uintptr_t>(base);
    g_page = AllocNear(lo, lo + imgSz, 4096u);
    if (!g_page) {
        DLOG("DXB: could not allocate executable page within 2 GB of image - skipped");
        return;
    }
    memset(g_page, 0xCC, 4096u);
    g_pageOff = 0;

    uint32_t mask = 0;
    if (g_cfg.clearState && InstallClearState(base, imgSz)) mask |= kBitClearState;
    if (g_cfg.clearBatch && InstallClearBatch(base, imgSz)) mask |= kBitClearBatch;
    if (g_cfg.copyBatch  && InstallCopyBatch(base, imgSz))  mask |= kBitCopyBatch;
    if (g_cfg.rtBatch    && InstallRtBatch(base, imgSz))    mask |= kBitRtBatch;
    if (g_cfg.uavBatch   && InstallUavBatch(base, imgSz))   mask |= kBitUavBatch;

    g_activeMask = mask;
    DLOG("DXB: active mask 0x%02X (requested 0x%02X: ClearState=%d ClearBatch=%d CopyBatch=%d RtBatch=%d UavBatch=%d)",
         mask, g_cfg.ToMask(),
         (mask & kBitClearState) ? 1 : 0,
         (mask & kBitClearBatch) ? 1 : 0,
         (mask & kBitCopyBatch)  ? 1 : 0,
         (mask & kBitRtBatch)    ? 1 : 0,
         (mask & kBitUavBatch)   ? 1 : 0);
}

Stats GetStats() {
    Stats s{};
    s.clearStateSkipped  = ReadAtomic64(g_counters.clearStateSkipped);
    s.clearBatchCalls    = ReadAtomic64(g_counters.clearBatchCalls);
    s.clearBarriersSaved = ReadAtomic64(g_counters.clearBarriersSaved);
    s.copyBatchCalls     = ReadAtomic64(g_counters.copyBatchCalls);
    s.copyItemsTotal     = ReadAtomic64(g_counters.copyItemsTotal);
    s.copyBarriersSaved  = ReadAtomic64(g_counters.copyBarriersSaved);
    s.rtBatchCalls       = ReadAtomic64(g_counters.rtBatchCalls);
    s.rtBarriersSaved    = ReadAtomic64(g_counters.rtBarriersSaved);
    s.uavBatchCalls      = ReadAtomic64(g_counters.uavBatchCalls);
    s.uavBarriersSaved   = ReadAtomic64(g_counters.uavBarriersSaved);
    return s;
}

uint32_t ActiveMask() {
    return g_activeMask;
}

void LogStats() {
    if (g_activeMask == 0 || !g_log) return;
    const Stats s = GetStats();
    const uint64_t totalSaved = s.clearBarriersSaved + s.copyBarriersSaved + s.rtBarriersSaved + s.uavBarriersSaved;
    DLOG("DXB stats (mask=0x%02X): ClearStateSkipped=%llu | ClearBatch=%llu (saved %llu) | CopyBatch=%llu (%llu items, saved %llu) | RtBatch=%llu (saved %llu) | UavBatch=%llu (saved %llu) | TotalBarriersSaved=%llu",
         g_activeMask,
         static_cast<unsigned long long>(s.clearStateSkipped),
         static_cast<unsigned long long>(s.clearBatchCalls),
         static_cast<unsigned long long>(s.clearBarriersSaved),
         static_cast<unsigned long long>(s.copyBatchCalls),
         static_cast<unsigned long long>(s.copyItemsTotal),
         static_cast<unsigned long long>(s.copyBarriersSaved),
         static_cast<unsigned long long>(s.rtBatchCalls),
         static_cast<unsigned long long>(s.rtBarriersSaved),
         static_cast<unsigned long long>(s.uavBatchCalls),
         static_cast<unsigned long long>(s.uavBarriersSaved),
         static_cast<unsigned long long>(totalSaved));
}

}  // namespace dxb
