// soul_use_game.h - the d-pad item counts: Training's infinite soul cores (PstPlayerSoul, pc #57367) and the Style Meter's read-only look at
// them (SoulDropScan; style_meter/style_soul.h decides what is a use). Each DLL compiles its own copy and uses one of the two.
// Needs PstLog, ScnLogName, ActIdOf, ActorCtrl, PlayerChar, Grva, Rd64, PSkip_Off, B. No other mod is asked anything: which item is a soul
// core comes out of the game's own item table (item_master.h), so a use counts the same whoever started the yokai's form.
#ifndef N3_SOUL_USE_GAME_H
#define N3_SOUL_USE_GAME_H
#include "item_master.h"
#include "seal_acts.h"
// pc #57367 infinite soul cores. A soul core (d-pad LEFT / DOWN) is an inventory item: 0xE8-byte records at inv+0x1E0AD0 (u16 id, u16 base id,
// u32 count at +4; ally #57367: DOWN 3 -> 2 -> 1 there and in the HUD, writing 3 back refilled the HUD and the next use). inv = [[g:Inventory]],
// the global found by its load "mov rbp,[rip+x] / xor r10d,r10d / mov r8b" (48 8B 2D ?? ?? ?? ?? 45 33 D2 45 8A, one hit, RVA F4520 in 1.02).
// Put back: a count that drops by exactly 1 on an item that is a Summoning Seal in the game's item table; until that table is read (or if
// a game version lays it out differently) one that drops while the player is in the seal throw (seal_acts.h, plus 2 s).
// Elixirs and other consumables are not touched (that is board task #195).
static uint64_t g_soul_glob; static int g_soul_scan; static uint32_t g_soul_prev[1200]; static uint8_t g_soul_have[1200]; static DWORD g_soul_until;
static uint16_t g_soul_id[1200];  // which item the slot held: another item in the slot starts over, its lower count is no use
static uint16_t g_soul_known[32]; static int g_soul_nknown;
static uint16_t g_soul_seal[N3IM_MAX_SEALS]; static int g_soul_nseal, g_soul_sealDone; static uint32_t g_soul_sealRow;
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
static uint64_t SoulInv(void) {
    uint64_t a = 0, inv = 0;
    if (!g_soul_scan) { g_soul_scan = 1; g_soul_glob = PstSoulFindGlob(); }
    return g_soul_glob && Rd64(g_soul_glob, &a) && a && Rd64(a, &inv) ? inv : 0;
}
// Read only: 1 = some item's count fell by exactly one since the last call (same slot, same item). The first call only remembers.
static __attribute__((noinline, unused)) int SoulDropScan(void) {
    static uint16_t ids[1200];
    const uint64_t inv = SoulInv(); int drop = 0;
    if (!inv) { memset(ids, 0, sizeof ids); return 0; }
    __try {
        for (int i = 0; i < 1200; ++i) {
            const uint8_t* r = (const uint8_t*)(inv + 0x1E0AD0) + (size_t)i * 0xE8; const uint16_t id = *(const uint16_t*)r;
            if (!id || id != *(const uint16_t*)(r + 2)) { ids[i] = 0; continue; }
            const uint32_t c = *(const volatile uint32_t*)(r + 4);
            if (ids[i] == id && g_soul_prev[i] == c + 1 && c < 99) drop = 1;
            ids[i] = id; g_soul_prev[i] = c;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
    return drop;
}
// The Summoning Seal ids, once per start, 4096 rows a call (about 5 calls), so no frame waits for the whole table.
static __attribute__((noinline, unused)) void SoulSealIds(void) {
    static uint16_t ids[N3IM_MAX_SEALS]; static int n;
    uint64_t db = 0, t0 = 0, T = 0; const uint32_t g = Grva(0x45B9E30);
    if (g_soul_sealDone || !g || !Rd64(B + g, &db) || db < 0x10000ull || !Rd64(db + 0x68, &t0) || t0 < 0x10000ull || !Rd64(t0, &T) || T < 0x10000ull) return;
    __try {
        const uint32_t rows = *(const volatile uint32_t*)(T + 4);
        if (!rows || rows > 200000) return;
        for (int k = 0; k < 4096 && g_soul_sealRow < rows; ++k, ++g_soul_sealRow) {
            const uint8_t* r = (const uint8_t*)(T + 8) + (size_t)g_soul_sealRow * N3IM_STRIDE;
            if (N3ImIsSeal(r)) n = N3ImAddId(ids, n, N3IM_MAX_SEALS, N3ImRowId(r));
        }
        if (g_soul_sealRow < rows) return;
    } __except (EXCEPTION_EXECUTE_HANDLER) { g_soul_sealRow = 0; return; }
    memcpy(g_soul_seal, ids, sizeof ids); g_soul_nseal = n; g_soul_sealDone = 1;
    Log("SOULCORE seals: %d Summoning Seal items in the game's item table (%u rows)%s", n, g_soul_sealRow, n ? "" : ": infinite soul cores go by the throw only");
}
static __attribute__((noinline, unused)) void PstPlayerSoul(void) {
    const uint64_t inv = SoulInv(), me = PlayerChar(); uint64_t ctrl = 0;
    if (!inv) return;
    const DWORD now = GetTickCount();
    if (me && (ctrl = ActorCtrl(me))) {
        const uint32_t act = ActIdOf(ctrl);
        if (N3SealThrow(act) || N3SealGoesOn(act)) g_soul_until = now + 2000;
    }
    SoulSealIds();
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
            if (g_soul_id[i] != id) { g_soul_id[i] = id; g_soul_have[i] = 0; g_soul_drop[i] = 0; }
            volatile uint32_t* cnt = (volatile uint32_t*)(r + 4); const uint32_t c = *cnt;
            for (int k = 0; k < g_soul_nmin; ++k)
                if (g_soul_min_id[k] == id && c < g_soul_min_n[k]) { *cnt = g_soul_min_n[k]; PstLog("PRACTICE soul core floor: item 0x%X %s slot %d count %u -> %u (SoulCoreMin)", id, ScnLogName(id), i, c, g_soul_min_n[k]); }
            const int isSeal = N3ImHasId(g_soul_seal, g_soul_nseal, id);  // the game calls it a Summoning Seal, whatever started its use
            int known = isSeal;  // human #58313: in ninja style the throw act 0x28FD lasts one frame (-> 0x82A) and the poll misses it; an item
            for (int k = 0; !known && k < g_soul_nknown; ++k) if (g_soul_known[k] == id) { known = 1; break; }  // already put back once is a soul core
            if ((seal || known) && g_soul_have[i] && g_soul_prev[i] == c + 1 && c + 1 <= 99) {
                if (!known && g_soul_nknown < 32) g_soul_known[g_soul_nknown++] = id;
                *cnt = g_soul_prev[i]; PstLog("PRACTICE infinite soul core: item 0x%X %s slot %d count %u -> %u (%s, put back)", id, ScnLogName(id), i, c, g_soul_prev[i], seal ? "used in the seal throw" : isSeal ? "a Summoning Seal by the game's item table" : "known soul core"); continue; }
            if (seal && g_soul_have[i] && g_soul_drop[i] && now - g_soul_drop[i] < 1500 && g_soul_dropc[i] == c && c + 1 <= 99) {
                *cnt = c + 1; g_soul_drop[i] = 0; if (g_soul_nknown < 32 && !known) g_soul_known[g_soul_nknown++] = id;
                PstLog("PRACTICE infinite soul core: item 0x%X %s slot %d count %u -> %u (used just before the form start, put back)", id, ScnLogName(id), i, c, c + 1);
                g_soul_prev[i] = c + 1; continue; }
            if (g_soul_have[i] && g_soul_prev[i] == c + 1) { g_soul_drop[i] = now ? now : 1; g_soul_dropc[i] = c; }  // human #60993
            g_soul_prev[i] = c; g_soul_have[i] = 1;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) { return; }
}
#endif
