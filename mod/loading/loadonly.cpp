// loadonly.cpp - LO loads-only gating of GF / W6 / RWb on the 58A level-load window. See loadonly.h.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "../shared/gamerva.h"
#include "../shared/older_layout.h"
#include "../shared/codepatch.h"
#include <intrin.h>

#include <cstdint>
#include <cstring>

#include "loadonly.h"
#include "../shared/pattern_skip.h"  // #163749: report line when a byte check turns a feature off

namespace loadonly {
namespace {

constexpr uint32_t kGameMainPtr = 0x4759910;
inline uint32_t OffGm58A() { return gamerva::IsDlc2() ? 0x592u : 0x58Au; }
const char* const kAnyBuildLoadOnly[] = {"loadonly.cpp", nullptr};
// Before 3.00.01: the game's own code has to say that the field is there (shared/older_layout.h).
constexpr gamerva::FieldAt kFields[] = {
    {0x10FD6FE, 45, 4, 0x58A},  // what stops the world: cmp byte [G+58Ah], 0 (the fifth of its flags)
};
constexpr uint32_t kRwbSite = 0x1A3146A;  // ResStateWaitSwap cold spin: mov edx,[rbp+3A8h] (the RWb site, patches.json RWb)
constexpr uint32_t kRwbBack = 0x1A31470;  // mov rcx,rbp; call JobWakeOneInPool 48B9C; inc ebx; test bl,bl; jne 1A31486; ...
constexpr uint32_t kRwbSkip = 0x1A31486;  // after `xor ecx,ecx; call [Sleep]`
constexpr uint32_t kWakeFn = 0x48B9C;
// The 22 original bytes at 1A3146A (patches.json RWb orig) + the Sleep(0) call that follows (FF 15 -> KERNEL32!Sleep).
constexpr uint8_t kRwbOrig[22] = {0x8B, 0x95, 0xA8, 0x03, 0x00, 0x00, 0x48, 0x8B, 0xCD, 0xE8, 0x24,
                                  0x77, 0x61, 0xFE, 0xFF, 0xC3, 0x84, 0xDB, 0x75, 0x08, 0x33, 0xC9};

// Cave (72 + 4 bytes). BACK/SKIP absolute qwords are filled at install; the word lives at +48h.
// tests\test_patterns.py parses this array and simulates both paths against the stock and RWb byte sequences.
constexpr uint8_t kRwbCave[0x4C] = {
    /* 00 */ 0x83, 0x3D, 0x41, 0x00, 0x00, 0x00, 0x00,  // cmp dword [rip+41h],0   -> word at +48h
    /* 07 */ 0x75, 0x14,                                // jne +14h -> 1Dh (RWb order)
    /* 09 */ 0x8B, 0x95, 0xA8, 0x03, 0x00, 0x00,        // mov edx,[rbp+3A8h]       (stock order)
    /* 0F */ 0xFF, 0x25, 0x00, 0x00, 0x00, 0x00,        // jmp [rip+0] -> BACK
    /* 15 */ 0, 0, 0, 0, 0, 0, 0, 0,                    //   BACK qword
    /* 1D */ 0xFF, 0xC3,                                // inc ebx
    /* 1F */ 0x84, 0xDB,                                // test bl,bl
    /* 21 */ 0x75, 0x16,                                // jne +16h -> 39h (skip wake + Sleep(0))
    /* 23 */ 0xFF, 0xCB,                                // dec ebx (the stock tail increments it again)
    /* 25 */ 0x8B, 0x95, 0xA8, 0x03, 0x00, 0x00,        // mov edx,[rbp+3A8h]
    /* 2B */ 0xFF, 0x25, 0x00, 0x00, 0x00, 0x00,        // jmp [rip+0] -> BACK
    /* 31 */ 0, 0, 0, 0, 0, 0, 0, 0,                    //   BACK qword
    /* 39 */ 0xFF, 0x25, 0x00, 0x00, 0x00, 0x00,        // jmp [rip+0] -> SKIP
    /* 3F */ 0, 0, 0, 0, 0, 0, 0, 0,                    //   SKIP qword
    /* 47 */ 0xCC,
    /* 48 */ 0, 0, 0, 0};                               // word (0 stock, 1 RWb)
constexpr size_t kBack1 = 0x15, kBack2 = 0x31, kSkipQ = 0x3F, kWord = 0x48;

void (*g_log)(const char*, ...) = nullptr;
uintptr_t g_base = 0;
volatile uint32_t* g_words[3] = {nullptr, nullptr, nullptr};  // GF, W6, RWb

bool SafeRead(uintptr_t a, void* out, size_t n) {
    if (a < 0x10000) return false;
    __try {
        memcpy(out, (const void*)a, n);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
// AllocNear (F1, fixed 4096-byte block = AllocNear(lo, hi, 4096)), FrozenWriteBytes: mod/shared/codepatch.h (rewrite M6).
// The 6 patched bytes are one instruction. In 3.00.x they cross a 16-byte line, so no single interlocked write can change them:
// FrozenWriteBytes.

// 0 ok, else a reason string index: 1 bytes differ, 2 no page, 3 write failed.
int WriteRwb(bool on) {
    const uint32_t siteRva = Grva(kRwbSite), backRva = Grva(kRwbBack), skipRva = Grva(kRwbSkip), wakeRva = Grva(kWakeFn);
    if (!siteRva || !backRva || !skipRva || !wakeRva) return 1;
    uint8_t* p = (uint8_t*)(g_base + siteRva);
    // Mask E8 rel32 at [+10..+13] (verified via Grva(kWakeFn) below).
    if (memcmp(p, kRwbOrig, 10) != 0 || memcmp(p + 14, kRwbOrig + 14, sizeof(kRwbOrig) - 14) != 0) return 1;
    int32_t rel;
    memcpy(&rel, p + 10, 4);
    if ((uintptr_t)(p + 14 + rel) != g_base + wakeRva) return 1;
    const uint8_t* s = p + 22;  // FF 15 [Sleep] at 1A31480 (the import itself is checked offline)
    if (s[0] != 0xFF || s[1] != 0x15) return 1;
    const auto* dos = (const IMAGE_DOS_HEADER*)g_base;
    const auto* nt = (const IMAGE_NT_HEADERS64*)(g_base + dos->e_lfanew);
    uint8_t* c = codepatch::AllocNear(g_base, g_base + nt->OptionalHeader.SizeOfImage, 4096);
    if (!c) return 2;
    memcpy(c, kRwbCave, sizeof(kRwbCave));
    const uint64_t back = g_base + backRva, skip = g_base + skipRva;
    memcpy(c + kBack1, &back, 8);
    memcpy(c + kBack2, &back, 8);
    memcpy(c + kSkipQ, &skip, 8);
    volatile uint32_t* w = reinterpret_cast<volatile uint32_t*>(c + kWord);
    *w = on ? 1u : 0u;
    FlushInstructionCache(GetCurrentProcess(), c, sizeof(kRwbCave));
    const intptr_t d = (intptr_t)c - (intptr_t)(p + 5);
    if (d < INT32_MIN || d > INT32_MAX) return 2;
    uint8_t nb[6] = {0xE9, 0, 0, 0, 0, 0x90};
    const int32_t r = (int32_t)d;
    memcpy(nb + 1, &r, 4);
    if (!codepatch::FrozenWriteBytes(p, nb, 6)) return 3;
    g_words[2] = w;
    return 0;
}

DWORD WINAPI Gate(void*) {
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_ABOVE_NORMAL);
    bool on = false;
    int n = 0;
    uint32_t saved[3] = {0, 0, 0};
    LARGE_INTEGER fq, t0, t1;
    QueryPerformanceFrequency(&fq);
    t0.QuadPart = 0;
    for (;;) {
        Sleep(10);
        uintptr_t gm = 0;
        uint8_t f = 0;
        if (!SafeRead(g_base + Grva(kGameMainPtr), &gm, sizeof(gm)) || !gm || !SafeRead(gm + OffGm58A(), &f, 1)) continue;
        if (f && !on) {
            on = true;
            ++n;
            for (int i = 0; i < 3; ++i)
                if (g_words[i]) {
                    saved[i] = *g_words[i];
                    *g_words[i] = 1;
                }
            QueryPerformanceCounter(&t0);
            g_log("LO: on at 58A set #%d (GF %s, W6 %s, RWb %s were %u/%u/%u)", n, g_words[0] ? "1" : "-", g_words[1] ? "1" : "-",
                  g_words[2] ? "1" : "-", saved[0], saved[1], saved[2]);
        } else if (!f && on) {
            on = false;
            for (int i = 0; i < 3; ++i)
                if (g_words[i]) *g_words[i] = saved[i];
            QueryPerformanceCounter(&t1);
            g_log("LO: off at 58A clear #%d (+%.1f s), restored GF %u W6 %u RWb %u", n,
                  (double)(t1.QuadPart - t0.QuadPart) / (double)fq.QuadPart, saved[0], saved[1], saved[2]);
        }
    }
}

}  // namespace

bool InstallRwb(uintptr_t base, bool on, void (*log)(const char*, ...)) {
    g_base = base;
    const int r = WriteRwb(on);
    if (r) log("RWb: switchable cave not installed (%s) - RWb stays stock", r == 1 ? "bytes differ" : r == 2 ? "no page" : "the bytes could not be written");
    if (r == 1) PSkip_Off("EngineFix", "RWb", "RWb");  // #163749: bytes differ only
    return r == 0;
}

bool Start(const StartInfo& info) {
    g_log = info.log;
    g_base = info.base;
    if (!g_log || !g_base) return false;
    // #anybuild: any exe whose LO addresses are all found by byte pattern (the RWb cave below byte-checks its site)
    const char* why = nullptr;
    if (!gamerva::LayoutOk(info.base, info.knownBuild, kAnyBuildLoadOnly, kFields, sizeof kFields / sizeof kFields[0], &why)) {
        g_log("LO: not started on this game build - %s", why);
        PSkip_UnknownBuild("EngineFix", "LoadOnlyCpuFixes", "LoadOnlyCpuFixes");  // #169438
        return false;
    }
    if (!info.knownBuild) g_log("LO: other game build - game addresses found by pattern");
    g_words[0] = info.gf;
    g_words[1] = info.w6;
    InstallRwb(g_base, info.rwbUser != 0, g_log);
    if (!g_words[0] && !g_words[1] && !g_words[2]) {
        g_log("LO: nothing to gate (GF, W6 and RWb all unavailable)");
        return false;
    }
    HANDLE th = CreateThread(nullptr, 0, &Gate, nullptr, 0, nullptr);
    if (!th) return false;
    CloseHandle(th);
    g_log("LO: loads-only gating on: %s%s%s at G+58Ah; outside loads GF %u W6 %u RWb %u (the user's setting)", g_words[0] ? "GF " : "",
          g_words[1] ? "W6 " : "", g_words[2] ? "RWb" : "", g_words[0] ? *g_words[0] : 0u, g_words[1] ? *g_words[1] : 0u,
          g_words[2] ? *g_words[2] : 0u);
    return true;
}

}  // namespace loadonly
