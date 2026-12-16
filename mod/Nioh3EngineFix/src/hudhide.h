// hudhide.h - [Menu] HideGameHud (#44871): hide / restore the game's gameplay HUD (health / ki / stamina bars, minimap, item and
// ninjutsu shortcuts, currency, boss gauge, ...) from the mod menu. Default 0 = HUD shown, the game is untouched.
//
// How (RE + live test on pc2, 2026-10-28): every HUD widget's "should I show" virtual (e.g. the player gauge's at RVA 0x95746C:
// menu open? && own visible byte [w+0x43B] && F0228()) calls one shared check at RVA 0xF0228:
//     mov rax,[UiMgr 0x45C84A8] ; mov rcx,[rax+18h] ; test rcx,rcx ; je ; mov al,[rcx+3C0h] ; ret
// 24 callers, all HUD widgets. Making it return 0 hides the HUD; the game's own menus (pause, shrine, map) do not use it.
// The interact prompt ("E Pray") is drawn by its own widget and stays.
// The patch swaps the first 8 bytes atomically (the function start is 8-aligned), so a thread inside it never sees a torn
// instruction: 31 C0 C3 = xor eax,eax ; ret. The bytes are checked first; any other build leaves the game untouched.
#pragma once
#include <windows.h>
#include <stdint.h>
#include <string.h>
#include "hud_patterns.h"
#include "../../shared/pattern_skip.h"  // #163749: report line when a byte check turns a feature off

