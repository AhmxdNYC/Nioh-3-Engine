// meshflags.cpp - C419 (see meshflags.h / meshflags_core.h).
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "../Nioh3EngineFix/src/patch_defaults.h"
#include "../shared/gamerva.h"
#include <intrin.h>
#include <tlhelp32.h>
#include "../shared/codepatch.h"

#include <cstdint>
#include <cstdio>
#include <cstring>

#include "meshflags.h"
#include "meshflags_core.h"
#include "../shared/pattern_skip.h"  // #163749: report line when a byte check turns a feature off

namespace meshflags {
namespace {

// ---- DLC2 (and v2.02): MeshletUpdateEntryFlags 419A8 (-> DLC2 9CA58..9CC45, 494 bytes, patches.json deps MA) and helper 4A5768 (-> DLC2 385C24..385C3C) ----
constexpr uint32_t kSite = 0x419A8, kResume = 0x419AD, kLen = 494;
constexpr uint32_t kFnvStock = 0x25DF1831u;     // DLC2 stock bytes (= the MA deps hash)
constexpr uint32_t kFnvMa = 0x897D1D13u;        // DLC2 stock + MA's 16 sites 9CA98..9CC2B ("new" bytes of patches.json MA2a..)
constexpr uint32_t kFnvStockV202 = 0xFD5C39B9u; // v2.02 stock bytes
constexpr uint32_t kFnvMaV202 = 0x188D0B5Bu;    // v2.02 stock + MA's 16 sites 419E8..41B7B
constexpr uint32_t kHelper = 0x4A5768, kHelperLen = 0x19, kFnvHelper = 0xAB285DDDu;
const uint8_t kProlog[] = {0x48, 0x89, 0x5C, 0x24, 0x08};  // mov [rsp+8],rbx
// #194914: the stock trampoline returns to the byte-checked site + 5, never to a second lookup of kResume (Grva 0 on another
// build = the PE header)
static_assert(kResume == kSite + sizeof(kProlog), "C419 resume = end of the relocated prologue");

void (*g_log)(const char*, ...) = nullptr;
uint8_t* g_page = nullptr;  // +0 jmp [rip] -> Hook ; +10h stock prologue + jmp 419AD (switch off)
bool g_on = false;
volatile uint32_t g_enable = 0;
Counters g_c;
using Fn = void (*)(uint8_t*);
Fn g_stock = nullptr;

uint32_t CasDword(volatile uint32_t* p, uint32_t expected, uint32_t desired) {
    return (uint32_t)_InterlockedCompareExchange((volatile long*)p, (long)desired, (long)expected);
}

// Entered by `jmp` from 419A8 (rsp as at a call), rcx = M; the only caller is 5B278's tail jmp from 5D214 (rax unused).
void Hook(uint8_t* M) {
    if (!g_enable) return g_stock(M);
    UpdateEntryFlags(M, g_c, &CasDword);
}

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
// #194914: Grva() 0 (pattern missing on another build) is a mismatch, never a compare / hash of the PE header
bool Same(uintptr_t base, uint32_t rva, const uint8_t* b, size_t n) {
    return Grva(rva) && memcmp((const void*)(base + Grva(rva)), b, n) == 0;
}

uint32_t Fnv1a(uintptr_t base, uint32_t rva, uint32_t n) {
    uint32_t h = 0x811C9DC5u;
    if (!Grva(rva)) return 0;  // every expected hash is nonzero
    const uint8_t* p = (const uint8_t*)(base + Grva(rva));
    for (uint32_t i = 0; i < n; ++i) h = (h ^ p[i]) * 0x01000193u;
    return h;
}

}  // namespace

volatile uint32_t* Switch() { return g_on ? &g_enable : nullptr; }

void StatusLine(char* buf, unsigned n) {
    if (!n) return;
    buf[0] = 0;
    if (!g_on) return;
    const Counters c = g_c;
    snprintf(buf, n, "C419 %s: calls %llu, active entries %llu, changed %llu (%.1f %%), unchanged (no locked op) %llu, CAS retries %llu",
             g_enable ? "ON" : "off", (unsigned long long)c.calls, (unsigned long long)c.active, (unsigned long long)c.writes,
             c.active ? 100.0 * (double)c.writes / (double)c.active : 0.0, (unsigned long long)(c.active - c.writes),
             (unsigned long long)c.retries);
}

void Start(const StartInfo& info) {
    g_log = info.log;
    if (!g_log || !info.iniPath || !info.base) return;
    const int key = (int)patchdef::SecIniInt(L"Patches", L"C419", 0, info.iniPath);
    if (key != 1 && key != 2) return;
    const uintptr_t b = info.base;
    const uint32_t h = Fnv1a(b, kSite, kLen);
    const bool isStock = (h == kFnvStock || h == kFnvStockV202);
    const bool isMa = (h == kFnvMa || h == kFnvMaV202);
    if ((!isStock && !isMa) || Fnv1a(b, kHelper, kHelperLen) != kFnvHelper || !Same(b, kSite, kProlog, sizeof(kProlog))) {
        g_log("C419: MeshletUpdateEntryFlags 419A8..41B95 / 4A5768 differ from DLC2/v2.02 (another mod or a probe?) - skipped");
        PSkip_Off("EngineFix", "C419", "C419");  // #163749
        return;
    }
    const auto* dos = (const IMAGE_DOS_HEADER*)b;
    const auto* nt = (const IMAGE_NT_HEADERS64*)(b + dos->e_lfanew);
    g_page = AllocNear(b, b + nt->OptionalHeader.SizeOfImage, 4096);
    if (!g_page) {
        g_log("C419: no executable page within 2 GB of the image - skipped");
        PSkip_Off("EngineFix", "C419 (no executable page near the image)", "C419");  // #169683
        return;
    }
    uint8_t* const site = (uint8_t*)(b + Grva(kSite));
    // +0: jmp qword [rip+0] ; dq Hook
    static const uint8_t jmpRip[] = {0xFF, 0x25, 0x00, 0x00, 0x00, 0x00};
    memcpy(g_page, jmpRip, sizeof(jmpRip));
    const uint64_t hk = (uint64_t)(uintptr_t)&Hook;
    memcpy(g_page + 6, &hk, 8);
    // +10h: the relocated stock prologue `mov [rsp+8],rbx` (position-independent) ; jmp 419AD
    uint8_t* const st = g_page + 0x10;
    memcpy(st, kProlog, sizeof(kProlog));
    const intptr_t dRes = (intptr_t)(site + sizeof(kProlog)) - (intptr_t)(st + 10);  // 419AD (#194914: from the checked site)
    const intptr_t dSite = (intptr_t)g_page - (intptr_t)(site + 5);
    if (dRes < INT32_MIN || dRes > INT32_MAX || dSite < INT32_MIN || dSite > INT32_MAX) {
        g_log("C419: trampoline out of rel32 reach - skipped");
        PSkip_Off("EngineFix", "C419 (trampoline out of rel32 reach)", "C419");  // #169683
        return;
    }
    st[5] = 0xE9;
    const int32_t r1 = (int32_t)dRes;
    memcpy(st + 6, &r1, 4);
    FlushInstructionCache(GetCurrentProcess(), g_page, 0x20);
    g_stock = (Fn)(void*)st;
    g_enable = key == 1 ? 1u : 0u;
    Write w{};
    w.at = site;
    w.len = 5;
    w.bytes[0] = 0xE9;
    const int32_t r2 = (int32_t)dSite;
    memcpy(w.bytes + 1, &r2, 4);
    if (!codepatch::FrozenWrite<1>(&w, 1)) {
        g_log("C419: site write failed (a thread kept sitting inside 419A8..419AC) - not installed");
        PSkip_Off("EngineFix", "C419 (site write failed)", "C419");  // #169683
        g_enable = 0;
        return;
    }
    g_on = true;
    g_log("C419: MeshletUpdateEntryFlags 419A8 -> one CAS per changed entry, none when unchanged (%s body, switch %s)",
          isMa ? "MA" : "stock", g_enable ? "ON" : "off");
}

}  // namespace meshflags
