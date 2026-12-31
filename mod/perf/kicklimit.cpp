// kicklimit.cpp - see kicklimit.h and notes\renderer\backend.md.
#include "kicklimit.h"
#include "../shared/gamerva.h"
#include "../shared/older_layout.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include "diag_site.h"
#include "../Nioh3EngineFix/src/patch_defaults.h"
#include "../shared/pattern_skip.h"  // #163749: report line when a byte check turns a feature off

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace kicklimit {
namespace {

constexpr uintptr_t kRvaGfx = 0x45BA588;   // GfxDevice* g (== KtglContext*)
constexpr uintptr_t kFlushLimit = 0x3C70;  // u32 KtglContext::CmdFlushLimit (the same place on 2.02)
const char* const kAnyBuildKickLimit[] = {"kicklimit.cpp", nullptr};

void (*g_log)(const char*, ...) = nullptr;
uintptr_t g_base = 0;
bool g_known = false;
volatile LONG g_klDiv = 0;       // live
volatile LONG g_klStock = -1;    // engine value before KL touched it (-1 = never read)
volatile LONG g_klWritten = -1;  // last value KL wrote
CRITICAL_SECTION g_klCs;

// ---- SEH readers (no C++ objects in these) ------------------------------------------------------------------------
bool RdU32(uintptr_t a, uint32_t& v) {
    if (a < 0x10000) return false;
    __try {
        v = *reinterpret_cast<const volatile uint32_t*>(a);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
bool RdU64(uintptr_t a, uint64_t& v) {
    if (a < 0x10000) return false;
    __try {
        v = *reinterpret_cast<const volatile uint64_t*>(a);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
bool WrU32(uintptr_t a, uint32_t v) {
    if (a < 0x10000) return false;
    __try {
        InterlockedExchange(reinterpret_cast<volatile LONG*>(a), (LONG)v);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

uintptr_t Gfx() {
    uint64_t g = 0;
    return RdU64(g_base + Grva(kRvaGfx), g) ? (uintptr_t)g : 0;
}

uint32_t KlTarget(uint32_t stock, int div) { return div <= 1 ? stock : std::max<uint32_t>(16u, stock / (uint32_t)div); }

// Apply the current g_klDiv. Called from SetTuning (LiveCtl thread) and KeepThread; serialized by g_klCs.
// Returns the value now in the field (0 = no engine).
uint32_t KlApply(bool logChange) {
    EnterCriticalSection(&g_klCs);
    uint32_t cur = 0, now = 0;
    const uintptr_t g = Gfx();
    if (g && RdU32(g + kFlushLimit, cur) && cur) {
        // the engine rewrote the field (first sight, or device re-create) -> that is the new stock value
        if (g_klStock < 0 || (LONG)cur != g_klWritten) {
            if (g_klStock >= 0 && logChange && (LONG)cur != g_klStock)
                g_log("BKS: KL: engine set CmdFlushLimit %u (was stock %ld, KL wrote %ld)", cur, g_klStock, g_klWritten);
            g_klStock = (LONG)cur;
        }
        const int div = (int)g_klDiv;
        const uint32_t want = KlTarget((uint32_t)g_klStock, div);
        if (want != cur) WrU32(g + kFlushLimit, want);
        g_klWritten = (LONG)want;
        RdU32(g + kFlushLimit, now);
    }
    LeaveCriticalSection(&g_klCs);
    return now;
}

// Re-assert ~10x / s (cheap: two reads): the engine writes the field again when it creates its device again.
DWORD WINAPI KeepThread(LPVOID waitMs) {
    Sleep((DWORD)(uintptr_t)waitMs);
    for (;; Sleep(100))
        if (g_klDiv != 0 || (g_klWritten >= 0 && g_klWritten != g_klStock)) KlApply(true);
}

}  // namespace

bool SetTuning(const char* key, const char* val, char* reply, size_t n) {
    if (_stricmp(key, "KL_Div") != 0) return false;
    const int v = atoi(val);
    if (v < 0 || v > 64) {
        snprintf(reply, n, "KL_Div must be 0 (engine value) or 2..64 (got %s)", val);
        return true;
    }
    if (!g_known) {
        snprintf(reply, n, "KL_Div: not available on this game build (its game addresses were not found), not applied");
        return true;
    }
    InterlockedExchange(&g_klDiv, v <= 1 ? 0 : v);
    const uint32_t now = KlApply(false);
    snprintf(reply, n, "KL_Div = %ld (CmdFlushLimit %u, stock %ld)", g_klDiv, now, g_klStock);
    g_log("LIVE tuning: %s", reply);
    return true;
}

void Status(int32_t& stock, int32_t& divisor) {
    stock = g_klStock;
    divisor = g_klDiv;
}

void Start(const StartInfo& info) {
    g_log = info.log;
    g_base = info.base;
    // #anybuild: the known build, or any exe whose addresses (this file's, rvas.json) are all found by pattern; the
    // layout self-check below still compares the v2.02 bytes.
    const char* why = nullptr;
    g_known = gamerva::LayoutOk(info.base, info.knownBuild, kAnyBuildKickLimit, nullptr, 0, &why);
    static bool csInit = false;
    if (!csInit) InitializeCriticalSection(&g_klCs), csInit = true;
    const int kl = (int)patchdef::SecIniInt(L"Tuning", L"KL_Div", 0, info.iniPath);
    g_klDiv = (kl >= 2 && kl <= 64) ? kl : 0;
    if (!g_klDiv && !diag::LiveControl()) return;  // live control: KL can be switched during the run
    if (!g_known) {
        g_log("BKS: KL not started on this game build - %s", why);
        PSkip_UnknownBuild("EngineFix", "KL kick limit", g_klDiv ? "KL_Div" : "LiveCtl");  // #169438
        return;
    }
    // layout self-check (v2.02 bytes): EclRingPush passes CmdListRing+B0h as its stall stat; WaitDispatcherDrainSpin's stat
    // is stream-stats+28h; DispatcherRingBusy reads read +28h / write +24h / in-flight +30h of the ring
    static const uint8_t kEcl[] = {0x4C, 0x8D, 0x81, 0xB0, 0x00, 0x00, 0x00};
    static const uint8_t kDrain[] = {0x48, 0x8D, 0x42, 0x28};
    static const uint8_t kBusy[] = {0x8B, 0x41, 0x28, 0x39, 0x41, 0x24, 0x74, 0x03, 0xB0, 0x01, 0xC3, 0x83, 0x79, 0x30, 0x00};
    if (memcmp((void*)(g_base + Grva(0x86F775)), kEcl, sizeof kEcl) || memcmp((void*)(g_base + Grva(0x418F46)), kDrain, sizeof kDrain) ||
        memcmp((void*)(g_base + Grva(0x418F90)), kBusy, sizeof kBusy)) {
        g_known = false;  // Tuning.KL_Div then says so instead of writing
        g_log("BKS: layout check FAILED (86F775 / 418F46 / 418F90) - KL off");
        PSkip_Off("EngineFix", "BKS", g_klDiv ? "KL_Div" : "LiveCtl");  // #163749
        return;
    }
    if (HANDLE h = CreateThread(nullptr, 0, KeepThread, reinterpret_cast<LPVOID>((uintptr_t)info.waitMs), 0, nullptr)) {
        using SetDesc = HRESULT(WINAPI*)(HANDLE, PCWSTR);
        if (auto sd = reinterpret_cast<SetDesc>(GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "SetThreadDescription")))
            sd(h, L"Nioh3EngineFix KL");
        CloseHandle(h);
    }
    g_log("BKS: KL_Div %ld at boot (live: Tuning.KL_Div)", g_klDiv);
}

}  // namespace kicklimit
