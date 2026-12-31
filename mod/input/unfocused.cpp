// unfocused.cpp - KeepRunningUnfocused ([Debug], default 0). See unfocused.h.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include "../shared/gamerva.h"
#include "../shared/older_layout.h"
#include "../shared/codepatch.h"

#include <cstring>

#include "unfocused.h"
#include "../shared/pattern_skip.h"  // #163749: report line when a byte check turns a feature off

namespace unfocused {
namespace {

// ---- v2.02 (patches.json group VP, check-only; verified by tests\test_patterns.py) ----
constexpr uint32_t kIsActive = 0x436CF8;  // IsAppActive: G ? G->appActive(+1ABh v2.02 / +1B3h DLC2) : 0 - leaf, writes rax + flags only
const uint8_t kIsActiveBytes[] = {0x48, 0x8B, 0x05, 0x11, 0x2C, 0x32, 0x04, 0x48, 0x85, 0xC0, 0x74, 0x07,
                                  0x8A, 0x80, 0xAB, 0x01, 0x00, 0x00, 0xC3, 0xC3};
struct Site {
    uint32_t rva;
    const char* what;
    uint8_t after[8];     // the bytes right after the call (context check, v2.02)
    int nAfter;
    uint8_t afterAlt[8];  // optional DLC2 alternate bytes after the call
    int nAfterAlt;
};
const Site kSites[] = {
    {0x436758, "PadMgrUpdate (pads ignored while inactive)", {0x45, 0x33, 0xED, 0x84, 0xC0, 0x75, 0x1F}, 7, {}, 0},
    {0x436A20, "pad slot read 436A1C", {0x84, 0xC0, 0x75, 0x16, 0x48, 0x8B, 0x05}, 7, {}, 0},
    {0x89B2FD, "focus-loss pause 89B230", {0x84, 0xC0, 0x75, 0x0C, 0x41, 0x88, 0xA9}, 7, {0x84, 0xC0, 0x75, 0x0C, 0x45, 0x88, 0xB1}, 7},
};
constexpr uint32_t kRvaGameMain = 0x4759910;  // G (GameMain): +1ABh appActive

const char* const kAnyBuildUnfocused[] = {"unfocused.cpp", nullptr};
// Before 3.00.01: the game's own code has to say that the field is there (shared/older_layout.h).
constexpr gamerva::FieldAt kFields[] = {
    {0x436CF8, 14, 4, 0x1AB},  // IsAppActive: mov al, [G+1ABh]
};

void (*g_log)(const char* fmt, ...) = nullptr;
#define ULOG(...) \
    do {          \
        if (g_log) g_log(__VA_ARGS__); \
    } while (0)

volatile uint8_t* g_switch = nullptr;  // thunk page +28h
volatile long* g_count = nullptr;      // thunk page +2Ch: inactive answers turned into "active"
int g_sites = 0;

bool CodeOk(uint8_t* base) {
    const uint32_t iaRva = Grva(kIsActive);
    if (!iaRva) return false;
    __try {
        const uint8_t* ia = base + iaRva;
        // Mask RIP disp32 at [3..6] and accept appActive offset 0x1AB (v2.02) or 0x1B3 (DLC2) at [14].
        if (memcmp(ia, kIsActiveBytes, 3) != 0 || memcmp(ia + 7, kIsActiveBytes + 7, 7) != 0 ||
            (ia[14] != 0xAB && ia[14] != 0xB3) || memcmp(ia + 15, kIsActiveBytes + 15, 5) != 0)
            return false;
        int32_t gDisp = 0;  // #anybuild: the masked disp32 must still load G (GameMain) - checked on every build
        memcpy(&gDisp, ia + 3, 4);
        const uint32_t gRva = Grva(kRvaGameMain);
        if (!gRva || ia + 7 + gDisp != base + gRva) return false;
        for (const Site& s : kSites) {
            const uint32_t sr = Grva(s.rva);
            if (!sr) return false;
            const uint8_t* p = base + sr;
            int32_t rel = 0;
            memcpy(&rel, p + 1, 4);
            const bool afterOk = memcmp(p + 5, s.after, (size_t)s.nAfter) == 0 ||
                                 (s.nAfterAlt > 0 && memcmp(p + 5, s.afterAlt, (size_t)s.nAfterAlt) == 0);
            if (p[0] != 0xE8 || p + 5 + rel != ia || !afterOk) return false;
        }
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// Windows throttles background processes: EcoQoS (execution speed) and, on Windows 11, timer-resolution requests of
// processes whose windows are occluded / minimised are ignored. Opt out, so an unfocused test runs with focused timing.
void PowerThrottlingOff() {
    struct PPTS {
        ULONG Version, ControlMask, StateMask;
    } s = {1, 0x1 /* EXECUTION_SPEED */ | 0x4 /* IGNORE_TIMER_RESOLUTION */, 0};
    using SetPI_t = BOOL(WINAPI*)(HANDLE, int, LPVOID, DWORD);
    auto f = reinterpret_cast<SetPI_t>(GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "SetProcessInformation"));
    if (!f) {
        ULOG("KeepRunningUnfocused: SetProcessInformation not available - power throttling left as is");
        return;
    }
    const BOOL ok = f(GetCurrentProcess(), 4 /* ProcessPowerThrottling */, &s, sizeof(s));
    const DWORD e = ok ? 0 : GetLastError();
    if (!ok && e == ERROR_INVALID_PARAMETER) {  // older Windows 10: no timer-resolution bit
        s.ControlMask = 0x1;
        if (f(GetCurrentProcess(), 4, &s, sizeof(s))) {
            ULOG("KeepRunningUnfocused: power throttling off (EcoQoS; this Windows has no timer-resolution throttling bit)");
            return;
        }
    }
    if (ok) ULOG("KeepRunningUnfocused: power throttling off (EcoQoS + Windows 11 timer-resolution throttling of hidden windows)");
    else ULOG("KeepRunningUnfocused: SetProcessInformation(ProcessPowerThrottling) failed (%lu)", e);
}

void BuildThunk(uint8_t* t, uint64_t target) {
    // Thunk (writes al + flags; IsAppActive itself writes rax + flags, every register the callers keep live survives):
    //   00 call qword [rip+1Ah]       ; IsAppActive (leaf, no stack use)
    //   06 test al, al / 08 jne 1Ch   ; really active: unchanged
    //   0A cmp byte [rip+17h], 0      ; switch at +28h
    //   11 je 1Ch
    //   13 mov al, 1                  ; "active"
    //   15 lock inc dword [rip+10h]   ; count at +2Ch
    //   1C ret
    //   20 dq IsAppActive
    static const uint8_t code[0x1D] = {0xFF, 0x15, 0x1A, 0x00, 0x00, 0x00, 0x84, 0xC0, 0x75, 0x12, 0x80, 0x3D, 0x17, 0x00, 0x00,
                                       0x00, 0x00, 0x74, 0x09, 0xB0, 0x01, 0xF0, 0xFF, 0x05, 0x10, 0x00, 0x00, 0x00, 0xC3};
    memcpy(t, code, sizeof(code));
    memset(t + 0x1D, 0xCC, 3);
    memcpy(t + 0x20, &target, 8);
    g_switch = t + 0x28;
    g_count = (volatile long*)(t + 0x2C);
    *g_switch = 1;
    *g_count = 0;
    FlushInstructionCache(GetCurrentProcess(), t, 0x30);
}

void InstallUnfocused(uint8_t* base) {
    if (!CodeOk(base)) {
        ULOG("KeepRunningUnfocused: not installed (IsAppActive call sites differ - another patch or build)");
        PSkip_Off("EngineFix", "KeepRunningUnfocused", "KeepRunningUnfocused");  // #163749
        return;
    }
    const auto* dos = (const IMAGE_DOS_HEADER*)base;
    const auto* nt = (const IMAGE_NT_HEADERS64*)(base + dos->e_lfanew);
    uint8_t* t = codepatch::AllocNear((uintptr_t)base, (uintptr_t)base + nt->OptionalHeader.SizeOfImage, 4096);
    if (!t) {
        ULOG("KeepRunningUnfocused: not installed (no executable page within 2 GB of the image)");
        return;
    }
    BuildThunk(t, (uint64_t)(base + Grva(kIsActive)));
    for (const Site& s : kSites) {
        const uint32_t sr = Grva(s.rva);
        if (!sr) continue;
        uint8_t* site = base + sr;
        const intptr_t d = (intptr_t)t - (intptr_t)(site + 5);
        if (d < INT32_MIN || d > INT32_MAX) continue;
        uint8_t nb[5] = {0xE8, 0, 0, 0, 0};
        const int32_t nrel = (int32_t)d;
        memcpy(nb + 1, &nrel, 4);
        if (codepatch::Patch(site, nb, 5)) ++g_sites;
        else ULOG("KeepRunningUnfocused: site %X (%s) write failed", s.rva, s.what);
    }
    ULOG("KeepRunningUnfocused: installed at %d/3 IsAppActive call sites (pad update 436758, pad slot read 436A20, focus-loss "
         "pause 89B2FD): pads keep working and the game does not pause while its window is inactive. Mouse / keyboard / cursor "
         "keep the stock answer (an unfocused game never reads the user's mouse or moves the cursor)", g_sites);
    PowerThrottlingOff();
}

}  // namespace

void Start(const StartInfo& info) {
    g_log = info.log;
    if (!info.iniPath || !info.base) return;
    if (!GetPrivateProfileIntW(L"Debug", L"KeepRunningUnfocused", 0, info.iniPath)) return;
    // #anybuild: the known build, or another build whose addresses are all found by pattern (InstallUnfocused still
    // byte-checks IsAppActive and its three call sites)
    const char* why = nullptr;
    if (!gamerva::LayoutOk((uintptr_t)info.base, info.knownBuild, kAnyBuildUnfocused, kFields, sizeof kFields / sizeof kFields[0], &why)) {
        ULOG("KeepRunningUnfocused: not installed on this game build (%s)", why);
        PSkip_UnknownBuild("EngineFix", "KeepRunningUnfocused", "KeepRunningUnfocused");  // #169438
        return;
    }
    if (!info.knownBuild) ULOG("KeepRunningUnfocused: other game build - game addresses found by pattern");
    InstallUnfocused(info.base);
}

uint8_t* TestBuildThunk(void* isActive) {
    uint8_t* t = (uint8_t*)VirtualAlloc(nullptr, 4096, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE);
    if (t) BuildThunk(t, (uint64_t)isActive);
    return t;
}

}  // namespace unfocused
