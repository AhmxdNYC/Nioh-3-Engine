// skill_unlock_game.h (Nioh3Training) - Player tab row: "Unlock all Martial Arts & Ninjutsu".
// Resolves PlayerSys, GameData (SkillMasterTable [G_DATA+0x130]), and st+0x6090 unordered_map::emplace via
// byte signatures, and executes the unlock strictly on the game thread inside Pump() so there is zero
// race with gameplay reads of st+0x6090.
// Unlocks every skill row in SkillMasterTable with widx >= 0 (all weapons in the table,
// Common Samurai/Ninja Arts, and all Ninjutsu; skips internal widx=-1 rows)
// at level 1 without spending any Skill Points, and marks actor_skill_cache + 0x35D0 = 1 so every skill
// is immediately usable in combat, Acquire/Customize Martial Arts, and Ninjutsu prep.
#pragma once

static volatile LONG g_skul_req;      // 1 = pending on game thread
static volatile LONG g_skul_state;    // 0 = idle, 1 = pending, 2 = done, -1 = failed
static volatile LONG g_skul_new;      // newly unlocked count
static volatile LONG g_skul_have;     // already learned count
static volatile LONG g_skul_resolved; // 0 = unresolved, 1 = ok, -1 = missing
static uintptr_t     g_skul_gPlayerSys;
static uintptr_t     g_skul_gData;
static uintptr_t     g_skul_gPlayer;
static uintptr_t     g_skul_fnEmplace6090;

static inline int SkulOkPtr(uint64_t p) { return p > 0x10000ull && p < (1ull << 47); }

