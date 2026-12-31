// bannerguard.cpp - BannerGuard ([General] BannerGuard = 1 by default; GitHub #213). See bannerguard.h.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "../shared/gamerva.h"

#include <cstdint>
#include <cstring>

#include "bannerguard.h"
#include "../shared/pattern_skip.h"  // #163749: report line when a byte check turns a feature off
#include "../shared/freeze_guard.h"

namespace bannerguard {
namespace {

void (*g_log)(const char*, ...) = nullptr;
bool g_on = false;
uintptr_t g_base = 0;
BuildFn g_build = nullptr;    // A1D280, the banner text builder
LookupFn g_lookup = nullptr;  // 3A1CD0, area table id -> record (null when not found)
void** g_dataDb = nullptr;    // 45B9E30, DataDb*
volatile LONG64 g_skipped = 0;

constexpr uint32_t kAreaTable = 0x278;  // [DataDb+0x278] = area table (A1D2BB: mov rcx, [rbx+0x278])

bool Readable(const void* p, size_t n) {
    const uint8_t* b = static_cast<const uint8_t*>(p);
    __try {
        volatile uint8_t x = 0;
        for (size_t i = 0; i < n; ++i) x = b[i];
        (void)x;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool ReadU32(const void* p, uint32_t* out) {
    __try {
        *out = *static_cast<const volatile uint32_t*>(p);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool ReadPtr(const void* p, void** out) {
    __try {
        *out = *static_cast<void* const volatile*>(p);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool Lookup(void* table, uint32_t id, void** rec) {
    __try {
        *rec = g_lookup(table, id);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// 0 = the text build can run; otherwise why it would read a missing record.
const char* WhyMissing(const uint32_t* key, uint32_t* idOut) {
    uint32_t id = 0;
    if (!key || !ReadU32(key, &id)) return "key unreadable";
    *idOut = id;
    if (id == 0) return "area id 0 (banner closed while it started)";
    void* db = nullptr;
    void* table = nullptr;
    if (!g_dataDb || !ReadPtr(g_dataDb, &db) || !db) return "no game data";
    if (!ReadPtr(static_cast<uint8_t*>(db) + kAreaTable, &table) || !table) return "no area table";
    void* rec = nullptr;
    if (!Lookup(table, id, &rec)) return "area lookup faulted";
    if (!rec) return "area id not in the area table";
    return nullptr;
}

const uint8_t* Rel32Target(const uint8_t* at, size_t relOff, size_t insnEnd) {
    int32_t rel = 0;
    memcpy(&rel, at + relOff, 4);
    return at + insnEnd + rel;
}

// 3B7D7C (v2.02 A1D280) prologue up to `call lookup`. '?' bytes are rel32 / cookie operands.
const char kBuildSig[] =
    "48 89 5C 24 18 55 56 57 41 54 41 56 48 8D AC 24 90 FB FF FF 48 81 EC 70 05 00 00 48 8B 05 ?? ?? ?? ?? "
    "48 33 C4 48 89 85 60 04 00 00 48 8B 1D ?? ?? ?? ?? 48 8B F2 8B 12 4C 8B F1 48 8B 8B 78 02 00 00 E8";
const char kBuildSigOlder[] =  // game 2.02: the same instructions, a larger stack frame
    "48 89 5C 24 18 55 56 57 41 54 41 56 48 8D AC 24 50 FB FF FF 48 81 EC B0 05 00 00 48 8B 05 ?? ?? ?? ?? "
    "48 33 C4 48 89 85 A0 04 00 00 48 8B 1D ?? ?? ?? ?? 48 8B F2 8B 12 4C 8B F1 48 8B 8B 78 02 00 00 E8";
bool CalleeMatches(const uint8_t* f, const char* sig) {
    if (!Readable(f, 0x47)) return false;
    size_t i = 0;
    for (const char* s = sig; *s;) {
        if (*s == ' ') {
            ++s;
            continue;
        }
        if (s[0] != '?') {
            char hex[3] = {s[0], s[1], 0};
            if (f[i] != static_cast<uint8_t>(strtoul(hex, nullptr, 16))) return false;
        }
        s += 2;
        ++i;
    }
    return i == 0x43;
}

// 3A1CD0: push rbx; sub rsp,20; mov rbx,rcx; mov rcx,[rcx+20]; call map; mov rdx,[rbx]; cmp eax,[rdx+4]; jae null;
// ... imul rcx,rax,0D8h (the null-on-miss lookup every other caller tests).
bool LookupMatches(const uint8_t* f) {
    static const uint8_t kHead[] = {0x40, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x8B, 0xD9, 0x48, 0x8B, 0x49, 0x20, 0xE8};
    static const uint8_t kTail[] = {0x48, 0x8B, 0x13, 0x3B, 0x42, 0x04, 0x73};
    static const uint8_t kImul[] = {0x48, 0x69, 0xC8, 0xD8, 0x00, 0x00, 0x00};
    if (!Readable(f, 0x34)) return false;
    return memcmp(f, kHead, sizeof kHead) == 0 && memcmp(f + 0x12, kTail, sizeof kTail) == 0 &&
           memcmp(f + 0x1C, kImul, sizeof kImul) == 0;
}

// The call at 58AE96 (v2.02 3A291E) and the instructions around it: key copy from +0x410 / +0x420 into rdx,
// rcx = widget (rdi), then `mov dword [rdi+0x3C0], 1`. Game 2.02 is the same with the widget in rbx.
struct SiteBytes {
    uint8_t pre[29], post[10];
};
const SiteBytes kSite = {{0x0F, 0x10, 0x87, 0x10, 0x04, 0x00, 0x00, 0x48, 0x8D, 0x55, 0xA7, 0x48, 0x8B, 0xCF, 0x0F,
                          0x10, 0x8F, 0x20, 0x04, 0x00, 0x00, 0x0F, 0x29, 0x45, 0xA7, 0x0F, 0x29, 0x4D, 0xB7},
                         {0xC7, 0x87, 0xC0, 0x03, 0x00, 0x00, 0x01, 0x00, 0x00, 0x00}};
const SiteBytes kSiteOlder = {{0x0F, 0x10, 0x83, 0x10, 0x04, 0x00, 0x00, 0x48, 0x8D, 0x55, 0xA7, 0x48, 0x8B, 0xCB, 0x0F,
                               0x10, 0x8B, 0x20, 0x04, 0x00, 0x00, 0x0F, 0x29, 0x45, 0xA7, 0x0F, 0x29, 0x4D, 0xB7},
                              {0xC7, 0x83, 0xC0, 0x03, 0x00, 0x00, 0x01, 0x00, 0x00, 0x00}};
bool SiteMatches(const uint8_t* call, const SiteBytes& b) {
    const uint8_t* pre = call - sizeof b.pre;
    if (!Readable(pre, sizeof b.pre + 5 + sizeof b.post)) return false;
    return memcmp(pre, b.pre, sizeof b.pre) == 0 && call[0] == 0xE8 && memcmp(call + 5, b.post, sizeof b.post) == 0;
}

// An executable page within rel32 reach of the call site: `jmp [rip+0]; dq Guard`.
uint8_t* JumpNear(const uint8_t* site) {
    SYSTEM_INFO si{};
    GetSystemInfo(&si);
    const uintptr_t gran = si.dwAllocationGranularity ? si.dwAllocationGranularity : 0x10000;
    const uintptr_t s = reinterpret_cast<uintptr_t>(site);
    const uintptr_t span = 0x7FF00000;
    const uintptr_t lo = s > span ? s - span : gran;
    const uintptr_t hi = s + span;
    for (uintptr_t step = gran; step < span; step += gran) {
        for (int dir = 0; dir < 2; ++dir) {
            const uintptr_t a = dir ? (s + step) & ~(gran - 1) : (s - step) & ~(gran - 1);
            if (a < lo || a > hi) continue;
            void* p = VirtualAlloc(reinterpret_cast<void*>(a), 0x1000, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
            if (!p) continue;
            uint8_t* t = static_cast<uint8_t*>(p);
            const intptr_t d = reinterpret_cast<intptr_t>(t) - static_cast<intptr_t>(s + 5);
            if (d < INT32_MIN || d > INT32_MAX) {
                VirtualFree(p, 0, MEM_RELEASE);
                continue;
            }
            static const uint8_t kJmp[] = {0xFF, 0x25, 0x00, 0x00, 0x00, 0x00};
            memcpy(t, kJmp, sizeof kJmp);
            const uint64_t fn = reinterpret_cast<uint64_t>(&Guard);
            memcpy(t + sizeof kJmp, &fn, 8);
            DWORD old = 0;
            if (!VirtualProtect(p, 0x1000, PAGE_EXECUTE_READ, &old)) {
                VirtualFree(p, 0, MEM_RELEASE);
                return nullptr;
            }
            FlushInstructionCache(GetCurrentProcess(), p, 0x1000);
            return t;
        }
    }
    return nullptr;
}

bool Retarget(uint8_t* call, const uint8_t* to) {
    const intptr_t d = reinterpret_cast<intptr_t>(to) - reinterpret_cast<intptr_t>(call + 5);
    if (d < INT32_MIN || d > INT32_MAX) return false;
    const int32_t r = static_cast<int32_t>(d);
    codepatch::PageUnlock page(call, 5);
    if (!page) return false;
    // Only the rel32 operand changes; the opcode byte stays E8.
    memcpy(call + 1, &r, 4);
    page.Close();
    FlushInstructionCache(GetCurrentProcess(), call, 5);
    return true;
}

}  // namespace

void __fastcall Guard(void* widget, const uint32_t* key) {
    uint32_t id = 0;
    const char* why = WhyMissing(key, &id);
    if (!why) {
        g_build(widget, key);
        return;
    }
    const LONG64 n = InterlockedIncrement64(&g_skipped);
    if (g_log && (n <= 8 || (n & (n - 1)) == 0))
        g_log("BANNERGUARD: area banner text skipped (%s, id %u) - the game would have crashed at +3A0130 (#213); "
              "%lld so far",
              why, id, n);
}

bool Installed() { return g_on; }
uint32_t DataDbPtrRva() { return g_dataDb ? static_cast<uint32_t>(reinterpret_cast<uintptr_t>(g_dataDb) - g_base) : 0; }
uint32_t LookupRva() { return g_lookup ? static_cast<uint32_t>(reinterpret_cast<uintptr_t>(g_lookup) - g_base) : 0; }
uint32_t TextBuildRva() { return g_build ? static_cast<uint32_t>(reinterpret_cast<uintptr_t>(g_build) - g_base) : 0; }
uint64_t Skipped() { return static_cast<uint64_t>(g_skipped); }
void SetTargetsForTest(BuildFn build, LookupFn lookup, void** dataDbPtr) {
    g_build = build;
    g_lookup = lookup;
    g_dataDb = dataDbPtr;
}

void Start(const StartInfo& info) {
    g_log = info.log;
    if (!g_log || !info.base || !info.iniPath || g_on) return;
    const int want = static_cast<int>(GetPrivateProfileIntW(L"General", L"BannerGuard", 1, info.iniPath));
    if (want == 0) {
        g_log("BANNERGUARD: off ([General] BannerGuard = 0) - an area banner closed while it starts can still crash "
              "the game (+3A0130)");
        return;
    }
    const uint32_t rva = Grva(kCall);
    if (!rva) {
        g_log("BANNERGUARD: not installed (area banner call not found)");
        PSkip_Off("EngineFix", "BANNERGUARD", "BannerGuard");  // #163749
        return;
    }
    uint8_t* call = reinterpret_cast<uint8_t*>(info.base + Grva(kCall));
    const bool older = SiteMatches(call, kSiteOlder);
    const uint8_t* build = older || SiteMatches(call, kSite) ? Rel32Target(call, 1, 5) : nullptr;
    const uint8_t* lookup = build && CalleeMatches(build, older ? kBuildSigOlder : kBuildSig) ? Rel32Target(build, 0x43, 0x47) : nullptr;
    if (!build || !lookup || !LookupMatches(lookup)) {
        g_log("BANNERGUARD: not installed (area banner bytes differ - another patch or build)");
        PSkip_Off("EngineFix", "BANNERGUARD", "BannerGuard");  // #163749
        return;
    }
    g_base = info.base;
    g_build = reinterpret_cast<BuildFn>(const_cast<uint8_t*>(build));
    g_lookup = reinterpret_cast<LookupFn>(const_cast<uint8_t*>(lookup));
    g_dataDb = reinterpret_cast<void**>(const_cast<uint8_t*>(Rel32Target(build, 0x2F, 0x33)));
    uint8_t* jmp = JumpNear(call);
    if (!jmp || !Retarget(call, jmp)) {
        g_log("BANNERGUARD: not installed (no jump page near the game code)");
        return;
    }
    g_on = true;
    g_log("BANNERGUARD: installed at +%X (%s) - an area banner whose area is missing (id 0 after a pause closed it) "
          "skips its text instead of crashing at +3A0130 (#213) - [General] BannerGuard = %d",
          rva, info.knownBuild ? "v2.02" : "found by pattern", want);
}

}  // namespace bannerguard
