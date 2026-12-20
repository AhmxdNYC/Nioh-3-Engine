// soul_use_game.h - soul core use detection (pc #57367 infinite soul cores, #126913 style meter soul core bonus g_soul_uses). Moved out of
// practice_stats_game.h unchanged so the Style Meter (stylemeter.c, read only) counts uses with the same code.
// Needs PstLog, ScnLogName, ActIdOf, ActorCtrl, PlayerChar, N3ModA, Grva, Rd64, PSkip_Off.
#ifndef N3_SOUL_USE_GAME_H
#define N3_SOUL_USE_GAME_H
// pc #57367 infinite soul cores. A soul core (d-pad LEFT / DOWN) is an inventory item: 0xE8-byte records at inv+0x1E0AD0 (u16 id, u16 base id,
// u32 count at +4; ally #57367: DOWN 3 -> 2 -> 1 there and in the HUD, writing 3 back refilled the HUD and the next use). inv = [[g:Inventory]],
// the global found by its load "mov rbp,[rip+x] / xor r10d,r10d / mov r8b" (48 8B 2D ?? ?? ?? ?? 45 33 D2 45 8A, one hit, RVA F4520 in 1.02).
// Only counts that drop by exactly 1 while the player is in the seal throw (0x28FD / 0x28FB / 0x28AF, plus 2 s) are put back, so elixirs and
// other consumables are not touched (that is board task #195).
static uint64_t g_soul_glob; static int g_soul_scan; static uint32_t g_soul_prev[1200]; static uint8_t g_soul_have[1200]; static DWORD g_soul_until;
static uint16_t g_soul_known[32]; static int g_soul_nknown;
static DWORD g_soul_drop[1200]; static uint32_t g_soul_dropc[1200];  // human #60993: last drop by 1 per slot (tick, new count)
// human #58339: [Practice] SoulCoreMin = "FC9F:3,9C04:1" (hex item id : count) - a soul core below its floor is topped up (gives back a lost one)
static char g_soul_min_str[128]; static uint16_t g_soul_min_id[8]; static uint32_t g_soul_min_n[8]; static int g_soul_nmin = -1;  // human #58313: item ids seen used in a seal throw
static __attribute__((noinline)) uint64_t PstSoulFindGlob(void) {
    const uint32_t gr = Grva(0x4751530);
    if (gr) { Log("SOULCORE g:Inventory found at +%X (Grva 4751530)", gr); return B + gr; }
    __try {
        const IMAGE_DOS_HEADER* dos = (const IMAGE_DOS_HEADER*)B; const IMAGE_NT_HEADERS64* nt = (const IMAGE_NT_HEADERS64*)(B + dos->e_lfanew);
        const IMAGE_SECTION_HEADER* sh = IMAGE_FIRST_SECTION(nt);
        for (int k = 0; k < nt->FileHeader.NumberOfSections; ++k, ++sh) {
            if (!(sh->Characteristics & IMAGE_SCN_MEM_EXECUTE)) continue;
            const uint8_t* p = (const uint8_t*)(B + sh->VirtualAddress); const uint8_t* e = p + sh->Misc.VirtualSize - 20; uint64_t hit = 0; int n = 0;
            for (; p < e; ++p)
                if (p[0] == 0x48 && p[1] == 0x8B && p[2] == 0x2D && p[7] == 0x45 && p[8] == 0x33 && (p[9] == 0xD2 || p[9] == 0xDB) && p[10] == 0x45 && p[11] == 0x8A) {
                    const uint8_t r = (uint8_t)(p[9] == 0xDB);
                    if (p[12] == (uint8_t)(0xFA + r) && p[13] == 0x45 && p[14] == 0x8B && p[15] == (uint8_t)(0xE2 + r) &&
                        p[16] == 0x4C && p[17] == 0x8B && p[18] == 0x6D && p[19] == 0x00) {
                        hit = (uint64_t)(p + 7 + *(const int32_t*)(p + 3)); ++n;
                    }
                }
            if (n == 1) { Log("SOULCORE g:Inventory found at +%llX (load at a unique site)", (unsigned long long)(hit - B)); return hit; }
            if (n) { Log("SOULCORE g:Inventory signature hit %d times, infinite soul cores off", n); PSkip_Off("Training", "SOULCORE g:Inventory signature", "PlayerInfiniteSoulCore");  /* #163749 */ return 0; }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {}
    Log("SOULCORE g:Inventory signature not found, infinite soul cores off"); PSkip_Off("Training", "SOULCORE g:Inventory signature", "PlayerInfiniteSoulCore");  /* #163749 */ return 0;
}
// #126913 style meter soul core bonus: the same detection counts uses into g_soul_uses (SmFeed takes them). fix 0 = read only (style meter
// on, PlayerInfiniteSoulCore off): nothing is written back, a use is still counted once.
static volatile LONG g_soul_uses;
static __attribute__((noinline)) void PstPlayerSoul(int fix) {
    if (!g_soul_scan) { g_soul_scan = 1; g_soul_glob = PstSoulFindGlob(); }
    uint64_t a = 0, inv = 0, me = PlayerChar(), ctrl = 0;
    if (!g_soul_glob || !Rd64(g_soul_glob, &a) || !a || !Rd64(a, &inv) || !inv) return;
    const DWORD now = GetTickCount();
    if (me && (ctrl = ActorCtrl(me))) {
        const uint32_t act = ActIdOf(ctrl);
        if (act == 0x28FD || act == 0x28FB || act == 0x28AF) g_soul_until = now + 2000;
    }
    {   // human #60993: a form started by Soul Cores (attack cancel / spawn hit / any core) counts as the seal throw too. S25: the forms
        // moved from Boss Rematch into Nioh3SoulCores.dll; Soul Cores off = no tick (the game's own throw actions above still count).
        static unsigned (*fu)(void); static int tried;
        if (!fu && !tried) { tried = 1; HMODULE sc = N3ModA("Nioh3SoulCores"); fu = sc ? (unsigned (*)(void))GetProcAddress(sc, "Nioh3SoulCores_FormUseTick") : 0; }
        const unsigned t = fu ? fu() : 0;
        if (t && now - t < 2000 && (int)(t + 2000 - g_soul_until) > 0) g_soul_until = t + 2000;
    }
    const int seal = (int)(g_soul_until - now) > 0;
    uint8_t* arr = (uint8_t*)(inv + 0x1E0AD0);
    if (g_soul_nmin < 0) {
        g_soul_nmin = 0;
        for (const char* q = g_soul_min_str; *q && g_soul_nmin < 8;) {
            char* e; const unsigned long id = strtoul(q, &e, 16); if (e == q) { ++q; continue; }
            q = e; if (*q != ':') continue; ++q; const unsigned long n = strtoul(q, &e, 10); if (e == q) continue; q = e;
            if (id && n && n <= 99) { g_soul_min_id[g_soul_nmin] = (uint16_t)id; g_soul_min_n[g_soul_nmin++] = (uint32_t)n; }
        }
        Log("SOULCORE floor: %d item(s) from SoulCoreMin '%s'", g_soul_nmin, g_soul_min_str);
    }
    __try {
        for (int i = 0; i < 1200; ++i) {
            const uint8_t* r = arr + (size_t)i * 0xE8; const uint16_t id = *(const uint16_t*)r;
            if (!id || id != *(const uint16_t*)(r + 2)) { g_soul_have[i] = 0; continue; }
            volatile uint32_t* cnt = (volatile uint32_t*)(r + 4); const uint32_t c = *cnt;
            for (int k = 0; k < g_soul_nmin && fix; ++k)
                if (g_soul_min_id[k] == id && c < g_soul_min_n[k]) { *cnt = g_soul_min_n[k]; PstLog("PRACTICE soul core floor: item 0x%X %s slot %d count %u -> %u (SoulCoreMin)", id, ScnLogName(id), i, c, g_soul_min_n[k]); }
            int known = 0;  // human #58313: in ninja style the throw act 0x28FD lasts one frame (-> 0x82A) and the poll misses it; an item
            for (int k = 0; k < g_soul_nknown; ++k) if (g_soul_known[k] == id) { known = 1; break; }  // already put back once is a soul core
            if ((seal || known) && g_soul_have[i] && g_soul_prev[i] == c + 1 && c + 1 <= 99) {
                if (!known && g_soul_nknown < 32) g_soul_known[g_soul_nknown++] = id;
                InterlockedIncrement(&g_soul_uses);
                if (!fix) { g_soul_prev[i] = c; g_soul_drop[i] = 0; continue; }
                *cnt = g_soul_prev[i]; PstLog("PRACTICE infinite soul core: item 0x%X %s slot %d count %u -> %u (%s, put back)", id, ScnLogName(id), i, c, g_soul_prev[i], seal ? "used in the seal throw" : "known soul core"); continue; }
            if (seal && g_soul_have[i] && g_soul_drop[i] && now - g_soul_drop[i] < 1500 && g_soul_dropc[i] == c && c + 1 <= 99) {
                InterlockedIncrement(&g_soul_uses);
                if (!fix) { g_soul_drop[i] = 0; if (g_soul_nknown < 32 && !known) g_soul_known[g_soul_nknown++] = id; g_soul_prev[i] = c; continue; }
                *cnt = c + 1; g_soul_drop[i] = 0; if (g_soul_nknown < 32 && !known) g_soul_known[g_soul_nknown++] = id;
                PstLog("PRACTICE infinite soul core: item 0x%X %s slot %d count %u -> %u (used just before the form start, put back)", id, ScnLogName(id), i, c, c + 1);
                g_soul_prev[i] = c + 1; continue; }
            if (g_soul_have[i] && g_soul_prev[i] == c + 1) { g_soul_drop[i] = now ? now : 1; g_soul_dropc[i] = c; }  // human #60993
            g_soul_prev[i] = c; g_soul_have[i] = 1;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) { return; }
}
#endif
