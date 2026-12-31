// chr_present.h - does the running game have this character? Read from its own character table (chr_names.h), no game version in it. C and C++.
// Load::Character only loads an id that stands in that table (chr_names.h), so an id that is not there can never be summoned.
// Users: the Bosses tool (summon can()) and Training (Boss Practice's lists, every summon).
#ifndef N3_CHR_PRESENT_H
#define N3_CHR_PRESENT_H
#include "dlc_read.h"
#include "chr_names.h"
typedef struct { uint64_t gd; uint32_t n; uint32_t id[1]; } N3ChrIds;
N3DL_FN int N3ChrRd(void* c, uint64_t a, void* out, unsigned n) { (void)c; return N3DlRd(out, (uintptr_t)a, n); }
N3DL_FN int N3ChrCmp(const void* a, const void* b) { const uint32_t x = *(const uint32_t*)a, y = *(const uint32_t*)b; return x < y ? -1 : x > y; }
// all ids, sorted; NULL = the table was not found or not read to its end
N3DL_FN N3ChrIds* N3ChrIdsRead(uint64_t gd) {
    ScnTable t; uint32_t stride = 0, i; N3ChrIds* s;
    if (ScnFindTable(N3ChrRd, 0, gd, &t, &stride) < 0 || t.n > 20000u) return 0;
    s = (N3ChrIds*)malloc(sizeof *s + (size_t)t.n * 4);
    if (!s) return 0;
    s->gd = gd; s->n = t.n;
    for (i = 0; i < t.n; ++i) if (!ScnRd32(N3ChrRd, 0, t.rows + (uint64_t)i * stride + 0x64, &s->id[i])) { free(s); return 0; }
    qsort(s->id, s->n, 4, N3ChrCmp);
    return s;
}
// gdata as in dlc_read.h. 1 = the game has this character, 0 = it does not, -1 = the table cannot be read (now)
N3DL_FN int N3ChrPresent(uintptr_t gdata, uint32_t chr) {
    static void* volatile cur; static volatile LONG64 retryAt;
    uint64_t gd = 0; N3ChrIds* s;
    if (!chr || !gdata || !N3DlRd64(gdata, &gd) || gd < 0x10000u) return -1;
    s = (N3ChrIds*)cur;
    if (!s || s->gd != gd) {
        const LONG64 now = (LONG64)GetTickCount64();
        if (now < retryAt) return -1;
        InterlockedExchange64(&retryAt, now + 5000);
        s = N3ChrIdsRead(gd);
        if (!s) return -1;
        InterlockedExchangePointer((PVOID volatile*)&cur, s);  // read once a game; an older list stays allocated (another thread may read it)
    }
    return bsearch(&chr, s->id, s->n, 4, N3ChrCmp) != 0;
}
// N3_BLOCK_* of a character: not in this game, else his own DLC (dlc_own.h), else blocked when every arena mission of his is (block[0..n-1]).
N3DL_FN int N3BlockChr(uintptr_t gdata, uint32_t chr, const int* block, int n) {
    if (N3ChrPresent(gdata, chr) == 0) return N3_BLOCK_NOT_IN_GAME;
    return N3ChrDlcMask(chr) ? N3ChrDlcBlock(chr) : N3BlockAll(block, n);
}
#endif
