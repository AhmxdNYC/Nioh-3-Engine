// boss_curse_tick_test.c - the real enemyai.c on a stand-in placement: a swapped boss is cursed when the game did not do it, once each time he is built; never the game's own boss, never with a switch off (ai/boss_curse.h BcSwaps).
#include <windows.h>
#include <stdio.h>
#include <stdint.h>
#include "../../../common/gamerva.h"
static uintptr_t TestRva(uintptr_t rva);
#define Grva TestRva
#define GrFn(r) ((void*)(B + TestRva(r)))
#include "../../enemyai.c"
#undef Grva
static int fails, calls; static uint64_t msb[2]; static uint8_t mst[0x40];
#define CK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); ++fails; } } while (0)
static uintptr_t TestRva(uintptr_t rva) { return rva == 0x47514D0 ? 0x100 : 0; }
static uint8_t w[0x200], st[0x4000], man[2][0x400];
static uint64_t Curse(uint64_t a, uint64_t b, uint8_t c, uint8_t d) { (void)b; (void)d; ++calls; CK(c == 1); const uint64_t s = *(uint64_t*)(a + 0x3A0); *(uint8_t*)(s + OFF_CURSE + 0x4A) = 1; return 0; }
static void Go(int n) { while (n--) { Sleep(280); BcSwaps(); } }
int main(void) {
    InitializeCriticalSection(&g_logcs); B = (uintptr_t)VirtualAlloc(0, 0x10000, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE); g_ao[AO_CURSE] = 0x3768; g_bc_fn = Curse; g_bc_on = 1; g_am_state = 1; g_bs_on = 1; g_ai_mode = 0;
    *(uint64_t*)(B + 0x100) = (uint64_t)msb; msb[1] = (uint64_t)mst; mst[0x10] = 4; const int i = BsFind(155072); *(uint64_t*)w = (uint64_t)man[0]; *(uint32_t*)(w + 0x20) = 155072; *(uint32_t*)(w + 0x28) = 311642; g_bs_w[i] = (uint64_t)w; g_bs[i].by = 311642;
    for (int k = 0; k < 2; ++k) *(uint64_t*)(man[k] + 0x3A0) = (uint64_t)st; *(uint64_t*)(st + 0x50) = *(uint64_t*)(st + 0x58) = 1000; volatile uint8_t* c = st + OFF_CURSE + 0x4A;
    CK(BcWorld() == 4 && BsMan(155072, 311642) == (uint64_t)man[0]); Go(5); CK(calls == 1 && *c);
    *c = 0; Go(3); CK(calls == 1);   // taken off for a while (a grapple): not ours to put back
    *(uint64_t*)w = (uint64_t)man[1]; Go(4); CK(calls == 2 && *c); *(uint64_t*)w = (uint64_t)man[0]; Go(4); CK(calls == 2);   // built anew; cursed by the game itself: nothing to do
    *c = 0; g_bs[i].by = 0; Go(4); CK(calls == 2); g_bs[i].by = 311642; g_bs_on = 0; Go(4); CK(calls == 2); g_bs_on = 1; g_am_state = 0; Go(4); CK(calls == 2); g_am_state = 1;   // the game's own boss; the rows off
    mst[0x10] = 2; *(uint64_t*)w = (uint64_t)man[1]; Go(4); CK(calls == 2); mst[0x10] = 3; *(uint64_t*)w = (uint64_t)man[0]; Go(4); CK(calls == 3); *c = 0; g_bc_on = 0; *(uint64_t*)w = (uint64_t)man[1]; Go(4); CK(calls == 3);   // no curse on the 2nd Journey, one on the 3rd; the switch
    if (!fails) puts("boss_curse_tick_test: ok"); return fails != 0; }
