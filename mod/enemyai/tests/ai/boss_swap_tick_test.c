// boss_swap_tick_test.c - the real enemyai.c on a stand-in list of placements: ai/boss_swap.h writes and puts back what it should, ai/field_return.h's hook answers for the nine only.
#include <windows.h>
#include <stdio.h>
#include <stdint.h>
#include "../../../common/gamerva.h"
static uintptr_t TestRva(uintptr_t rva);
#define Grva TestRva
#define GrFn(r) ((void*)(B + TestRva(r)))
#include "../../enemyai.c"
#undef Grva
static int fails;
#define CK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); ++fails; } } while (0)
static uint64_t g_mgr;   // [B + 0x45B9E40] -> cm -> c0
static uintptr_t TestRva(uintptr_t rva) { return rva == 0x45B9E40 ? (uintptr_t)&g_mgr - B : rva == 0x1C1DF80 ? 0x1000 : 0; }
static int s_has = 1; static uint32_t s_gone; static int Has(uint32_t c) { return !c || c == s_gone ? 0 : s_has; }
static uint8_t row[3][0x138], man[3][0x200], actor[0x400]; static uint64_t list[6], reg[2], c0[16], cm;
#define U32(p, o) (*(uint32_t*)((p) + (o)))
static void Put(int k, uint32_t pid, uint32_t chr, uint32_t act, uint32_t act2) { memset(row[k], 0, sizeof row[k]); memset(man[k], 0, sizeof man[k]); U32(row[k], 0) = pid; U32(row[k], 4) = chr; row[k][0xB] = 1; U32(row[k], 0x64) = act; U32(row[k], 0x68) = act2;
    *(uint64_t*)(man[k] + 0x18) = (uint64_t)row[k]; U32(man[k], 0x20) = pid; U32(man[k], 0x28) = chr; ((uint32_t*)&list[k * 2])[0] = pid; list[k * 2 + 1] = (uint64_t)man[k]; }
