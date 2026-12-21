// shotcap.h - d76 (user 18:02: a boss-sized Dark Realm is wrong, regular yokai need the SMALL ground pool a Ki pulse breaks): CAPTURE of the game's own shot creation.
// The small pool is a Tokoyo-area shot object (its script: Shot::AddTokoyoBreakCount / AddTokoyoTimeoutCount / IsEnterTokoyami, broken by Collision::Damage::Hit::IsAttackBreakTokoyoArea
// = the Ki pulse) made by the generic shot-create script commands. Which shot id a yokai passes is in its (compiled) action script and not decodable offline, so the commands are hooked
// (image RVAs v3.00.01: Create 266EC6C, Root 266FBA8, AndCopyTarget 266F000, RootAndCopyTarget 266FEB8, BurnTokoyoArea 266F3E4, IgnoreCreateFromShot 266F820) and every distinct
// (move file, command, shot id, bone) used by a team-1 enemy is logged with the enemy's action, next to the REALM POOLFLIP lines, so the pool shot id falls out of one log.
#pragma once
static void* g_sc_orig[6]; static volatile LONG g_sc_n; static struct { uint32_t file, which; int id, bone; } g_sc_seen[400]; static volatile LONG g_sc_ns;
static const char* const kScName[6] = {"CreateShotObject", "CreateShotObjectRoot", "CreateShotObjectAndCopyTarget", "CreateShotObjectRootAndCopyTarget", "CreateShotObjectBurnTokoyoArea", "CreateShotObjectIgnoreCreateFromShot"};
static __attribute__((noinline)) void ScLog(int which, uint64_t ctx) {
    __try {
        uint64_t cur = 0; if (!Rd64(B + Gv(0x48EBA28), &cur) || !cur) return;   /* the script's current character */
        const uint64_t pl = PlayerChar(); const int tm = ActorTeam(cur); static volatile LONG rawn; if (cur == pl || tm == 0) { if (InterlockedIncrement(&rawn) <= 25) Log("SHOTCAP (player-side, first 25 only) %s cur %p team %d", kScName[which], (void*)cur, tm); return; }
        __attribute__((aligned(16))) uint8_t buf[0x200]; memset(buf, 0, sizeof buf);
        ((void* (*)(void*, uint64_t))(B + Gv(0x63244)))(buf, ctx);
        uint32_t idx = 0; const int id = (int)((uint32_t (*)(void*, uint32_t*))(B + Gv(0x63290)))(buf, &idx);
        idx = 1; const int bone = (int)((uint32_t (*)(void*, uint32_t*))(B + Gv(0x63290)))(buf, &idx);
        float f[5]; for (uint32_t q = 0; q < 5; ++q) { idx = 2 + q; f[q] = ((float (*)(void*, uint32_t*))(B + Gv(0x49A440)))(buf, &idx); }
        const DWORD now = GetTickCount(); const int fi = RxFileOf(cur, RxRow(RxCtrl(cur)), now); const uint32_t key = (fi >= 0 && fi < RX_NFILES) ? kRxFileKey[fi] : 0u;
        int seen = 0; for (int k = 0; k < g_sc_ns && k < 400; ++k) if (g_sc_seen[k].file == key && g_sc_seen[k].which == (uint32_t)which && g_sc_seen[k].id == id && g_sc_seen[k].bone == bone) { seen = 1; break; }
        if (seen && which != 4) return;
        if (!seen && g_sc_ns < 400) { g_sc_seen[g_sc_ns].file = key; g_sc_seen[g_sc_ns].which = (uint32_t)which; g_sc_seen[g_sc_ns].id = id; g_sc_seen[g_sc_ns].bone = bone; ++g_sc_ns; }
        uint32_t act = 0xFFFFFFFFu; const uint64_t ct = RxCtrl(cur); if (ct) act = ((uint32_t (*)(uint64_t))(B + Grva(0x358528)))(ct);
        if (InterlockedIncrement(&g_sc_n) <= 600) Log("SHOTCAP %s by %p file %d key %08X act 0x%X: shot id %d bone %d args %.2f %.2f %.2f %.2f %.2f", kScName[which], (void*)cur, fi, key, act, id, bone, f[0], f[1], f[2], f[3], f[4]);
    } __except (EXCEPTION_EXECUTE_HANDLER) {}
}
#define SC_DET(n) static void ScDet##n(uint64_t ctx) { ScLog(n, ctx); ((void (*)(uint64_t))g_sc_orig[n])(ctx); }
SC_DET(0) SC_DET(1) SC_DET(2) SC_DET(3) SC_DET(4) SC_DET(5)
static void ScInstall(void) {
    static int done; if (done) return; done = 1;
    static const uint32_t rva[6] = {0x266EC6C, 0x266FBA8, 0x266F000, 0x266FEB8, 0x266F3E4, 0x266F820};
    static const int len[6] = {15, 12, 15, 12, 15, 15};
    static const uint8_t p15[15] = {0x48, 0x8B, 0xC4, 0x48, 0x89, 0x58, 0x10, 0x48, 0x89, 0x70, 0x18, 0x48, 0x89, 0x78, 0x20};
    static const uint8_t p12[12] = {0x48, 0x8B, 0xC4, 0x48, 0x89, 0x58, 0x10, 0x48, 0x89, 0x78, 0x18, 0x55};
    void* det[6] = {(void*)ScDet0, (void*)ScDet1, (void*)ScDet2, (void*)ScDet3, (void*)ScDet4, (void*)ScDet5}; int ok = 0;
    for (int i = 0; i < 6; ++i) {
        uint8_t* site = (uint8_t*)(B + Gv(rva[i])); const int n = len[i];
        if (memcmp(site, n == 15 ? p15 : p12, (size_t)n)) { Log("SHOTCAP: prologue of %s differs (other build), not hooked", kScName[i]); continue; }
        uint8_t* tr = (uint8_t*)VirtualAlloc(0, 64, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE); if (!tr) continue;
        memcpy(tr, site, (size_t)n); const uint8_t j[] = {0xFF, 0x25, 0, 0, 0, 0}; const uint64_t back = (uint64_t)site + (uint64_t)n; memcpy(tr + n, j, 6); memcpy(tr + n + 6, &back, 8);
        FlushInstructionCache(GetCurrentProcess(), tr, 64); g_sc_orig[i] = tr;
        DWORD old; if (!VirtualProtect(site, 16, PAGE_EXECUTE_READWRITE, &old)) continue;
        uint8_t patch[16]; memset(patch, 0x90, sizeof patch); patch[0] = 0x48; patch[1] = 0xB8; const uint64_t d = (uint64_t)det[i]; memcpy(patch + 2, &d, 8); patch[10] = 0xFF; patch[11] = 0xE0;
        memcpy(site, patch, (size_t)n); VirtualProtect(site, 16, old, &old); FlushInstructionCache(GetCurrentProcess(), site, (size_t)n); ++ok;
    }
    Log("SHOTCAP: %d of 6 shot-create commands hooked (logs every distinct move file / shot id used by a team-1 enemy)", ok);
}
