// autocont.cpp - AutoContinueLoad ([General] AutoContinueLoad = 0 by default). See autocont.h and notes\auto-continue-load.md.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "../shared/gamerva.h"
#include "../shared/codepatch.h"
#include <intrin.h>

#include <cstdint>
#include <cstdio>
#include <cstring>

#include "autocont.h"
#include "autocont_thunk.h"
#include "../shared/pattern_skip.h"  // #163749: report line when a byte check turns a feature off

namespace autocont {
namespace {

// ---- v2.02 / DLC2 (RVAs resolved via Grva; patches.json site AC1 + deps, verified by tests\test_patterns.py) ----
constexpr uint32_t kSite = 0x1CECAED;        // E8 rel32 in TipPageConfirmCheck -> ConfirmPressed (v2.02 1CECAED, DLC2 1F24845)
constexpr uint32_t kCallee = 0x283950;       // ConfirmPressed: GameMain+3Eh || GameMain+3Fh (al), leaf, clobbers rax only (DLC2 5FCD8)
constexpr uint32_t kCheck = 0x1CECAE4;       // TipPageConfirmCheck (only caller: TipPageLoadDoneTick; DLC2 1F2483C)
// TipPageConfirmCheck, whole: push rbx; sub rsp,20h; mov rbx,rcx; call ConfirmPressed; test al,al; je; call; test al,al;
// jne; call; test al,al; jne; call; mov rax,[rbx]; xor edx,edx; mov rcx,rbx; call [rax+38h]; mov al,1
const uint8_t kCheckBytes[] = {0x40, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x8B, 0xD9, 0xE8, 0x5E, 0x6E, 0x59, 0xFE, 0x84, 0xC0, 0x74, 0x26,
                               0xE8, 0x41, 0x6E, 0x59, 0xFE, 0x84, 0xC0, 0x75, 0x1D, 0xE8, 0x40, 0xF1, 0xB0, 0x00, 0x84, 0xC0, 0x75, 0x14,
                               0xE8, 0x3B, 0x87, 0x5D, 0x00, 0x48, 0x8B, 0x03, 0x33, 0xD2, 0x48, 0x8B, 0xCB, 0xFF, 0x50, 0x38, 0xB0, 0x01};
const uint8_t kCheckBytesDlc2[] = {0x40, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x8B, 0xD9, 0xE8, 0x8E, 0xB4, 0x13, 0xFE, 0x84, 0xC0, 0x74, 0x26,
                                   0xE8, 0x71, 0xB4, 0x13, 0xFE, 0x84, 0xC0, 0x75, 0x1D, 0xE8, 0xF0, 0xD7, 0xB2, 0x00, 0x84, 0xC0, 0x75, 0x14,
                                   0xE8, 0xEB, 0x11, 0x62, 0x00, 0x48, 0x8B, 0x03, 0x33, 0xD2, 0x48, 0x8B, 0xCB, 0xFF, 0x50, 0x38, 0xB0, 0x01};
constexpr uint32_t kTick = 0x1CECB24;        // TipPageLoadDoneTick head: push rbx; sub rsp,0B0h; cmp byte [rcx+71Bh],0 (DLC2 1F2487C)
const uint8_t kTickBytes[] = {0x40, 0x53, 0x48, 0x81, 0xEC, 0xB0, 0x00, 0x00, 0x00, 0x80, 0xB9, 0x1B, 0x07, 0x00, 0x00, 0x00};

void (*g_log)(const char*, ...) = nullptr;
bool (*g_coverPermission)() = nullptr;
bool CoverPermission() { return g_coverPermission && g_coverPermission(); }
uint8_t* g_page = nullptr;            // thunk page (within rel32 reach of the image)
volatile uint8_t* g_switch = nullptr;  // private user preference byte
volatile long* g_count = nullptr;      // answered tip checks
RUNTIME_FUNCTION g_thunkFunction{};
// AllocIn / AllocNear (F1), PatchAtomic / PatchSpin / Patch (F3): mod/shared/codepatch.h (rewrite M6).
// The site (1CECAED..1CECAF1) straddles a 16-byte boundary, so codepatch::Patch takes the jmp-$ park path; a thread that
// already decoded the old call runs it once, unchanged.

// One log line at the start of each burst of answered checks (normally exactly one per load).
DWORD WINAPI Watch(void*) {
    long last = 0;
    bool burst = false;
    int n = 0;
    for (;;) {
        Sleep(500);
        const long c = *g_count;
        if (c != last) {
            if (!burst) g_log("AutoContinue #%d: load done - answered the tip page's 'press to continue' check", ++n);
            burst = true;
            last = c;
        } else {
            burst = false;
        }
    }
}

// ---- Start's steps; each logs its own "not installed" reason ----
bool TipCodeStock(uintptr_t base, uint32_t rSite, uint32_t rCallee, uint32_t rCheck, uint32_t rTick) {
    if (!rSite || !rCallee || !rCheck || !rTick || rSite != rCheck + 9) {
        g_log("AutoContinue: not installed (tip page code bytes differ - another patch or build)");
        PSkip_Off("EngineFix", "AutoContinue", "AutoContinueLoad");  // #163749
        return false;
    }
    const uint8_t* site = (const uint8_t*)(base + rSite);
    int32_t rel = 0;
    memcpy(&rel, site + 1, 4);
    const uint8_t* check = (const uint8_t*)(base + rCheck);
    // Match every opcode/operand byte of TipPageConfirmCheck while tolerating rel32 shifts on the 4 E8 calls (+10..13, +19..22, +28..31, +37..40).
    bool checkOk = true;
    for (size_t i = 0; i < sizeof(kCheckBytes); ++i) {
        if ((i >= 10 && i <= 13) || (i >= 19 && i <= 22) || (i >= 28 && i <= 31) || (i >= 37 && i <= 40)) continue;
        if (check[i] != kCheckBytes[i]) { checkOk = false; break; }
    }
    if (site[0] != 0xE8 || (uintptr_t)(site + 5 + rel) != base + rCallee || !checkOk ||
        memcmp((const void*)(base + rTick), kTickBytes, sizeof(kTickBytes)) != 0) {
        g_log("AutoContinue: not installed (tip page code bytes differ - another patch or build)");
        PSkip_Off("EngineFix", "AutoContinue", "AutoContinueLoad");  // #163749
        return false;
    }
    return true;
}

// Thunk page within rel32 reach, thunk + its unwind entry, live switch and counter. False = not installed.
bool BuildThunkPage(const StartInfo& info, int want) {
    const auto* dos = (const IMAGE_DOS_HEADER*)info.base;
    const auto* nt = (const IMAGE_NT_HEADERS64*)(info.base + dos->e_lfanew);
    g_page = codepatch::AllocNear(info.base, info.base + nt->OptionalHeader.SizeOfImage, 4096);
    if (!g_page) {
        g_log("AutoContinue: not installed (no executable page within 2 GB of the image)");
        return false;
    }
    // Separate ephemeral cover permission never writes the persistent user switch.
    g_coverPermission = info.coverPermission;
    uint8_t* t = g_page;
    const size_t thunkSize = autocont_thunk::Build(t, info.base + Grva(kCallee), reinterpret_cast<uintptr_t>(&CoverPermission));
    if (thunkSize >= autocont_thunk::kSwitch) return false;
    // Real nonleaf thunk: register its fixed C8 stack allocation for unwinding.
    // Version1, prolog7, two unwind slots: UWOP_ALLOC_LARGE / C8 divided by8.
    memcpy(t+autocont_thunk::kUnwind,autocont_thunk::kUnwindBytes,sizeof(autocont_thunk::kUnwindBytes));
    g_thunkFunction={0,static_cast<DWORD>(thunkSize),static_cast<DWORD>(autocont_thunk::kUnwind)};
    if(!RtlAddFunctionTable(&g_thunkFunction,1,reinterpret_cast<DWORD64>(t))) {
        g_log("AutoContinue: not installed (thunk unwind registration failed)");
        return false;
    }
    g_switch = t + autocont_thunk::kSwitch;
    g_count = reinterpret_cast<volatile long*>(t + autocont_thunk::kCount);
    *g_switch = want ? 1 : 0;
    *g_count = 0;
    FlushInstructionCache(GetCurrentProcess(), t, thunkSize);
    return true;
}

bool PatchSite(uint8_t* site) {   // site call -> thunk; a failed write takes the unwind entry back out
    uint8_t* t = g_page;
    const intptr_t d = (intptr_t)t - (intptr_t)(site + 5);
    if (d < INT32_MIN || d > INT32_MAX) {
        g_log("AutoContinue: not installed (thunk out of rel32 reach)");
        return false;
    }
    uint8_t nb[5] = {0xE8, 0, 0, 0, 0};
    const int32_t nrel = (int32_t)d;
    memcpy(nb + 1, &nrel, 4);
    if (!codepatch::Patch(site, nb, 5)) {
        g_log("AutoContinue: not installed (site write failed)");
        g_switch = nullptr;
        RtlDeleteFunctionTable(&g_thunkFunction);
        return false;
    }
    return true;
}
}  // namespace

long Count() { return g_count ? *g_count : 0; }

volatile uint8_t* Start(const StartInfo& info) {
    g_log = info.log;
    if (!g_log || !info.base || !info.iniPath) return nullptr;
    const int want = (int)GetPrivateProfileIntW(L"General", L"AutoContinueLoad", 0, info.iniPath);
    const uint32_t rSite = Grva(kSite), rCallee = Grva(kCallee), rCheck = Grva(kCheck), rTick = Grva(kTick);
    if (!TipCodeStock(info.base, rSite, rCallee, rCheck, rTick)) return nullptr;
    uint8_t* site = (uint8_t*)(info.base + rSite);
    if (!BuildThunkPage(info, want) || !PatchSite(site)) return nullptr;
    if (HANDLE h = CreateThread(nullptr, 0, Watch, nullptr, 0, nullptr)) CloseHandle(h);
    g_log("AutoContinue: installed (tip page confirm check %X), %s - [General] AutoContinueLoad = %d; switch in the mod menu",
          (unsigned)rSite,
          want ? "ON: the 'press to continue' page after a load closes as soon as the load is done" : "OFF (stock)", want);
    return g_switch;
}

}  // namespace autocont