static uint32_t Chr(int k) { return U32(row[k], 4) == U32(man[k], 0x28) ? U32(row[k], 4) : 0; }
static void Tick(void) { static int n = 3; (void)n; Sleep(1050); BsTick(); }
int main(void) {
    InitializeCriticalSection(&g_logcs); uint8_t* img = (uint8_t*)VirtualAlloc(0, 0x800000, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE); CK(img != 0); B = (uintptr_t)img; img[0x1000] = 0xC3; g_bs_has = Has;
    Put(0, 52245, 665148, 0x2BA, 0x4E20); Put(1, 8022607, 392871, 0x83, 0); Put(2, 777, 665148, 5, 6); reg[0] = (uint64_t)list; reg[1] = 3; c0[9] = (uint64_t)reg; cm = (uint64_t)c0; g_mgr = (uint64_t)&cm; CK(HcMgr() == (uint64_t)c0);
    g_am_state = 1; g_ai_mode = 0;
    // off: nothing is touched
    Tick(); CK(Chr(0) == 665148 && Chr(1) == 392871 && U32(row[0], 0x64) == 0x2BA);
    // one placement at a time: with the DLC, without it, and a boss who stands there
    CK(BsOne((uint64_t)man[0], BsFind(52245), 1, 2) == 1 && Chr(0) == 747770 && U32(row[0], 0x64) == 0 && U32(row[0], 0x68) == 0 && U32(row[0], 0) == 52245);
    CK(BsOne((uint64_t)man[0], BsFind(52245), 1, 2) == 0 && Chr(0) == 747770);
    CK(BsOne((uint64_t)man[0], BsFind(52245), 1, 0) == 1 && Chr(0) == 894462);                                             // the DLC is gone: the stand-in, straight from the pick
    CK(BsOne((uint64_t)man[0], BsFind(52245), 0, 0) == 1 && Chr(0) == 665148 && U32(row[0], 0x64) == 0x2BA && U32(row[0], 0x68) == 0x4E20);   // off: everything as it was
    *(uint64_t*)man[1] = (uint64_t)actor; CK(BsOne((uint64_t)man[1], BsFind(8022607), 1, 2) == 2 && Chr(1) == 392871); *(uint64_t*)man[1] = 0;
    s_has = -1; CK(BsOne((uint64_t)man[1], BsFind(8022607), 1, 2) == 2 && Chr(1) == 392871); s_has = 0; CK(BsOne((uint64_t)man[1], BsFind(8022607), 1, 2) == 0 && Chr(1) == 392871); s_has = 1;
    s_gone = 747770; CK(BsOne((uint64_t)man[1], BsFind(8022607), 1, 2) == 1 && Chr(1) == 269750); s_gone = 0; CK(BsOne((uint64_t)man[1], BsFind(8022607), 0, 2) == 1 && U32(row[1], 0x64) == 0x83);
    man[1][0x118] = 1; man[1][0x12B] = 1; CK(BsOne((uint64_t)man[1], BsFind(8022607), 1, 2) == 1 && Chr(1) == 747770 && !man[1][0x118] && !man[1][0x12B]);   // his files were asked for: given back first
    CK(BsOne((uint64_t)man[1], BsFind(8022607), 0, 2) == 1 && Chr(1) == 392871);
    U32(row[1], 4) = U32(man[1], 0x28) = 111; CK(BsOne((uint64_t)man[1], BsFind(8022607), 1, 2) == 0 && Chr(1) == 111); U32(row[1], 4) = U32(man[1], 0x28) = 392871;   // somebody else's change: left alone
    // the tick: DLC ownership cannot be read here = the stand-ins; co-op / a mode / the overhaul off puts the game's own back
    g_bs_on = 1; Tick(); CK(Chr(0) == 894462 && Chr(1) == 269750 && Chr(2) == 665148 && U32(row[2], 0x64) == 5);
    g_am_state = 0; Tick(); CK(Chr(0) == 665148 && Chr(1) == 392871 && U32(row[1], 0x64) == 0x83); g_am_state = 1; Tick(); CK(Chr(0) == 894462);
    g_ai_mode = 1; Tick(); CK(Chr(0) == 665148); g_ai_mode = 0; Tick(); CK(Chr(0) == 894462); g_bs_on = 0; Tick(); CK(Chr(0) == 665148 && Chr(1) == 392871 && !g_bs_bad);
    // the two Dwellers beside Nue on the bridge in Heian are Oni-bi of thunder while he stands there as Nue, and Dwellers again in every other case (user 2027-01-01)
    Put(0, 155072, 264763, 1, 0); Put(1, 152243, 929389, 0x254, 0); Put(2, 157416, 929389, 0x255, 0); g_bs_on = 1; Tick(); CK(Chr(0) == 947280 && Chr(1) == 929389 && Chr(2) == 929389 && U32(row[1], 0x64) == 0x254);   // no DLC 2: no Nue
    CK(!BsMateOn(0, 1, 0) && !BsMateOn(1, 1, 1) && BsMateOn(0, 1, 2) && BsMateOn(1, 1, 3) && !BsMateOn(0, 0, 3));
    for (int m = 0; m < BSM_N; ++m) { CK(BsPut((uint64_t)man[m + 1], &kBsMate[m].r, &g_bsm[m], 1, 2) == 1 && Chr(m + 1) == 877853 && !U32(row[m + 1], 0x64)); CK(!BsPut((uint64_t)man[m + 1], &kBsMate[m].r, &g_bsm[m], 1, 2)); }
    Tick(); CK(Chr(1) == 929389 && Chr(2) == 929389 && U32(row[1], 0x64) == 0x254 && U32(row[2], 0x64) == 0x255);      // he is not Nue: the tick puts the game's own back
    *(uint64_t*)man[1] = (uint64_t)actor; CK(BsPut((uint64_t)man[1], &kBsMate[0].r, &g_bsm[0], 1, 2) == 2 && Chr(1) == 929389); *(uint64_t*)man[1] = 0;   // one who stands there is never changed
    for (int m = 0; m < BSM_N; ++m) { CK(BsFind(kBsMate[m].r.pid) < 0 && BsMateOf(kBsMate[m].r.pid) == m && kBsMate[m].r.now == 877853 && kBs[BsFind(kBsMate[m].of)].now == kBsMate[m].as); } CK(BsMateOf(155072) < 0);
    g_bs_on = 0; Put(0, 52245, 665148, 0x2BA, 0x4E20); Put(1, 8022607, 392871, 0x83, 0); Put(2, 777, 665148, 5, 6); memset(g_bs, 0, sizeof g_bs); Tick();
    // the check for beaten ones: the game's own first bytes, then "yes, beaten"
    static const uint8_t f[] = {0x48,0x89,0x5C,0x24,0x08,0x48,0x89,0x74,0x24,0x10,0x48,0x89,0x7C,0x24,0x18,0x41,0x57,0x48,0x83,0xEC,0x20, 0xB0,0x01, 0x48,0x83,0xC4,0x20,0x41,0x5F, 0xC3};
    g_fr_at = img + 0x6F5134; memcpy(g_fr_at, f, sizeof f); uint8_t (*dead)(uint64_t) = (uint8_t (*)(uint64_t))g_fr_at; const uint64_t a = (uint64_t)man[0], c = (uint64_t)man[2];
    CK(dead(a) == 1); FrTick(); CK(!g_fr_hook && !g_fr_live && dead(a) == 1);          // off: not even a hook
    g_fr_want = 1; FrTick(); CK(g_fr_hook == 1 && g_fr_live && dead(a) == 0 && dead(c) == 1);   // no player in the world = a load: it counts at once
    row[0][0x1E] = 4; CK(dead(a) == 1); row[0][0x1E] = 0; row[0][0xB] = 0; CK(dead(a) == 1); row[0][0xB] = 1; CK(dead(a) == 0);
    g_am_state = 0; FrTick(); CK(!g_fr_live && dead(a) == 1); g_am_state = 1; g_ai_mode = 1; FrTick(); CK(dead(a) == 1); g_ai_mode = 0; FrTick(); CK(dead(a) == 0);   // co-op, a mode
    CK(dead(0x10) == 1); g_fr_want = 0; FrTick(); CK(dead(a) == 1);                      // a man that cannot be read; off again
    if (!fails) puts("boss_swap_tick_test: ok"); return fails != 0;
}