namespace hudhide {
inline int g_want = 0;     // 1 = hide (menu / ini)
inline int g_applied = 0;  // what is in the game code now
inline int g_bad = 0;      // bytes did not match: never patch
// Resolved once from executable sections, including on the known game build.
inline uint8_t* g_master = nullptr;
inline uint8_t* g_call = nullptr;
inline uint8_t* g_target = nullptr;
inline uint8_t g_masterOrig[8] = {};
inline int32_t g_callOrig = 0;
inline bool g_scanned = false;
inline uint8_t g_weaponsId = 0, g_weaponIconId = 0, g_soulCoresId = 0;
inline bool Executable(const uint8_t* p, size_t n) {
    const auto* b = (const uint8_t*)GetModuleHandleW(nullptr);
    const auto* nt = (const IMAGE_NT_HEADERS*)(b + ((const IMAGE_DOS_HEADER*)b)->e_lfanew);
    const auto* sec = IMAGE_FIRST_SECTION(nt);
    for (unsigned i = 0; i < nt->FileHeader.NumberOfSections; ++i) {
        if (!(sec[i].Characteristics & IMAGE_SCN_MEM_EXECUTE)) continue;
        const uintptr_t lo = (uintptr_t)b + sec[i].VirtualAddress, hi = lo + sec[i].Misc.VirtualSize;
        if ((uintptr_t)p >= lo && (uintptr_t)p <= hi && n <= hi - (uintptr_t)p) return true;
    }
    return false;
}
inline uint8_t* Unique(const char* pattern) {
    const auto* b = (const uint8_t*)GetModuleHandleW(nullptr);
    const auto* nt = (const IMAGE_NT_HEADERS*)(b + ((const IMAGE_DOS_HEADER*)b)->e_lfanew);
    const auto* sec = IMAGE_FIRST_SECTION(nt);
    unsigned count = 0;
    const uint8_t* found = nullptr;
    for (unsigned i = 0; i < nt->FileHeader.NumberOfSections && count < 2; ++i) {
        if (!(sec[i].Characteristics & IMAGE_SCN_MEM_EXECUTE)) continue;
        auto* hit = patterns::Find(b + sec[i].VirtualAddress, sec[i].Misc.VirtualSize, pattern, count);
        if (hit) found = hit;
    }
    return count == 1 ? const_cast<uint8_t*>(found) : nullptr;
}
inline void Resolve() {
    if (g_scanned) return;
    g_scanned = true;
    __try {
        g_master = Unique(patterns::kMaster);
        // The 3-byte patch (31 C0 C3) uses one aligned atomic 32-bit exchange (4-aligned on DLC2: 0x322B64).
        if (g_master && ((uintptr_t)g_master & 3)) g_master = nullptr;
        if (g_master) memcpy(g_masterOrig, g_master, sizeof(g_masterOrig));
        auto* weapons = Unique(patterns::kWeapons);
        auto* icon = Unique(patterns::kWeaponIcon);
        auto* cores = Unique(patterns::kSoulCores);
        // Constructor argument: xor r8d,r8d; lea edx,[r8 + widgetId].
        // Never fall back to a guessed widget if its constructor does not match.
        if (weapons && weapons[19] > 0 && weapons[19] < 128) g_weaponsId = weapons[19];
        if (icon && icon[19] > 0 && icon[19] < 128) g_weaponIconId = icon[19];
        if (cores && cores[19] > 0 && cores[19] < 128) g_soulCoresId = cores[19];
        auto* site = Unique(patterns::kVisibility);
        if (site) {
            auto* call = site + patterns::kCallOffset;
            int32_t disp;
            memcpy(&disp, call + 1, sizeof(disp));
            auto* target = call + 5 + disp;
            // Validate the original layer filter too; never redirect an unrelated call.
            if (!((uintptr_t)(call + 1) & 3) && Executable(target, 13) &&
                patterns::Match(target, "8B 81 ?? ?? ?? ?? 83 F8 FF 75 03 B0 01")) {
                g_call = call; g_target = target; g_callOrig = disp;
            }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        g_master = g_call = g_target = nullptr;
        g_weaponsId = g_weaponIconId = g_soulCoresId = 0;
    }
}

// Call once per frame (present): applies g_want when it differs from what is installed. Returns false if the build does not match.
inline bool Sync() {
    if (g_bad || g_want == g_applied) return !g_bad;
    Resolve();
    uint8_t* p = g_master;
    if (!p) {
        g_bad = 1;  // latched: Sync returns early from now on, so this runs once
        PSkip_Off("EngineFix", "Hide game HUD", "HideGameHud");  // #163749
        return false;
    }
    __try {
        uint8_t expected[8];
        memcpy(expected, g_masterOrig, sizeof(expected));
        if (g_applied) { expected[0] = 0x31; expected[1] = 0xC0; expected[2] = 0xC3; }
        if (memcmp(p, expected, sizeof(expected)) != 0) {
            g_bad = 1;
            PSkip_Off("EngineFix", "Hide game HUD", "HideGameHud");  // #163749
            return false;
        }
        uint32_t v;
        memcpy(&v, p, 4);
        uint8_t nb[4];
        memcpy(nb, &v, 4);
        if (g_want) { nb[0] = 0x31; nb[1] = 0xC0; nb[2] = 0xC3; }
        else memcpy(nb, g_masterOrig, 3);
        uint32_t nv;
        memcpy(&nv, nb, 4);
        DWORD old = 0, t = 0;
        if (!VirtualProtect(p, 4, PAGE_EXECUTE_READWRITE, &old)) { g_bad = 1; return false; }
        InterlockedExchange((volatile LONG*)p, (LONG)nv);
        VirtualProtect(p, 4, old, &t);
        FlushInstructionCache(GetCurrentProcess(), p, 4);
        g_applied = g_want;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        g_bad = 1;
        return false;
    }
    return true;
}

// ---- Per-element hide (#44877) ---------------------------------------------------------------------------------------
// Every UI widget's IsVisible (vtable+0x40) runs RVA 0xF2D8C: parent visible? (recursive) && F3444(UiMgr, id = vt+0x128()).
// The one call to F3444 at RVA 0xF2DCB is retargeted to a small thunk: if bit `id` of a 256-bit mask is set, return 0
// (hidden), else tail-jump to F3444 unchanged. Hiding id 3 (the HUD parent) hides every child (4,5,10,13,17-20,23,24,33,35-38).
// The call is redirected only while some bit is set; with no bits set the original call bytes are put back.
// Live ids (pc2 2026-10-28, bridge #44958): 4 style, 5 player gauge (HP + ki + 3rd bar are one widget), 10 stance,
// 11 item shortcut, 13 guardian spirit, 17 amrita, 18 money, 21 boss gauge, 25 minimap; found by hiding ids one at a time
// in game (pc2 #44877): 6 enemy health bars over enemies, 12 lock-on marker. Damage numbers / interact prompt ids not found yet.
struct Elem { const char* key; uint8_t ids[4]; };
inline Elem kElems[] = {
    {"HideHudPlayerBars", {5}},  {"HideHudStyle", {4}},  {"HideHudStance", {10}},   {"HideHudItems", {11}},
    {"HideHudGuardian", {13}},   {"HideHudAmrita", {17}}, {"HideHudMoney", {18}},   {"HideHudBossBar", {22}},
    {"HideHudMinimap", {26}},    {"HideHudEnemyBars", {6}}, {"HideHudLockOn", {12}},
    {"HideHudWeapons", {0}},    {"HideHudSoulCores", {0}}, // filled from validated constructors
};
constexpr int kElemN = (int)(sizeof(kElems) / sizeof(kElems[0]));
inline bool ElementAvailable(int i) {
    Resolve();
    if (i == kElemN - 2) return g_weaponsId != 0 || g_weaponIconId != 0;
    if (i == kElemN - 1) return g_soulCoresId != 0;
    return i >= 0 && i < kElemN;
}
inline int ElemIndex(const char* key) {
    for (int i = 0; i < kElemN; ++i) if (key && !strcmp(kElems[i].key, key)) return i;
    return -1;
}
inline int g_elemOn[kElemN] = {};
inline uint32_t g_extra[8] = {};      // [Menu] HideHudIds = "7, 22": raw widget ids (advanced / finding new ids)
inline uint8_t* g_page = nullptr;     // thunk page; mask = 8 dwords at g_page + 0x100
inline int g_idsBad = 0;
inline int g_redirected = 0;
inline uint32_t* Mask() { return g_page ? (uint32_t*)(g_page + 0x100) : nullptr; }

// Strict live command parser. Invalid input preserves the previous mask.
// "none" clears the raw mask; numeric 0 means widget zero, not clear.
inline bool SetIdsLive(const char* s) {
    uint32_t next[8] = {};
    if (!s || !*s) return false;
    if (strcmp(s, "none") && strcmp(s, "clear") && strcmp(s, "off")) {
        const char* p = s;
        for (;;) {
            if (*p < '0' || *p > '9') return false;
            unsigned id = 0;
            do {
                id = id * 10 + (unsigned)(*p++ - '0');
                if (id > 255) return false;
            } while (*p >= '0' && *p <= '9');
            next[id >> 5] |= 1u << (id & 31);
            if (!*p) break;
            if (*p++ != ',') return false;
        }
    }
    memcpy(g_extra, next, sizeof(next));
    return true;
}

inline void ParseIds(const char* s) {
    memset(g_extra, 0, sizeof(g_extra));
    for (const char* p = s; p && *p;) {
        if (*p >= '0' && *p <= '9') {
            int v = 0;
            while (*p >= '0' && *p <= '9') { v = v * 10 + (*p - '0'); ++p; if (v > 999) break; }
            if (v < 256) g_extra[v >> 5] |= 1u << (v & 31);
        } else ++p;
    }
}

inline uint8_t* AllocIn(uintptr_t from, uintptr_t to) {
    SYSTEM_INFO si;
    GetSystemInfo(&si);
    const uintptr_t g = si.dwAllocationGranularity;
    MEMORY_BASIC_INFORMATION mbi;
    for (uintptr_t a = (from + g - 1) & ~(g - 1); a < to;) {
        if (!VirtualQuery((void*)a, &mbi, sizeof(mbi))) break;
        const uintptr_t rb = (uintptr_t)mbi.BaseAddress, re = rb + mbi.RegionSize;
        if (mbi.State == MEM_FREE) {
            const uintptr_t c = (rb + g - 1) & ~(g - 1);
            if (c >= from && c + 4096 <= re && c + 4096 <= to)
                if (void* p = VirtualAlloc((void*)c, 4096, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE)) return (uint8_t*)p;
        }
        if (re <= a) break;
        a = re;
    }
    return nullptr;
}

// Builds the thunk once (call from the present thread). False = wrong game build or no near memory: never redirect.
inline bool BuildThunk() {
    if (g_page) return true;
    if (g_idsBad) return false;
    uint8_t* b = (uint8_t*)GetModuleHandleW(nullptr);
    Resolve();
    if (!g_call || !g_target) {
        g_idsBad = 1;  // latched: BuildThunk returns early from now on
        PSkip_Off("EngineFix", "Per-element HUD hide", nullptr);  // #163749: one key per element, none to name
        return false;
    }
    const auto* nt = (const IMAGE_NT_HEADERS*)(b + ((const IMAGE_DOS_HEADER*)b)->e_lfanew);
    const uintptr_t lo = (uintptr_t)b, hi = lo + nt->OptionalHeader.SizeOfImage, reach = 0x7FF00000ull - (hi - lo);
    uint8_t* p = AllocIn(hi, hi + reach);
    if (!p) p = AllocIn(lo > reach + 0x10000 ? lo - reach : 0x10000, lo);
    if (!p) { g_idsBad = 1; return false; }
    const intptr_t delta = (intptr_t)p - (intptr_t)(g_call + 5);
    if (delta < INT32_MIN || delta > INT32_MAX) {
        VirtualFree(p, 0, MEM_RELEASE); g_idsBad = 1; return false;
    }
    const uint64_t mask = (uint64_t)(p + 0x100), target = (uint64_t)g_target;
    uint8_t c[64] = {
        0x81, 0xFA, 0xFF, 0x00, 0x00, 0x00,  // cmp edx, 255
        0x77, 0x12,                          // ja pass
        0x48, 0xB8, 0, 0, 0, 0, 0, 0, 0, 0,  // mov rax, mask
        0x0F, 0xA3, 0x10,                    // bt [rax], edx
        0x73, 0x03,                          // jnc pass
        0x31, 0xC0,                          // xor eax, eax  (hidden)
        0xC3,                                // ret
        0xFF, 0x25, 0x00, 0x00, 0x00, 0x00,  // pass: jmp [rip] -> F3444 (the original check)
        0, 0, 0, 0, 0, 0, 0, 0};
    memcpy(c + 10, &mask, 8);
    memcpy(c + 32, &target, 8);
    memset(p, 0xCC, 4096);
    memcpy(p, c, 40);
    memset(p + 0x100, 0, 32);
    FlushInstructionCache(GetCurrentProcess(), p, 4096);
    g_page = p;
    return true;
}

// Rewrites only the pattern-resolved call's aligned rel32 with one interlocked store.
inline bool Redirect(bool on) {
    if (!g_call || !g_page) return false;
    uint8_t* r = g_call + 1;
    const int32_t orig = g_callOrig;
    const int32_t thunk = (int32_t)((intptr_t)g_page - (intptr_t)(g_call + 5));
    int32_t current;
    memcpy(&current, r, sizeof(current));
    if (g_call[0] != 0xE8 || current != (g_redirected ? thunk : orig)) {
        if (!g_idsBad) PSkip_Off("EngineFix", "Per-element HUD hide", nullptr);  // #163749: once (g_idsBad latches)
        g_idsBad = 1;
        return false;
    }
    DWORD old = 0, t = 0;
    if (!VirtualProtect(r, 4, PAGE_EXECUTE_READWRITE, &old)) return false;
    InterlockedExchange((volatile LONG*)r, on ? thunk : orig);
    VirtualProtect(r, 4, old, &t);
    FlushInstructionCache(GetCurrentProcess(), r, 4);
    g_redirected = on ? 1 : 0;
    return true;
}

// Call once per frame (present). Writes the wanted mask into the thunk page and redirects / restores the call.
inline void SyncIds() {
    Resolve();
    kElems[kElemN - 2].ids[0] = g_weaponsId;
    kElems[kElemN - 2].ids[1] = g_weaponIconId;  // weapon icon box (#153179); 0 = not found, never hidden
    kElems[kElemN - 1].ids[0] = g_soulCoresId;
    uint32_t want[8];
    memcpy(want, g_extra, sizeof(want));
    bool any = false;
    for (int i = 0; i < kElemN; ++i)
        if (g_elemOn[i])
            for (uint8_t id : kElems[i].ids) if (id) want[id >> 5] |= 1u << (id & 31);
    for (uint32_t w : want) any |= w != 0;
    static uint32_t s_last[8] = {};
    if (!any && !g_redirected) return;
    if (!memcmp(want, s_last, sizeof(want)) && any == (g_redirected != 0)) return;  // unchanged: leave the mask as it is
    if (!BuildThunk()) return;
    uint32_t* m = Mask();
    for (int i = 0; i < 8; ++i) InterlockedExchange((volatile LONG*)&m[i], (LONG)want[i]);
    memcpy(s_last, want, sizeof(want));
    if (any != (g_redirected != 0) && !Redirect(any)) g_idsBad = 1;
}
}  // namespace hudhide
