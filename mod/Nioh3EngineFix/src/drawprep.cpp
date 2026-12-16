// drawprep.cpp - DQ (main-loop retry quantum), P1E7 (texture-loop prefetch), W1B (glyph padding clear store) and RPA
// (RenderParamsAssign range copy), all default off. See drawprep.h.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "patch_defaults.h"
#include "gamerva.h"
#include <tlhelp32.h>

#include <cstdint>
#include <cstdio>
#include <cstring>

#include "drawprep.h"
#include "../../shared/pattern_skip.h"  // #163749: report line when a byte check turns a feature off

extern "C" {
void caveDq();
void caveP1e7();
void caveW1b();
void caveRpa();
extern volatile uint32_t dp_dq_enable, dp_p1e7_enable, dp_dq_early;
extern float dp_dq_quantum;
extern uint64_t dp_dq_loop, dp_dq_exit, dp_p1e7_resume;
extern volatile uint32_t dp_w1b_enable, dp_w1b_w1, dp_rpa_enable;  // 1.7.42
extern uint64_t dp_w1b_resume, dp_rpa_resume;
}

namespace drawprep {
namespace {

// ---- v2.02 (patches.json sites DQ / P1E7 + deps, verified by tests\test_patterns.py) ----
// DQ: 1A74C45 `comiss xmm6,xmm0; ja 1A74BD0`, then 1A74C4A `jmp 1A744F1`
constexpr uint32_t kDqSite = 0x1A74C45, kDqLoop = 0x1A74BD0, kDqExit = 0x1A74C4A;
const uint8_t kDqOrig[] = {0x0F, 0x2F, 0xF0, 0x77, 0x86};
// xmm6 = [3BD4688] (0.001f), loaded once before the loop; the only reader of xmm6 is the site
const uint8_t kDqXmm6[] = {0xF3, 0x0F, 0x10, 0x35, 0x9C, 0x01, 0x16, 0x02};
constexpr uint32_t kDqXmm6Rva = 0x1A744E4;
// loop head up to (excluding) the QPC call 1A74BDA, which DS may have re-pointed: cmp byte [rdx+12h],0; je; lea rcx,[rbp-60h]
const uint8_t kDqHead[] = {0x80, 0x7A, 0x12, 0x00, 0x74, 0x10, 0x48, 0x8D, 0x4D, 0xA0};
// after the QPC call up to the site: (now - start) / [timer+18h] in xmm0 (xmm1 = freq), unchanged
const uint8_t kDqBody[] = {0x48, 0x8B, 0x4D, 0xA0, 0xEB, 0x08, 0xE8, 0xB1, 0xEB, 0x16, 0xFF, 0x48, 0x63, 0xC8, 0x48, 0x2B, 0xCB, 0x0F,
                           0x57, 0xC0, 0x78, 0x07, 0xF3, 0x48, 0x0F, 0x2A, 0xC1, 0xEB, 0x15, 0x48, 0x8B, 0xC1, 0x83, 0xE1, 0x01, 0x48,
                           0xD1, 0xE8, 0x48, 0x0B, 0xC1, 0xF3, 0x48, 0x0F, 0x2A, 0xC0, 0xF3, 0x0F, 0x58, 0xC0, 0x48, 0x8B, 0x15, 0x67,
                           0x5B, 0xB4, 0x02, 0x0F, 0x57, 0xC9, 0x48, 0x8B, 0x4A, 0x18, 0x48, 0x85, 0xC9, 0x78, 0x07, 0xF3, 0x48, 0x0F,
                           0x2A, 0xC9, 0xEB, 0x15, 0x48, 0x8B, 0xC1, 0x83, 0xE1, 0x01, 0x48, 0xD1, 0xE8, 0x48, 0x0B, 0xC1, 0xF3, 0x48,
                           0x0F, 0x2A, 0xC8, 0xF3, 0x0F, 0x58, 0xC9, 0xF3, 0x0F, 0x5E, 0xC1};
constexpr uint32_t kDqBodyRva = 0x1A74BE0;
const uint8_t kDqTail[] = {0xE9, 0xA2, 0xF8, 0xFF, 0xFF};  // 1A74C4A jmp 1A744F1
// P1E7 (DLC2): 1C330A `mov rax,[r14+rsi]; test rax,rax` (7B) in texture loop 1C3304..1C335F; resume 1C3311 `je 1C3355`
constexpr uint32_t kPfSite = 0x1E72C6, kPfResume = 0x1E72CD;
const uint8_t kPfOrig[] = {0x49, 0x8B, 0x04, 0x36, 0x48, 0x85, 0xC0};
// DLC2 loop head 1C3304 `cmp edi,[r14+18h]; jge 1C3355` + site + body 1C3311..1C335F (r14 = group, rsi stride 8, edi = k)
const uint8_t kPfLoop[] = {0x41, 0x3B, 0x7E, 0x18, 0x7D, 0x4B, 0x49, 0x8B, 0x04, 0x36, 0x48, 0x85, 0xC0, 0x74, 0x42, 0x48, 0x8B, 0x48,
                           0x68, 0x48, 0x85, 0xC9, 0x74, 0x39, 0x4C, 0x8B, 0x05, 0x7D, 0x8A, 0x72, 0x04, 0x48, 0x81, 0xC1, 0x08, 0x01,
                           0x00, 0x00, 0x49, 0x8D, 0x90, 0xE0, 0x74, 0x00, 0x00, 0x4D, 0x8B, 0x80, 0xB0, 0x6E, 0x00, 0x00, 0xE8, 0x77,
                           0x78, 0xEC, 0xFF, 0x49, 0x8B, 0x0C, 0x36, 0xBA, 0xFF, 0x00, 0x00, 0x00, 0x41, 0xB8, 0x10, 0x00, 0x00, 0x00,
                           0x48, 0x8B, 0x49, 0x68, 0xE8, 0x27, 0x7A, 0xEC, 0xFF, 0xFF, 0xC7, 0x48, 0x83, 0xC6, 0x08, 0x4D, 0x2B, 0xFD,
                           0x75, 0xA0};
constexpr uint32_t kPfLoopRva = 0x1E72C0;
// #194914: site and resume are taken from the byte-checked loop head (kPfLoop holds the site bytes at +6 and `je`
// at +0Dh), never from their own lookups - on another build two lookups can disagree or miss (Grva 0 = the PE header).
static_assert(kPfSite - kPfLoopRva == 6 && kPfResume - kPfLoopRva == 0x0D, "P1E7 site / resume offsets in kPfLoop");
// W1B (1.7.42): 61BAC..61BC1 glyph padding clear loop of 61B1C (W1's in-place site); the site holds the original or W1's
// bytes at install. The rest of 61B1C must be v2.02 (FNV-1a of the head and the tail; patches.json deps W1B).
constexpr uint32_t kW1bSite = 0x61BAC, kW1bResume = 0x61BC2;
const uint8_t kW1bOrig[] = {0x33, 0xC9, 0x41, 0x0F, 0xB6, 0x06, 0x41, 0x03, 0xC7, 0x03, 0xC1,
                            0xFF, 0xC1, 0x83, 0x24, 0x83, 0x00, 0x41, 0x3B, 0xCF, 0x72, 0xEC};
const uint8_t kW1bW1[] = {0x41, 0x0F, 0xB6, 0x06, 0x41, 0x03, 0xC7, 0x48, 0x8D, 0x3C, 0x83,
                          0x44, 0x89, 0xF9, 0x31, 0xC0, 0xF3, 0xAB, 0x0F, 0x1F, 0x40, 0x00};  // patches.json W1 "new"
constexpr uint32_t kW1bHeadRva = 0x61B1C, kW1bHeadLen = 0x90, kW1bHeadFnv = 0xCC1B26E1;
constexpr uint32_t kW1bTailRva = 0x61BC2, kW1bTailLen = 0xD5, kW1bTailFnv = 0xE0B951F3;
static_assert(kW1bResume == kW1bSite + 22 && kW1bTailRva == kW1bResume, "W1B resume = the 22-byte site's end = the hashed tail");
// RPA (1.7.42, DLC2): RenderParamsAssign 283AB0 entry `mov [rsp+8],rbx`; resume 283AB5. The copy ranges in the cave were
// derived from 283930..28AE4A (helpers + the function), so that whole range must match DLC2 (FNV-1a, patches.json deps RPA).
constexpr uint32_t kRpaSite = 0x247950, kRpaResume = 0x247955;
const uint8_t kRpaOrig[] = {0x48, 0x89, 0x5C, 0x24, 0x08};
constexpr uint32_t kRpaCodeRva = 0x2477D4, kRpaCodeLen = 0x751A, kRpaCodeFnv = 0x2BA3FD0D;
constexpr uint32_t kRpaSiteOff = 0x180;  // 0x283AB0 - 0x283930 on DLC2
static_assert(kRpaResume == kRpaSite + sizeof(kRpaOrig) && kRpaSiteOff + 5 <= kRpaCodeLen,
              "RPA resume = the checked 5-byte site's end, inside the hashed range");

void (*g_log)(const char*, ...) = nullptr;
uint8_t* g_page = nullptr;  // near trampolines: +0 caveDq, +10h caveP1e7, +20h caveW1b, +30h caveRpa (jmp [rip]; dq target)
bool g_dq = false, g_pf = false, g_w1b = false, g_rpa = false;
int g_dqUs = 200;

uint8_t* AllocIn(uintptr_t from, uintptr_t to, size_t size) {
    SYSTEM_INFO si;
    GetSystemInfo(&si);
    const uintptr_t g = si.dwAllocationGranularity;
    MEMORY_BASIC_INFORMATION mbi;
    for (uintptr_t a = (from + g - 1) & ~(g - 1); a < to;) {
        if (!VirtualQuery((void*)a, &mbi, sizeof(mbi))) break;
        const uintptr_t rb = (uintptr_t)mbi.BaseAddress, re = rb + mbi.RegionSize;
        if (mbi.State == MEM_FREE) {
            const uintptr_t c = (rb + g - 1) & ~(g - 1);
            if (c >= from && c + size <= re && c + size <= to)
                if (void* p = VirtualAlloc((void*)c, size, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE)) return (uint8_t*)p;
        }
        if (re <= a) break;
        a = re;
    }
    return nullptr;
}
uint8_t* AllocNear(uintptr_t lo, uintptr_t hi, size_t size) {
    const uintptr_t reach = 0x7FF00000ull - (hi - lo);
    if (uint8_t* p = AllocIn(hi, hi + reach, size)) return p;
    return AllocIn(lo > reach + 0x10000 ? lo - reach : 0x10000, lo, size);
}

struct Write {
    uint8_t* at;
    uint8_t bytes[24];
    unsigned len;
};
// One Write per drawprep group (DQ, P1E7, W1B, RPA). FrozenWrite's saved-protection array is sized from this constant:
// 1.7.42 grew Start's Write array to 4 while FrozenWrite kept `DWORD oldProt[2]`, so with three or four groups on
// VirtualProtect wrote past it into the spilled `w` pointer ([rsp+38h] in the 1.7.42 build); the clash check then read
// through that garbage pointer while every game thread was suspended: access violation in the frozen section = boot hang,
// no window, 0 CPU (run8 Block A, all four groups on). tests\test_patterns.py checks the sizes.
constexpr int kMaxWrites = 4;

// Same scheme as dllmain.cpp ApplyBatch: all other threads suspended, none stopped strictly inside a site (a thread at
// a site's first byte is at an instruction boundary in both encodings). No heap / CRT use while threads are suspended.
bool FrozenWrite(Write* w, int n) {
    if (n < 0 || n > kMaxWrites) return false;
    DWORD oldProt[kMaxWrites] = {};
    for (int i = 0; i < n; ++i)
        if (!VirtualProtect(w[i].at, w[i].len, PAGE_EXECUTE_READWRITE, &oldProt[i])) {
            for (int j = 0; j < i; ++j) { DWORD t; VirtualProtect(w[j].at, w[j].len, oldProt[j], &t); }
            return false;
        }
    const DWORD self = GetCurrentThreadId(), pid = GetCurrentProcessId();
    constexpr int kMaxT = 1024;
    static DWORD tids[kMaxT];
    static HANDLE hs[kMaxT];
    static bool sus[kMaxT];
    bool written = false;
    for (int attempt = 0; attempt < 200 && !written; ++attempt) {
        int nt = 0;
        HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
        if (snap != INVALID_HANDLE_VALUE) {
            THREADENTRY32 te{};
            te.dwSize = sizeof(te);
            for (BOOL ok = Thread32First(snap, &te); ok && nt < kMaxT; ok = Thread32Next(snap, &te))
                if (te.th32OwnerProcessID == pid && te.th32ThreadID != self) tids[nt++] = te.th32ThreadID;
            CloseHandle(snap);
        }
        int nh = 0;
        for (int i = 0; i < nt; ++i)
            if (HANDLE h = OpenThread(THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT | THREAD_QUERY_INFORMATION, FALSE, tids[i])) hs[nh++] = h;
        // ---- frozen section ----
        for (int i = 0; i < nh; ++i) sus[i] = SuspendThread(hs[i]) != (DWORD)-1;
        bool clash = false;
        for (int i = 0; i < nh && !clash; ++i) {
            if (!sus[i]) continue;
            CONTEXT ctx{};
            ctx.ContextFlags = CONTEXT_CONTROL;
            if (!GetThreadContext(hs[i], &ctx)) continue;
            for (int k = 0; k < n; ++k)
                if (ctx.Rip > (uintptr_t)w[k].at && ctx.Rip < (uintptr_t)w[k].at + w[k].len) { clash = true; break; }
        }
        if (!clash) {
            for (int k = 0; k < n; ++k) memcpy(w[k].at, w[k].bytes, w[k].len);
            FlushInstructionCache(GetCurrentProcess(), nullptr, 0);
            written = true;
        }
        for (int i = 0; i < nh; ++i)
            if (sus[i]) ResumeThread(hs[i]);
        // ---- end frozen section ----
        for (int i = 0; i < nh; ++i) CloseHandle(hs[i]);
        if (!written) Sleep(1 + attempt % 4);
    }
    for (int i = 0; i < n; ++i) { DWORD t; VirtualProtect(w[i].at, w[i].len, oldProt[i], &t); }
    if (!written) return false;
    for (int i = 0; i < n; ++i)
        if (memcmp(w[i].at, w[i].bytes, w[i].len) != 0) return false;
    return true;
}

// #194914: Grva() 0 (pattern missing / not unique on another build) is a mismatch, never a compare against the PE header
bool Same(uintptr_t base, uint32_t rva, const uint8_t* b, size_t n) {
    return Grva(rva) && memcmp((const void*)(base + Grva(rva)), b, n) == 0;
}

// E9 rel32 from `site` to the trampoline at `tr`, padded to `len` with one multi-byte NOP.
bool JmpBytes(Write& w, uint8_t* site, const uint8_t* tr, unsigned len) {
    const intptr_t d = (intptr_t)tr - (intptr_t)(site + 5);
    if (d < INT32_MIN || d > INT32_MAX) return false;
    w.at = site;
    w.len = len;
    w.bytes[0] = 0xE9;
    const int32_t r = (int32_t)d;
    memcpy(w.bytes + 1, &r, 4);
    static const uint8_t nop2[] = {0x66, 0x90};
    static const uint8_t nop6[] = {0x66, 0x0F, 0x1F, 0x44, 0x00, 0x00};
    if (len == 5) return true;
    if (len == 7) { memcpy(w.bytes + 5, nop2, 2); return true; }
    if (len == 11) { memcpy(w.bytes + 5, nop6, 6); return true; }
    if (len == 22) { memset(w.bytes + 5, 0xCC, 17); return true; }  // W1B: never executed (the cave resumes after the site)
    return false;
}

void Tramp(uint8_t* at, void (*cave)()) {
    static const uint8_t jmpRip[] = {0xFF, 0x25, 0x00, 0x00, 0x00, 0x00};  // jmp qword [rip+0]
    memcpy(at, jmpRip, sizeof(jmpRip));
    const uint64_t t = (uint64_t)(uintptr_t)cave;
    memcpy(at + 6, &t, 8);
}

int Key(const wchar_t* sec, const wchar_t* k, int def, const wchar_t* ini) { return (int)patchdef::SecIniInt(sec, k, def, ini); }

uint32_t Fnv1a(uintptr_t base, uint32_t rva, uint32_t n) {
    uint32_t h = 0x811C9DC5u;
    if (!Grva(rva)) return 0;  // #194914: not found = mismatch (every expected hash is nonzero), never a hash of the PE header
    const uint8_t* p = (const uint8_t*)(base + Grva(rva));
    for (uint32_t i = 0; i < n; ++i) h = (h ^ p[i]) * 0x01000193u;
    return h;
}

}  // namespace

int64_t DqQuantumUs() { return (g_dq && dp_dq_enable) ? g_dqUs : 0; }
volatile uint32_t* DqSwitch() { return g_dq ? &dp_dq_enable : nullptr; }
volatile uint32_t* P1e7Switch() { return g_pf ? &dp_p1e7_enable : nullptr; }
volatile uint32_t* W1bSwitch() { return g_w1b ? &dp_w1b_enable : nullptr; }
volatile uint32_t* RpaSwitch() { return g_rpa ? &dp_rpa_enable : nullptr; }

void StatusLine(char* buf, unsigned n) {
    if (!n) return;
    buf[0] = 0;
    if (!g_dq && !g_pf && !g_w1b && !g_rpa) return;
    snprintf(buf, n, "drawprep: DQ %s (%d us, %lu early retries), P1E7 %s, W1B %s, RPA %s", !g_dq ? "-" : dp_dq_enable ? "ON" : "off",
             g_dqUs, (unsigned long)dp_dq_early, !g_pf ? "-" : dp_p1e7_enable ? "ON" : "off", !g_w1b ? "-" : dp_w1b_enable ? "ON" : "off",
             !g_rpa ? "-" : dp_rpa_enable ? "ON" : "off");
}

void Start(const StartInfo& info) {
    g_log = info.log;
    if (!g_log || !info.iniPath || !info.base) return;
    const int dq = Key(L"Patches", L"DQ", 0, info.iniPath), pf = Key(L"Patches", L"P1E7", 1, info.iniPath);  // #170566 default 1 (human #170564)
    const int w1b = Key(L"Patches", L"W1B", 0, info.iniPath), rpa = Key(L"Patches", L"RPA", 0, info.iniPath);
    int us = Key(L"Tuning", L"DQ_QuantumUs", 200, info.iniPath);
    if (us < 50) us = 50;
    if (us > 1000) us = 1000;
    if (!dq && !pf && !w1b && !rpa) return;
    const uintptr_t b = info.base;
    bool wantDq = dq != 0, wantPf = pf != 0, wantW1b = w1b != 0, wantRpa = rpa != 0;
    // W1B: the site holds W1's bytes ([Patches] W1 = 1, the default, applied before this) or the original loop
    uint32_t w1bW1 = 0;
    if (wantW1b) {
        if (Same(b, kW1bSite, kW1bW1, sizeof(kW1bW1))) w1bW1 = 1;
        else if (!Same(b, kW1bSite, kW1bOrig, sizeof(kW1bOrig))) wantW1b = false;
        if (!wantW1b || Fnv1a(b, kW1bHeadRva, kW1bHeadLen) != kW1bHeadFnv || Fnv1a(b, kW1bTailRva, kW1bTailLen) != kW1bTailFnv ||
            !GrvaRel(kW1bTailRva, kW1bSite) || !GrvaRel(kW1bSite, kW1bHeadRva)) {
            g_log("W1B: glyph padding clear 61B1C differs from v2.02 (another mod?) - skipped");
            PSkip_Off("EngineFix", "W1B", "W1B");  // #163749
            wantW1b = false;
        }
    }
    if (wantRpa && (!Same(b, kRpaSite, kRpaOrig, sizeof(kRpaOrig)) || Fnv1a(b, kRpaCodeRva, kRpaCodeLen) != kRpaCodeFnv ||
                    !Grva(kRpaCodeRva) || Grva(kRpaSite) != Grva(kRpaCodeRva) + kRpaSiteOff)) {
        g_log("RPA: RenderParamsAssign 283930..28AE49 differs from DLC2 (another mod or a probe?) - skipped");
        PSkip_Off("EngineFix", "RPA", "RPA");  // #163749
        wantRpa = false;
    }
    auto dqXmm6Ok = [&]() -> bool {
        const uint32_t r = Grva(kDqXmm6Rva);
        return r != 0 && memcmp((const void*)(b + r), kDqXmm6, 4) == 0;  // bytes 4..7 are RIP disp32 to 0.001f
    };
    auto dqBodyOk = [&]() -> bool {
        const uint32_t r = Grva(kDqBodyRva);
        if (!r) return false;
        const uint8_t* p = (const uint8_t*)(b + r);
        // mask call rel32 (bytes 7..10) and mov rdx,[rip+timer] disp32 (bytes 53..56)
        return memcmp(p, kDqBody, 7) == 0 && memcmp(p + 11, kDqBody + 11, 42) == 0 &&
               memcmp(p + 57, kDqBody + 57, sizeof(kDqBody) - 57) == 0;
    };
    if (wantDq && !(Same(b, kDqSite, kDqOrig, sizeof(kDqOrig)) && dqXmm6Ok() &&
                    Same(b, kDqLoop, kDqHead, sizeof(kDqHead)) && dqBodyOk() &&
                    Same(b, kDqExit, kDqTail, sizeof(kDqTail)) && GrvaRel(kDqLoop, kDqSite) && GrvaRel(kDqExit, kDqSite) &&
                    GrvaRel(kDqXmm6Rva, kDqSite) && GrvaRel(kDqBodyRva, kDqSite))) {
        g_log("DQ: main-loop retry spin (1A74BD0..1A74C4F) differs from v2.02 (another mod?) - skipped");
        PSkip_Off("EngineFix", "DQ", "DQ");  // #163749
        wantDq = false;
    }
    if (wantPf && !Same(b, kPfLoopRva, kPfLoop, sizeof(kPfLoop))) {
        g_log("P1E7: texture loop of 1E7050 (1E72C0..1E732E) differs from v2.02 (another mod?) - skipped");
        PSkip_Off("EngineFix", "P1E7", "P1E7");  // #163749
        wantPf = false;
    }
    if (!wantDq && !wantPf && !wantW1b && !wantRpa) return;
    const auto* dos = (const IMAGE_DOS_HEADER*)b;
    const auto* nt = (const IMAGE_NT_HEADERS64*)(b + dos->e_lfanew);
    g_page = AllocNear(b, b + nt->OptionalHeader.SizeOfImage, 4096);
    if (!g_page) {
        g_log("DQ/P1E7/W1B/RPA: no executable page within 2 GB of the image - skipped");
        return;
    }
    Tramp(g_page, &caveDq);
    Tramp(g_page + 0x10, &caveP1e7);
    Tramp(g_page + 0x20, &caveW1b);
    Tramp(g_page + 0x30, &caveRpa);
    FlushInstructionCache(GetCurrentProcess(), g_page, 0x40);
    // #194914: every cave target below is a checked address (or a fixed v2.02 distance from one); only the wanted groups
    // get theirs (a group that is not installed never enters its cave). On v2.02 the values are the old b + RVA constants.
    const uintptr_t dqSite = b + Grva(kDqSite), pfSite = b + Grva(kPfLoopRva) + (kPfSite - kPfLoopRva);
    const uintptr_t w1bSite = b + Grva(kW1bSite), rpaSite = b + Grva(kRpaSite);
    if (wantDq) dp_dq_loop = b + Grva(kDqLoop), dp_dq_exit = b + Grva(kDqExit);
    if (wantPf) dp_p1e7_resume = pfSite + (kPfResume - kPfSite);
    if (wantW1b) dp_w1b_resume = w1bSite + (kW1bResume - kW1bSite);
    if (wantRpa) dp_rpa_resume = rpaSite + (kRpaResume - kRpaSite);
    dp_w1b_w1 = w1bW1;
    dp_dq_quantum = (float)us * 1e-6f;
    g_dqUs = us;
    dp_dq_enable = dq == 1 ? 1u : 0u;
    dp_p1e7_enable = pf == 1 ? 1u : 0u;
    dp_w1b_enable = w1b == 1 ? 1u : 0u;
    dp_rpa_enable = rpa == 1 ? 1u : 0u;
    Write w[kMaxWrites];
    int n = 0;
    bool ok = true;
    if (wantDq && !JmpBytes(w[n++], (uint8_t*)dqSite, g_page, 5)) ok = false;
    if (wantPf && !JmpBytes(w[n++], (uint8_t*)pfSite, g_page + 0x10, 7)) ok = false;
    if (wantW1b && !JmpBytes(w[n++], (uint8_t*)w1bSite, g_page + 0x20, 22)) ok = false;
    if (wantRpa && !JmpBytes(w[n++], (uint8_t*)rpaSite, g_page + 0x30, 5)) ok = false;
    if (!ok || !FrozenWrite(w, n)) {
        g_log("DQ/P1E7/W1B/RPA: site write failed (out of rel32 reach, or a thread kept sitting inside a site) - nothing installed");
        dp_dq_enable = dp_p1e7_enable = dp_w1b_enable = dp_rpa_enable = 0;
        return;
    }
    g_dq = wantDq;
    g_pf = wantPf;
    g_w1b = wantW1b;
    g_rpa = wantRpa;
    if (g_dq)
        g_log("DQ: main-loop retry quantum 1 ms -> %d us at 1A74C45 (switch %s)", us, dp_dq_enable ? "ON" : "off");
    if (g_pf) g_log("P1E7: texture-loop prefetch at 1E72C6 (switch %s)", dp_p1e7_enable ? "ON" : "off");
    if (g_w1b)
        g_log("W1B: glyph padding clear 61BAC -> plain stores (switch %s; off = %s)", dp_w1b_enable ? "ON" : "off",
              w1bW1 ? "W1 rep stosd" : "original read-modify-write loop");
    if (g_rpa) g_log("RPA: RenderParamsAssign 247950 -> 21 range copies (switch %s)", dp_rpa_enable ? "ON" : "off");
}

}  // namespace drawprep