static __attribute__((noinline)) uintptr_t SkulScanCode(const char* pat, int off) {
    uint8_t want[80], mask[80];
    int n = 0;
    for (const char* p = pat; *p && n < (int)sizeof want; ) {
        while (*p == ' ') ++p;
        if (!*p) break;
        if (p[0] == '?' && p[1] == '?') { want[n] = 0; mask[n] = 0; ++n; p += 2; continue; }
        int hi = (p[0] >= '0' && p[0] <= '9') ? p[0] - '0' : (p[0] >= 'A' && p[0] <= 'F') ? p[0] - 'A' + 10 : (p[0] >= 'a' && p[0] <= 'f') ? p[0] - 'a' + 10 : -1;
        int lo = (p[1] >= '0' && p[1] <= '9') ? p[1] - '0' : (p[1] >= 'A' && p[1] <= 'F') ? p[1] - 'A' + 10 : (p[1] >= 'a' && p[1] <= 'f') ? p[1] - 'a' + 10 : -1;
        if (hi < 0 || lo < 0) return 0;
        want[n] = (uint8_t)((hi << 4) | lo); mask[n] = 1; ++n; p += 2;
    }
    if (n <= 0 || !B || g_gr_hi < 0x2000u) return 0;
    const size_t lim = g_gr_hi > (size_t)n ? (size_t)g_gr_hi - (size_t)n : 0;
    __try {
        const uint8_t* base = (const uint8_t*)B;
        for (size_t i = 0x1000u; i < lim; ++i) {
            if (mask[0] && base[i] != want[0]) continue;
            int k = 1;
            for (; k < n; ++k) if (mask[k] && base[i + (size_t)k] != want[k]) break;
            if (k == n) return B + (uintptr_t)((intptr_t)i + (intptr_t)off);
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {}
    return 0;
}

static __attribute__((noinline)) uintptr_t SkulDecodeRip(uintptr_t site, int dispOff, int instrLen) {
    if (!site) return 0;
    int32_t d = 0;
    __try { memcpy(&d, (const void*)(site + (size_t)dispOff), 4); }
    __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
    const intptr_t tgt = (intptr_t)site + (intptr_t)instrLen + (intptr_t)d;
    return tgt > 0x10000 ? (uintptr_t)tgt : 0;
}

static int SkulResolve(void) {
    if (g_skul_resolved) return g_skul_resolved > 0;
    const uintptr_t psSite  = SkulScanCode("8B D1 48 8B 0D ?? ?? ?? ?? E9 ?? ?? ?? ?? CC CC 8B D1 48 8B 0D ?? ?? ?? ?? E9 ?? ?? ?? ?? CC CC 48 8B C4", 2);
    const uintptr_t empSite = SkulScanCode("48 8D BB 80 BB 00 00 EB 1D 66 83 3B 00 74 13 0F 10 73 08 48 8B D3 48 8B CE E8 ?? ?? ?? ?? F3 0F 7F 30 48 83 C3 18", 25);
    const uintptr_t gdSite  = SkulScanCode("48 8B 0D ?? ?? ?? ?? 48 8B 89 90 01 00 00 E8 ?? ?? ?? ?? 48 8B F8 48 85 C0 0F 84 ?? ?? ?? ?? 48 8D 8B D0 02 00 00", 0);
    const uintptr_t plSite  = SkulScanCode("48 8B 05 ?? ?? ?? ?? 48 85 C0 74 08 48 8B 80 B0 11 00 00 C3", 0);

    g_skul_gPlayerSys    = SkulDecodeRip(psSite, 3, 7);
    g_skul_fnEmplace6090 = SkulDecodeRip(empSite, 1, 5);
    g_skul_gData         = SkulDecodeRip(gdSite, 3, 7);
    g_skul_gPlayer       = SkulDecodeRip(plSite, 3, 7);

    const int ok = (g_skul_gPlayerSys && g_skul_fnEmplace6090 && g_skul_gData);
    InterlockedExchange(&g_skul_resolved, ok ? 1 : -1);
    Log("SKILL UNLOCK: resolve %s (PlayerSys=+%llX Emplace6090=+%llX GData=+%llX)",
        ok ? "OK" : "MISSING",
        (unsigned long long)(g_skul_gPlayerSys ? g_skul_gPlayerSys - B : 0),
        (unsigned long long)(g_skul_fnEmplace6090 ? g_skul_fnEmplace6090 - B : 0),
        (unsigned long long)(g_skul_gData ? g_skul_gData - B : 0));
    return ok;
}

static __attribute__((noinline)) int SkulHasLearned(uint64_t st, uint16_t sid) {
    __try {
        const uint64_t head = *(const uint64_t*)(uintptr_t)(st + 0x6098u);
        if (!SkulOkPtr(head)) return 0;
        uint64_t node = *(const uint64_t*)(uintptr_t)head;
        for (int steps = 0; steps < 4096 && SkulOkPtr(node) && node != head; ++steps) {
            if (*(const uint16_t*)(uintptr_t)(node + 0x10u) == sid)
                return *(const uint8_t*)(uintptr_t)(node + 0x18u) != 0 ? 1 : 0;
            node = *(const uint64_t*)(uintptr_t)node;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {}
    return 0;
}

static __attribute__((noinline)) void SkulMarkCombatDirty(void) {
    if (!g_skul_gPlayer) return;
    uint64_t mgr = 0, pl = 0, pc = 0, cache = 0;
    if (!Rd64(g_skul_gPlayer, &mgr) || !SkulOkPtr(mgr)) return;
    if (!Rd64((uintptr_t)(mgr + 0x11B0u), &pl) || !SkulOkPtr(pl)) return;
    if (Rd64((uintptr_t)(pl + 0x3A0u), &pc) && SkulOkPtr(pc) &&
        Rd64((uintptr_t)(pc + 0x2D80u), &cache) && SkulOkPtr(cache)) {
        __try { *(uint8_t*)(uintptr_t)(cache + 0x35D0u) = 1u; }
        __except (EXCEPTION_EXECUTE_HANDLER) {}
    }
}

typedef void* (*SkulEmplace6090Fn)(uint64_t map6090, const uint16_t* sidPtr);

static __attribute__((noinline)) void SkillUnlockTick(void) {
    if (!InterlockedExchange(&g_skul_req, 0)) return;
    if (!SkulResolve()) { InterlockedExchange(&g_skul_state, -1); return; }

    uint64_t ps = 0, st = 0, gd = 0, wrap = 0, tbl = 0;
    if (!Rd64(g_skul_gPlayerSys, &ps) || !SkulOkPtr(ps) || !Rd64((uintptr_t)ps, &st) || !SkulOkPtr(st) ||
        !Rd64(g_skul_gData, &gd) || !SkulOkPtr(gd) || !Rd64((uintptr_t)(gd + 0x130u), &wrap) || !SkulOkPtr(wrap) ||
        !Rd64((uintptr_t)wrap, &tbl) || !SkulOkPtr(tbl)) {
        Log("SKILL UNLOCK: not in gameplay (PlayerSys/GameData unavailable)");
        InterlockedExchange(&g_skul_state, -1);
        return;
    }

    int unlocked = 0, already = 0;
    __try {
        if (*(const uint32_t*)(uintptr_t)tbl != 0x20042200u) {
            InterlockedExchange(&g_skul_state, -1);
            return;
        }
        const uint32_t cnt = *(const uint32_t*)(uintptr_t)(tbl + 4u);
        if (cnt == 0 || cnt > 4096u) {
            InterlockedExchange(&g_skul_state, -1);
            return;
        }
        const uint8_t* rows = (const uint8_t*)(uintptr_t)(tbl + 8u);
        SkulEmplace6090Fn fnEmplace = (SkulEmplace6090Fn)g_skul_fnEmplace6090;

        for (uint32_t i = 0; i < cnt; ++i) {
            const uint8_t* r = rows + (size_t)i * 0xC4u;
            const int8_t widx = *(const int8_t*)(r + 0xACu);
            if (widx < 0) continue; // skip internal/non-tree rows (widx == -1)
            const uint32_t sid32 = *(const uint32_t*)(r + 0x18u);
            if (sid32 == 0u || sid32 > 0xFFFFu) continue;
            const uint16_t sid = (uint16_t)sid32;

            if (SkulHasLearned(st, sid)) {
                ++already;
                continue;
            }
            void* valPtr = fnEmplace(st + 0x6090u, &sid);
            if (SkulOkPtr((uint64_t)(uintptr_t)valPtr)) {
                uint8_t state16[16];
                memset(state16, 0, sizeof state16);
                state16[0] = 1u; // learned_flag
                state16[1] = 1u; // seen_flag
                const uint16_t one = 1u;
                memcpy(state16 + 2, &one, 2); // learned_lvl
                memcpy(state16 + 4, &one, 2); // active_lvl
                memcpy(valPtr, state16, 16);
                ++unlocked;
            }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        Log("SKILL UNLOCK: exception 0x%08lX after unlocking %d", GetExceptionCode(), unlocked);
        InterlockedExchange(&g_skul_new, unlocked);
        InterlockedExchange(&g_skul_have, already);
        InterlockedExchange(&g_skul_state, -1);
        return;
    }

    SkulMarkCombatDirty();
    InterlockedExchange(&g_skul_new, unlocked);
    InterlockedExchange(&g_skul_have, already);
    InterlockedExchange(&g_skul_state, 2);
    Log("SKILL UNLOCK: unlocked %d Martial Arts & Ninjutsu (%d already learned, 0 Skill Points spent)", unlocked, already);
}

// Queue "Unlock all Martial Arts & Ninjutsu" on the game thread. Returns 1 if queued.
N3T_API int Nioh3Training_UnlockAllSkills(int* outNew, int* outAlready) {
    if (outNew) *outNew = (int)g_skul_new;
    if (outAlready) *outAlready = (int)g_skul_have;
    // Query-only when both pointers passed and request already running/done? No: always trigger if outNew == NULL && outAlready == NULL,
    // else if called with pointers we return current state (0=idle, 1=pending, 2=done, -1=failed).
    if (!outNew && !outAlready) {
        InterlockedExchange(&g_skul_state, 1);
        InterlockedExchange(&g_skul_req, 1);
        return 1;
    }
    return (int)g_skul_state;
}
